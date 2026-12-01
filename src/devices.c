#include <stddef.h>
#include <string.h>
#include <time.h>
#include "../include/log.h"
#include "../include/devices.h"

static device_entry g_devices[MAX_DEVICES];
static size_t       g_device_count = 0;

/*
 * devices_update - Store the latest telemetry for a device.
 * t: parsed telemetry; its device_id selects the table slot.
 * Returns 0 if an existing entry was updated, 1 if a new entry was added,
 * -1 if t is NULL or the table is full (the update is dropped and logged).
 *
 * Lookup is by exact device_id string. When an existing device is updated,
 * the elapsed time since its previous message is logged. Called only from
 * on_message (the libmosquitto loop thread), so no locking is needed.
 */
int devices_update(const telemetry_t *t) {
    if (t == NULL) {
        return -1;
    }

    /*
     * Two-pass update: first look for an existing ID, then find a free slot.
     * A single pass could not distinguish "not found" from "found after a
     * free slot", and scanning a 32-entry table twice is negligible.
     *
     * 1. Existing device? Update in place.
     */
    for (size_t i = 0; i < MAX_DEVICES; i++) {
        if (g_devices[i].used &&
            strcmp(g_devices[i].latest.device_id, t->device_id) == 0) {
            /*
             * Report the gap between this message and the device's previous
             * one. Negative deltas mean out-of-order timestamps, so only show
             * non-negative elapsed times.
             */
            double elapsed = difftime(t->timestamp,
                                      g_devices[i].latest.timestamp);
            if (elapsed >= 0.0) {
                log_msg("%s: %.0f s since last message\n",
                        t->device_id, elapsed);
            }

            /* Whole-struct assignment copies the fixed-size ID array too. */
            g_devices[i].latest = *t;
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

    /* No free slot: drop the message but make the loss visible in the log. */

    /* 3. Table full. Don't silently lose data. */
    log_msg("devices: table full, dropping %s\n", t->device_id);
    return -1;
}

/*
 * devices_print - Log a summary of all known devices.
 * Prints the device count followed by one line per used slot, showing the
 * most recently stored values. Intended to be called at shutdown after the
 * network loop has stopped, so the table is not being modified concurrently.
 */
void devices_print(void) {
    log_msg("Known devices: %zu\n", g_device_count);

    for (size_t i = 0; i < MAX_DEVICES; i++) {
        if (!g_devices[i].used) {
            continue;
        }
        const telemetry_t *d = &g_devices[i].latest;

        /*
         * localtime() returns a pointer to shared static storage and can
         * fail for an out-of-range timestamp; fall back without a time.
         */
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