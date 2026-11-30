#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "../include/telemetry.h"
#include "../include/handler.h"
#include "../include/log.h"

/* Internal helpers: only used within this translation unit. */
static int print_telemetry(const telemetry_t *data, alert_code alerts[], size_t count);
static int alert_handler(const telemetry_t *in, alert_code alerts[], size_t count);

/*
 * telemetry_handler - Detect threshold violations and dispatch the result.
 * in: parsed telemetry for one message.
 * alerts: caller-provided array that receives one alert_code per violation.
 * cap: capacity of alerts; detection stops adding once it is reached.
 * Returns 0.
 *
 * Checks high temperature (>30 C), high humidity (>80%) and low battery
 * (<20%), displays the telemetry plus warnings, then publishes alerts if any.
 */
int telemetry_handler(const telemetry_t *in, alert_code alerts[], size_t cap) {
    size_t count = 0;

    /*
     * Count guards prevent writing past the caller's array if all three
     * thresholds trip. Collection and display are separate passes so the
     * readings are printed before their warnings.
     */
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
    return 0;
}

/*
 * print_telemetry - Display one telemetry reading and its warnings.
 * data: telemetry to display.
 * alerts: detected alert codes for this reading.
 * count: number of entries in alerts.
 * Returns 0.
 *
 * Output goes through log_msg(), so it appears on the console and in the
 * optional -o log file. The timestamp is shown as local HH:MM:SS.
 */
static int print_telemetry(const telemetry_t *data, alert_code alerts[], size_t count) {
    /* localtime() may fail on an out-of-range time_t, so check before use. */
    struct tm *tm = localtime(&data->timestamp);
    char buf[32] = "??:??:??";
    if (tm != NULL) {
        strftime(buf, sizeof buf, "%H:%M:%S", tm);
    }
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

/*
 * alert_handler - Build and publish one alert message per detected alert.
 * in: telemetry that triggered the alerts.
 * alerts: alert codes to publish.
 * count: number of entries in alerts.
 * Returns 0.
 *
 * Each alert is packed into an alert_payload with the offending value and
 * the message timestamp, then handed to alert_pack()/on_alert().
 */
static int alert_handler(const telemetry_t *in, alert_code alerts[], size_t count) {
    alert_payload payload;

    /*
     * snprintf is used instead of strncpy so the destination is always
     * NUL-terminated, even if the source string fills the buffer.
     * Device ID and timestamp are shared by every alert in this message.
     */
    snprintf(payload.device_id, sizeof payload.device_id, "%s", in->device_id);
    payload.timestamp = in->timestamp;

    /* One MQTT alert message per detected condition. */
    for (size_t i = 0; i < count; i++) {
        switch (alerts[i]) {
            case HIGH_TEMPERATURE:
                snprintf(payload.alert, sizeof payload.alert, "%s", "HIGH_TEMPERATURE");
                payload.value = in->temperature;
                alert_pack(payload, payload.device_id);
                break;
            case HIGH_HUMIDITY:
                snprintf(payload.alert, sizeof payload.alert, "%s", "HIGH_HUMIDITY");
                payload.value = in->humidity;
                alert_pack(payload, payload.device_id);
                break;
            case LOW_BATTERY:
                snprintf(payload.alert, sizeof payload.alert, "%s", "LOW_BATTERY");
                payload.value = in->battery;
                alert_pack(payload, payload.device_id);
                break;
        }
    }
    return 0;
}
