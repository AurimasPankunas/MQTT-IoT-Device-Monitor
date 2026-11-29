#include <fcntl.h>
#include <mosquitto/libmosquitto.h>
#include <mosquitto/libmosquitto_callbacks.h>
#include <mosquitto/libmosquitto_connect.h>
#include <mosquitto/libmosquitto_create_delete.h>
#include <mosquitto/libmosquitto_loop.h>
#include <mosquitto/libmosquitto_subscribe.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <mosquitto.h>
#include <cjson/cJSON.h>
#include "../include/telemetry.h"
#include "../include/handler.h"
#include "../include/log.h"

int telemetry_handler(const telemetry_t *in, alert_code alerts[], size_t cap);
int print_telemetry(const telemetry_t *data, alert_code alerts[], size_t count);
int alert_handler(const telemetry_t *in, alert_code alerts[], size_t count);

int telemetry_handler(const telemetry_t *in, alert_code alerts[], size_t cap) {
    size_t count = 0;
    if (in->temperature > 30 && count < cap) {
       alerts[count++] = HIGH_TEMPERATURE; 
    }
    if (in->humidity > 80 && count < cap) {
        alerts[count++] = HIGH_HUMIDITY;
    }
    if(in->battery < 20 && count < cap) {
        alerts[count++] = LOW_BATTERY;
    }
    
    print_telemetry(in, alerts, count);
    if (count > 0) {
        alert_handler(in, alerts, count);
    }
    count = 0;
    return 0;
}

int print_telemetry(const telemetry_t *data, alert_code alerts[], size_t count) {
    struct tm *tm = localtime(&data->timestamp);
    char buf[32];
    strftime(buf, sizeof buf, "%H:%M:%S", tm);
    log_msg("[%s], Device: %s\n",buf, data->device_id);
    log_msg("Temperature: %.1f C \n", data->temperature);
    log_msg("Humidity: %.1f%% \n", data->humidity);
    log_msg("Battery: %d%% \n", data->battery);
    for (size_t i = 0; i < count; i++) {
        switch (alerts[i]) {
            case HIGH_TEMPERATURE:
                log_msg("WARNING: High Temperature: %.1f C \n", data->temperature);
                break;
            case HIGH_HUMIDITY:
                log_msg("WARNING: High Humidity: %.1f%% \n", data->humidity);
                break;
            case LOW_BATTERY:
                log_msg("WARNING: Low Battery: %d%% \n", data->battery);
                break;
        }
    }
    return 0;
}

int alert_handler(const telemetry_t *in, alert_code alerts[], size_t count) {
    alert_payload payload;
    strncpy(payload.device_id, in -> device_id, 32);
    payload.timestamp = in->timestamp;
    for (size_t i = 0; i < count; i++) {
        switch (alerts[i]) {
            case HIGH_TEMPERATURE:
                strncpy(payload.alert, "HIGH_TEMPERATURE", 20);
                payload.value = in->temperature;
                alert_pack(payload, payload.device_id);
                break;
            case HIGH_HUMIDITY:
                strncpy(payload.alert, "HIGH_HUMIDITY", 20);
                payload.value = in->humidity;
                alert_pack(payload, payload.device_id);
                break;
            case LOW_BATTERY:
                strncpy(payload.alert, "LOW_BATTERY", 20);
                payload.value = in->battery;
                alert_pack(payload, payload.device_id);
                break;
        }
    }
    return 0;
}
