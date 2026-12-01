#define _POSIX_C_SOURCE 200809L
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <mosquitto.h>
#include <cjson/cJSON.h>
#include "../include/telemetry.h"
#include "../include/handler.h"
#include "../include/log.h"
#include "../include/devices.h"

#define MAX_ALERTS 3

/* Set while the client is connected; used by on_alert() to publish. */
static struct mosquitto *g_mosq = NULL;

/*
 * Clearing this flag is the only work done by the signal handler. It is
 * volatile sig_atomic_t so the main loop sees the change safely.
 */
static volatile sig_atomic_t g_running = 1;

/*
 * on_signal - Signal handler for SIGINT/SIGTERM.
 * signo: signal number (unused).
 * Only clears the g_running flag; all real cleanup happens in mqtt_client().
 * Kept async-signal-safe by doing nothing but a volatile flag write.
 */
static void on_signal(int signo) {
    (void)signo;
    g_running = 0;
}

/*
 * install_signal_handlers - Register on_signal for SIGINT and SIGTERM.
 * Returns 0 on success, -1 if either sigaction() call fails.
 */
static int install_signal_handlers(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);

    /*
     * No SA_RESTART: blocking calls in the main thread (sleep/nanosleep)
     * should return on a signal so shutdown is not delayed. The network
     * loop runs on its own thread and is stopped explicitly later.
     */
    sa.sa_flags = 0;
    if (sigaction(SIGINT,  &sa, NULL) == -1) return -1;
    if (sigaction(SIGTERM, &sa, NULL) == -1) return -1;
    return 0;
}

/*
 * on_connect - libmosquitto connect callback.
 * mosq: client handle.
 * obj: user data pointer (unused).
 * rc: CONNACK result code; 0 means the connection was accepted.
 *
 * Subscribes to the telemetry wildcard on every (re)connect, so the
 * subscription is restored automatically after a broker restart.
 */
void on_connect(struct mosquitto *mosq, void *obj, int rc) {
    (void)obj; //Obj doesn't get used so it is voided
    if (rc != 0) {
        fprintf(stderr, "Connect failed: %s\n", mosquitto_connack_string(rc));
        return;
    }
    log_msg("Connected to the broker. Press Ctrl+C to quit.\n");

    /*
     * Subscribing here (not once before the loop) means a reconnect after a
     * broker restart also restores the subscription. QoS 1 asks the broker
     * to deliver telemetry at least once (subject to the publisher's QoS).
     */
    int sub_rc = mosquitto_subscribe(mosq, NULL, "iot/devices/+/telemetry", 1);
    if (sub_rc != MOSQ_ERR_SUCCESS) {
        fprintf(stderr, "Subscribe failed: %s\n", mosquitto_strerror(sub_rc));
    }
}

/*
 * on_message - libmosquitto message callback for iot/devices/+/telemetry.
 * mosq: client handle (unused).
 * obj: user data pointer (unused).
 * msg: received message; its payload is parsed as telemetry JSON.
 *
 * Malformed messages are logged and skipped. Valid messages update the
 * per-device state table, then run threshold detection/display/alerting.
 */
void on_message(struct mosquitto *mosq, void *obj, const struct mosquitto_message *msg) {
    (void)obj; //Obj doesn't get used so it is voided
    (void) mosq; //Mosq doesn't get used so it is voided
    telemetry_t local;
    if (telemetry_parse(msg, &local) != 0) {
        log_msg("Message was malformed, skipping\n");
        return;
    }
    /* MAX_ALERTS matches the three thresholds checked in telemetry_handler. */
    alert_code alerts[MAX_ALERTS];

    /* Store first so the summary reflects this reading, then display/alert. */
    devices_update(&local);
    telemetry_handler(&local, alerts, MAX_ALERTS);
}

/*
 * on_alert - Publish one alert JSON document to iot/devices/<id>/alert.
 * json_payload: alert object built by alert_pack().
 * device_id: device identifier used to build the topic (NUL-terminated).
 * Returns 0 on success, -1 if not connected, the topic is too long, JSON
 * serialization fails, or publishing fails.
 */
int on_alert(const cJSON *json_payload, char device_id[32]) {
    if(g_mosq == NULL) {
        fprintf(stderr, "on_alert: not connected, dropping alert\n");
        return -1;
    }
    /*
     * Build the topic into a fixed buffer. snprintf returns the length it
     * would have needed, so n >= sizeof topic means it was truncated; the
     * cast to size_t avoids a signed/unsigned comparison.
     */
    char topic[64];
    int n = snprintf(topic, sizeof topic, "iot/devices/%s/alert", device_id);
    if(n < 0 || (size_t)n >= sizeof topic) {
        fprintf(stderr, "on_alert: alert topic too long\n");
        return -1;
    }

    /* Caller owns json_payload; the returned string must be freed here. */
    char *payload = cJSON_PrintUnformatted(json_payload);
    if(payload == NULL) {
        fprintf(stderr, "on_alert: failed to serialize alert JSON\n");
        return -1;
    }
    /*
     * QoS 1, retain false: alerts are delivered at least once but are not
     * retained state. The length cast is safe because MQTT payloads are far
     * below INT_MAX.
     */
    int rc = mosquitto_publish(
        g_mosq,
        NULL,
        topic,
        (int)strlen(payload),
        payload,
        1,
        false
    );

    /* mosquitto_publish copies the payload before returning. */
    free(payload);

    if (rc == MOSQ_ERR_SUCCESS) {
        log_msg("ALERT published: %s\n", topic);
    } else {
        fprintf(stderr, "on_alert: publish failed: %s\n", mosquitto_strerror(rc));
        return -1;
    }
    return 0;
}

