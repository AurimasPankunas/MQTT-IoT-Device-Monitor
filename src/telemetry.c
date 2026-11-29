#include <fcntl.h>
#include <mosquitto/libmosquitto.h>
#include <mosquitto/libmosquitto_callbacks.h>
#include <mosquitto/libmosquitto_connect.h>
#include <mosquitto/libmosquitto_create_delete.h>
#include <mosquitto/libmosquitto_loop.h>
#include <mosquitto/libmosquitto_subscribe.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <mosquitto.h>
#include <cjson/cJSON.h>
#include "../include/telemetry.h"
#include "../include/handler.h"
#include "../include/mqtt_client.h"

int telemetry_parse(const struct mosquitto_message *msg, telemetry_t *out);
int alert_pack(alert_payload payload, char device_id[32]);

int telemetry_parse(const struct mosquitto_message *msg, telemetry_t *out) {
    if(!msg || !msg->payload || !out) {
        return -1;
    }
    const char *payload = msg->payload;

    cJSON *root = cJSON_ParseWithLength(payload, (size_t)msg->payloadlen);
    if (root == NULL) {
        return -1;
    }

    cJSON *device_id = cJSON_GetObjectItemCaseSensitive(root, "device_id");
    cJSON *temperature = cJSON_GetObjectItemCaseSensitive(root, "temperature");
    cJSON *humidity = cJSON_GetObjectItemCaseSensitive(root, "humidity");
    cJSON *battery = cJSON_GetObjectItemCaseSensitive(root, "battery");
    cJSON *timestamp = cJSON_GetObjectItemCaseSensitive(root, "timestamp");

    if((cJSON_IsString(device_id) && device_id->valuestring != NULL) && 
    cJSON_IsNumber(temperature) && cJSON_IsNumber(humidity) && 
    (cJSON_IsNumber(battery) && battery->valuedouble >= 0 && battery->valuedouble <= 100) &&
    cJSON_IsNumber(timestamp)) {
        strncpy(out->device_id, device_id -> valuestring, sizeof out->device_id - 1);
        out->device_id[sizeof out->device_id - 1] = '\0';
        out->temperature = temperature->valuedouble;
        out->humidity = humidity->valuedouble;
        out->battery = battery->valuedouble;
        out->timestamp = timestamp->valuedouble;
    } else {
        fprintf(stderr, "JSON is missing fields or has unexpected types\n");
        cJSON_Delete(root);
        return -1;
    }

    cJSON_Delete(root);
    return 0;
}

int alert_pack(alert_payload payload, char device_id[32]) {
    cJSON *json = cJSON_CreateObject();
    if(json == NULL) {
        fprintf(stderr, "alert_pack: failed to create JSON object\n");
        return -1;
    }
    if (cJSON_AddStringToObject(json, "device_id", payload.device_id) == NULL ||
        cJSON_AddStringToObject(json, "alert", payload.alert) == NULL ||
        cJSON_AddNumberToObject(json, "value", payload.value) == NULL ||
        cJSON_AddNumberToObject(json, "timestamp", payload.timestamp) == NULL) {
        fprintf(stderr, "alert_pack: failed to build alert JSON\n");
        cJSON_Delete(json);
        return -1;
    }
    int rc = on_alert(json, device_id);
    cJSON_Delete(json);

    return rc;
}