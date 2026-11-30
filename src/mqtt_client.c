#define _POSIX_C_SOURCE 200809L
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
#include <signal.h>
#include "../include/devices.h"

#define MAX_ALERTS 3
static struct mosquitto *g_mosq = NULL;
static volatile sig_atomic_t g_running = 1;

void on_connect(struct mosquitto *mosq, void *obj, int rc);
void on_message(struct mosquitto *mosq, void *obj, const struct mosquitto_message *msg);
int on_alert(const cJSON *payload, char device_id[32]);
void on_disconnect(struct mosquitto *mosq, void *obj, int rc);
static void on_signal(int signo);
static int install_signal_handlers(void);
int mqtt_client(const char *host, int port);

static void on_signal(int signo) {
    (void)signo;
    g_running = 0;
}

static int install_signal_handlers(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;                 // see note below
    if (sigaction(SIGINT,  &sa, NULL) == -1) return -1;
    if (sigaction(SIGTERM, &sa, NULL) == -1) return -1;
    return 0;
}

void on_connect(struct mosquitto *mosq, void *obj, int rc) {
    (void)obj; //Obj doesn't get used so it is voided
    if (rc != 0) {
        fprintf(stderr, "Connect failed: %s\n", mosquitto_connack_string(rc));
        return;
    }
    log_msg("Connected to the broker. Press Ctrl+C to quit.\n");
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
    devices_update(&local);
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

void on_disconnect(struct mosquitto *mosq, void *obj, int rc) {
    (void)mosq;
    (void)obj;
    if (rc == 0) {
        log_msg("Disconnected from broker (clean shutdown)\n");
    } else {
        log_msg("Unexpected disconnect: %s; reconnecting...\n",
                mosquitto_strerror(rc));
    }
}

int mqtt_client(const char *host, int port) {
    int rc, id = 12;
    mosquitto_lib_init();
    struct mosquitto *mosq;

    mosq = mosquitto_new("client", true, &id);
    mosquitto_connect_callback_set(mosq, on_connect);
    mosquitto_message_callback_set(mosq, on_message);
    mosquitto_disconnect_callback_set(mosq, on_disconnect);

    while (g_running) {
        rc = mosquitto_connect_async(mosq, host, port, 10);
        if (rc == MOSQ_ERR_SUCCESS) break;
        log_msg("Connect failed (%s), retrying in 2s...\n", mosquitto_strerror(rc));
        sleep(2);
    }
    if (rc != MOSQ_ERR_SUCCESS) {
        fprintf(stderr, "connect_async setup failed: %s\n", mosquitto_strerror(rc));
        mosquitto_destroy(mosq);
        mosquitto_lib_cleanup();
        return -1;
    }
    g_mosq = mosq;
    mosquitto_reconnect_delay_set(mosq, 1, 16, true);
    mosquitto_loop_start(mosq);
    if (install_signal_handlers() != 0) {
        fprintf(stderr, "Failed to install signal handlers\n");
        mosquitto_destroy(mosq);
        mosquitto_lib_cleanup();
        return -1;
    }

    while (g_running) {
        struct timespec ts = { .tv_sec = 0, .tv_nsec = 200 * 1000 * 1000 }; // 200 ms
        nanosleep(&ts, NULL);
    }

    log_msg("Shutting down...\n");

    mosquitto_loop_stop(mosq, true);   // true = force; stops the background thread
    mosquitto_disconnect(mosq);
    mosquitto_destroy(mosq);
    g_mosq = NULL;                     // so on_alert can't publish to a dead client
    g_running = 0;                     // (already 0, but explicit)
    mosquitto_lib_cleanup();
    return 0;
}

