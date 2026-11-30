#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <mosquitto.h>
#include <cjson/cJSON.h>
#include "../include/telemetry.h"
#include "../include/log.h" 
#include "../include/devices.h"
#include <stdbool.h>
#include <string.h>
#include <stddef.h>

static device_entry g_devices[MAX_DEVICES];
static size_t       g_device_count = 0;

int devices_update(const telemetry_t *t);
void devices_print(void);

int devices_update(const telemetry_t *t) {
    if (t == NULL) {
        return -1;
    }

    /* 1. Existing device? Update in place. */
    for (size_t i = 0; i < MAX_DEVICES; i++) {
        if (g_devices[i].used &&
            strcmp(g_devices[i].latest.device_id, t->device_id) == 0) {
            g_devices[i].latest = *t;   // struct copy is fine (fixed arrays)
            return 0;
        }
    }

    /* 2. New device? Find a free slot. */
    for (size_t i = 0; i < MAX_DEVICES; i++) {
        if (!g_devices[i].used) {
            g_devices[i].latest = *t;
            g_devices[i].used = true;
            g_device_count++;
            return 1;
        }
    }

    /* 3. Table full. Don't silently lose data. */
    log_msg("devices: table full, dropping %s\n", t->device_id);
    return -1;
}

void devices_print(void) {
    log_msg("Known devices: %zu\n", g_device_count);

    for (size_t i = 0; i < MAX_DEVICES; i++) {
        if (!g_devices[i].used) {
            continue;
        }
        const telemetry_t *d = &g_devices[i].latest;

        struct tm *tm = localtime(&d->timestamp);
        char ts[32];

        if (tm != NULL &&
            strftime(ts, sizeof ts, "%H:%M:%S", tm) > 0) {
            log_msg("[%s] %s: %.1f C, %.1f%%, %d%%\n",
                    ts, d->device_id, d->temperature, d->humidity, d->battery);
        } else {
            log_msg("%s: %.1f C, %.1f%%, %d%%\n",
                    d->device_id, d->temperature, d->humidity, d->battery);
        }
    }
}