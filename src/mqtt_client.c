#include <fcntl.h>
#include <mosquitto/broker_plugin.h>
#include <mosquitto/defs.h>
#include <mosquitto/libmosquitto.h>
#include <mosquitto/libmosquitto_callbacks.h>
#include <mosquitto/libmosquitto_connect.h>
#include <mosquitto/libmosquitto_create_delete.h>
#include <mosquitto/libmosquitto_loop.h>
#include <mosquitto/libmosquitto_publish.h>
#include <mosquitto/libmosquitto_subscribe.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <mosquitto.h>
#include <cjson/cJSON.h>
#include "../include/telemetry.h"
#include "../include/handler.h"
#include "../include/log.h" 

#define MAX_ALERTS 3
static struct mosquitto *g_mosq = NULL;

void on_connect(struct mosquitto *mosq, void *obj, int rc);
void on_message(struct mosquitto *mosq, void *obj, const struct mosquitto_message *msg);
int on_alert(const cJSON *payload, char device_id[32]);
int mqtt_client(const char *host, int port);

void on_connect(struct mosquitto *mosq, void *obj, int rc) {
    (void)obj; //Obj doesn't get used so it is voided
    if (rc != 0) {
        fprintf(stderr, "Connect failed: %s\n", mosquitto_connack_string(rc));
        return;
    }
    int sub_rc = mosquitto_subscribe(mosq, NULL, "iot/devices/+/telemetry", 0);
    if (sub_rc != MOSQ_ERR_SUCCESS) {
        fprintf(stderr, "Subscribe failed: %s\n", mosquitto_strerror(sub_rc));
    }
}

void on_message(struct mosquitto *mosq, void *obj, const struct mosquitto_message *msg) {
    (void)obj; //Obj doesn't get used so it is voided
    (void) mosq; //Mosq doesn't get used so it is voided
    telemetry_t local;
    if (telemetry_parse(msg, &local) != 0) {
        printf("Message was malformed, skipping\n");
        return;
    }
    alert_code alerts[MAX_ALERTS];
    telemetry_handler(&local, alerts, MAX_ALERTS);
}

int on_alert(const cJSON *json_payload, char device_id[32]) {
    if(g_mosq == NULL) {
        fprintf(stderr, "on_alert: not connected, dropping alert\n");
        return -1;
    }
    char topic[64];
    int n = snprintf(topic, sizeof topic, "iot/devices/%s/alert", device_id);
    if(n < 0 || (size_t)n >= sizeof topic) {
        fprintf(stderr, "on_alert: failed to serialize alert JSON\n");
        return -1;
    }


    char *payload = cJSON_PrintUnformatted(json_payload);
    if(payload == NULL) {
        fprintf(stderr, "on_alert: failed to serialize alert JSON\n");
        return -1;
    }
    int rc = mosquitto_publish(
        g_mosq,
        NULL,
        topic,
        (int)strlen(payload),
        payload,
        0,
        false
    );
    free(payload);

    if (rc == MOSQ_ERR_SUCCESS) {
        log_msg("ALERT published: %s\n", topic);
    } else {
        fprintf(stderr, "on_alert: publish failed: %s\n", mosquitto_strerror(rc));
        return -1;
    }
    return 0;
}

int mqtt_client(const char *host, int port) {
    int rc, id = 12;
    mosquitto_lib_init();
    struct mosquitto *mosq;

    mosq = mosquitto_new("client", true, &id);
    mosquitto_connect_callback_set(mosq, on_connect);
    mosquitto_message_callback_set(mosq, on_message);

    rc = mosquitto_connect(mosq, host, port, 10);

    if (rc != 0) {
        printf("Client could not connect to broker! Error Code : %d\n", rc);
        mosquitto_destroy(mosq);
        return -1;
    }
    g_mosq = mosq;
    mosquitto_loop_start(mosq);
    printf("We are now connected to the broker!\n");
    printf("Press Enter to quit...\n");
    getchar();
    mosquitto_loop_stop(mosq, true);
    mosquitto_disconnect(mosq);
    mosquitto_destroy(mosq);
    mosquitto_lib_cleanup();
    return 0;
}

