#ifndef DEVICES_H
#define DEVICES_H

#include <stddef.h>
#include <stdbool.h>
#include "telemetry.h"

#define MAX_DEVICES 32

typedef struct {
    telemetry_t latest;
    bool        used;
} device_entry;

int  devices_update(const telemetry_t *t);
void devices_print(void);

#endif