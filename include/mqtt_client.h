#ifndef MQTT_CLIENT_H
#define MQTT_CLIENT_H

#include <cjson/cJSON.h>

/* Opaque MQTT types; only pointers appear in these prototypes. */
struct mosquitto;
struct mosquitto_message;

void on_connect(struct mosquitto *mosq, void *obj, int rc);
void on_message(struct mosquitto *mosq, void *obj, const struct mosquitto_message *msg);
int on_alert(const cJSON *payload, char device_id[32]);
int mqtt_client(const char *host, int port);
#endif