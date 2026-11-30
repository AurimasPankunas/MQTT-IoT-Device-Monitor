#ifndef TELEMETRY_H
#define TELEMETRY_H

#include <time.h>

struct mosquitto_message;

typedef struct {
    char device_id[32];
    double temperature;
    double humidity;
    int battery;
    time_t timestamp;
} telemetry_t;

typedef struct {
    char device_id[32];
    char alert[20];
    double value;
    time_t timestamp;
} alert_payload;

int telemetry_parse(const struct mosquitto_message *msg, telemetry_t *out);
int alert_pack(alert_payload payload, char device_id[32]);

#endif