/*
 * on_disconnect - libmosquitto disconnect callback.
 * mosq: client handle (unused).
 * obj: user data pointer (unused).
 * rc: 0 for a requested/clean disconnect, else the error that caused it.
 *
 * Logs whether the disconnect was intentional or unexpected. Automatic
 * reconnect is handled by libmosquitto (see reconnect_delay_set).
 */
void on_disconnect(struct mosquitto *mosq, void *obj, int rc) {
    (void)mosq;
    (void)obj;
    /*
     * rc == 0 means we called mosquitto_disconnect(); anything else is a
     * network/broker failure, after which libmosquitto reconnects on its own.
     */
    if (rc == 0) {
        log_msg("Disconnected from broker (clean shutdown)\n");
    } else {
        log_msg("Unexpected disconnect: %s; reconnecting...\n",
                mosquitto_strerror(rc));
    }
}

/*
 * mqtt_client - Set up the client, connect, and run until a signal arrives.
 * host: broker hostname or IP address.
 * port: broker TCP port.
 * Returns 0 on a clean shutdown, -1 on setup failure.
 *
 * Retries the initial connection until it succeeds or g_running is cleared,
 * then starts the background network loop. The main thread waits on
 * g_running and, on exit, disconnects, stops the loop, and frees resources.
 */
int mqtt_client(const char *host, int port) {
    int rc, id = 12;
    mosquitto_lib_init();
    struct mosquitto *mosq;

    /*
     * clean_session=true asks the broker to discard queued state if this
     * client disconnects; the user data pointer is unused by this program.
     */
    mosq = mosquitto_new("client", true, &id);
    if(mosq == NULL) {
        fprintf(stderr, "Failed to create mosquitto client\n");
        mosquitto_lib_cleanup();
        return -1;
    }
    mosquitto_connect_callback_set(mosq, on_connect);
    mosquitto_message_callback_set(mosq, on_message);
    mosquitto_disconnect_callback_set(mosq, on_disconnect);
    
    if (install_signal_handlers() != 0) {
        fprintf(stderr, "Failed to install signal handlers\n");
        mosquitto_destroy(mosq);
        mosquitto_lib_cleanup();
        return -1;
    }

    /*
     * Initial connection retry. connect_async only sets up the attempt; a
     * refused connection is returned here, so sleep briefly and retry until
     * it succeeds or a signal clears g_running. Signal handlers are already
     * installed, so Ctrl+C works during this loop.
     */
    while (g_running) {
        rc = mosquitto_connect_async(mosq, host, port, 10);
        if (rc == MOSQ_ERR_SUCCESS) break;
        log_msg("Connect failed (%s), retrying in 2s...\n", mosquitto_strerror(rc));
        sleep(2);
    }
    if (rc != MOSQ_ERR_SUCCESS) {
        /* Only reached when g_running was cleared, i.e. shutdown requested. */
        fprintf(stderr, "connect_async setup failed: %s\n", mosquitto_strerror(rc));
        mosquitto_destroy(mosq);
        mosquitto_lib_cleanup();
        return -1;
    }

    /* Publish alerts through the shared handle once setup has succeeded. */
    g_mosq = mosq;

    /*
     * Automatic reconnect after a lost connection: 1s initial delay,
     * doubling up to 16s, with exponential backoff enabled.
     */
    mosquitto_reconnect_delay_set(mosq, 1, 16, true);

    /* Run the network loop on a background thread so callbacks are serviced. */
    mosquitto_loop_start(mosq);

    /*
     * Main thread only waits for a signal. Sleeping in 200 ms slices keeps
     * shutdown responsive without busy-waiting.
     */
    while (g_running) {
        struct timespec ts = { .tv_sec = 0, .tv_nsec = 200 * 1000 * 1000 };
        nanosleep(&ts, NULL);
    }

    log_msg("Shutting down...\n");

    /*
     * Shutdown order matters:
     *  1. disconnect sends the clean MQTT DISCONNECT (callback rc == 0),
     *  2. loop_stop joins the callback thread before touching shared state,
     *  3. destroy frees the client, then the library.
     */
    mosquitto_disconnect(mosq);
    mosquitto_loop_stop(mosq, true);
    mosquitto_destroy(mosq);

    /* A late alert must not publish through a destroyed client. */
    g_mosq = NULL;

    g_running = 0;
    mosquitto_lib_cleanup();
    return 0;
}

