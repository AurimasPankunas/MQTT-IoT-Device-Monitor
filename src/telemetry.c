#include <stdio.h>
#include <string.h>
#include <mosquitto.h>
#include <cjson/cJSON.h>
#include "../include/telemetry.h"
#include "../include/mqtt_client.h"

/*
 * telemetry_parse - Parse and validate a telemetry MQTT payload.
 * msg: received message; payload is treated as JSON of msg->payloadlen bytes.
 * out: destination for the parsed fields on success.
 * Returns 0 on success, -1 if any argument is NULL, the JSON is invalid, a
 * required field is missing/mistyped, or battery is outside 0..100.
 *
 * On success device_id is always NUL-terminated (bounded copy).
 */
int telemetry_parse(const struct mosquitto_message *msg, telemetry_t *out) {
    if(!msg || !msg->payload || !out) {
        return -1;
    }
    const char *payload = msg->payload;

    /*
     * Parse exactly payloadlen bytes rather than relying on NUL termination:
     * MQTT payloads are length-delimited binary, not C strings.
     */
    cJSON *root = cJSON_ParseWithLength(payload, (size_t)msg->payloadlen);
    if (root == NULL) {
        return -1;
    }

    /* Field names are case-sensitive per the documented message schema. */
    cJSON *device_id = cJSON_GetObjectItemCaseSensitive(root, "device_id");
    cJSON *temperature = cJSON_GetObjectItemCaseSensitive(root, "temperature");
    cJSON *humidity = cJSON_GetObjectItemCaseSensitive(root, "humidity");
    cJSON *battery = cJSON_GetObjectItemCaseSensitive(root, "battery");
    cJSON *timestamp = cJSON_GetObjectItemCaseSensitive(root, "timestamp");

    /*
     * Every required field must be present with the right type, and battery
     * must be a plausible percentage. Rejecting here keeps downstream code
     * free of "is this field valid?" checks.
     */
    if((cJSON_IsString(device_id) && device_id->valuestring != NULL) && 
    cJSON_IsNumber(temperature) && cJSON_IsNumber(humidity) && 
    (cJSON_IsNumber(battery) && battery->valuedouble >= 0 && battery->valuedouble <= 100) &&
    cJSON_IsNumber(timestamp)) {
        /* Bounded copy plus explicit terminator avoids overflow/over-read. */
        strncpy(out->device_id, device_id -> valuestring, sizeof out->device_id - 1);
        out->device_id[sizeof out->device_id - 1] = '\0';

        out->temperature = temperature->valuedouble;
        out->humidity = humidity->valuedouble;

        /* Battery is stored as an int; the double is truncated on purpose. */
        out->battery = battery->valuedouble;
        out->timestamp = (time_t)timestamp->valuedouble;
    } else {
        fprintf(stderr, "JSON is missing fields or has unexpected types\n");
        cJSON_Delete(root);
        return -1;
    }

    /* Release the parsed tree; out now owns its own copies of the values. */
    cJSON_Delete(root);
    return 0;
}

/*
 * alert_pack - Serialize an alert payload and pass it to on_alert().
 * payload: alert fields to serialize.
 * device_id: device identifier used to build the publish topic.
 * Returns on_alert()'s result, or -1 if the JSON object cannot be built.
 */
int alert_pack(alert_payload payload, char device_id[32]) {
    cJSON *json = cJSON_CreateObject();
    if(json == NULL) {
        fprintf(stderr, "alert_pack: failed to create JSON object\n");
        return -1;
    }
    /*
     * Short-circuit && stops adding fields after the first failure.
     * cJSON_Add* return NULL on allocation failure and also take ownership
     * of nothing here, so deleting the root cleans up whatever was added.
     */
    if (cJSON_AddStringToObject(json, "device_id", payload.device_id) == NULL ||
        cJSON_AddStringToObject(json, "alert", payload.alert) == NULL ||
        cJSON_AddNumberToObject(json, "value", payload.value) == NULL ||
        cJSON_AddNumberToObject(json, "timestamp", payload.timestamp) == NULL) {
        fprintf(stderr, "alert_pack: failed to build alert JSON\n");
        cJSON_Delete(json);
        return -1;
    }

    /* on_alert serializes and publishes synchronously, so we can free after. */
    int rc = on_alert(json, device_id);
    cJSON_Delete(json);

    return rc;
}