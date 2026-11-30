#include <fcntl.h>
#include <mosquitto/libmosquitto.h>
#include <mosquitto/libmosquitto_callbacks.h>
#include <mosquitto/libmosquitto_connect.h>
#include <mosquitto/libmosquitto_create_delete.h>
#include <mosquitto/libmosquitto_loop.h>
#include <mosquitto/libmosquitto_subscribe.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <mosquitto.h>
#include <cjson/cJSON.h>
#include <getopt.h>
#include "../include/mqtt_client.h"
#include "../include/log.h"
#include "../include/devices.h"

static void usage(const char *prog) {
    fprintf(stderr,
        "Usage: %s [-H host] [-P port] [-o file]\n"
        "  -H HOST   broker host (default: localhost)\n"
        "  -P PORT   broker port (default: 1883)\n"
        "  -o FILE   log received messages and alerts to FILE\n"
        "  -h        show this help\n", prog);
}


int main( int argc, char * argv[] ) {
    //Start the mqtt client
    int opt;
    const char *host = "localhost";
    int port = 1883;
    const char *log_path = NULL;
    while ((opt = getopt(argc, argv, "H:P:o:h")) != -1) {
        switch (opt) {
            case 'H': 
                host = optarg;
                break;
            case 'P':{
                char *end;
                long v = strtol(optarg, &end, 10);
                if (*end != '\0' || end == optarg || v < 1 || v > 65535) {
                    fprintf(stderr, "Invalid port: %s\n", optarg);
                    return 1;
                }
                port = (int)v;}
            break;
            case 'o':
                log_path = optarg;
                break;
            case 'h':
                usage(argv[0]);
                return 0;
            default:
                fprintf(stderr, "Try running with -h\n");
                return 1;
        }
    }

    if (optind < argc) {
        fprintf(stderr, "Unexpected argument: %s\n", argv[optind]);
        return 1;
    }
    int log = log_init(log_path);
    if(log == -1) {
        return -1;
    }
    int rc = mqtt_client(host, port);
    devices_print();
    log_close();
    if (rc == -1) {
        return -1;
    }
    return 0;
}