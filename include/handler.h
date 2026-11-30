#ifndef HANDLER_H
#define HANDLER_H

#include <stddef.h>
#include "telemetry.h"

/* One value per threshold violation detected in a telemetry message. */
typedef enum {
    HIGH_TEMPERATURE,   /* temperature > 30 C */
    HIGH_HUMIDITY,      /* humidity > 80 % */
    LOW_BATTERY         /* battery < 20 % */
} alert_code;

/*
 * Check thresholds, print the reading and warnings, and publish alerts.
 * alerts must have room for cap entries; cap limits how many are recorded.
 * Returns 0.
 */
int telemetry_handler(const telemetry_t *in, alert_code alerts[], size_t cap);

#endif