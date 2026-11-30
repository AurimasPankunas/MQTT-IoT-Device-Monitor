#include <stdio.h>
#include <stdlib.h>
#include <getopt.h>
#include "../include/mqtt_client.h"
#include "../include/log.h"
#include "../include/devices.h"

/*
 * usage - Print the command-line synopsis to stderr.
 * prog: program name as invoked (argv[0]), used in the usage line.
 */
static void usage(const char *prog) {
    fprintf(stderr,
        "Usage: %s [-H host] [-P port] [-o file]\n"
        "  -H HOST   broker host (default: localhost)\n"
        "  -P PORT   broker port (default: 1883)\n"
        "  -o FILE   log received messages and alerts to FILE\n"
        "  -h        show this help\n", prog);
}


/*
 * main - Parse CLI arguments and run the MQTT monitor.
 * argc/argv: standard process arguments.
 * Returns 0 on a clean shutdown, 1 on invalid arguments or a fatal error.
 *
 * Options: -H host, -P port, -o logfile, -h help.
 */
int main( int argc, char * argv[] ) {
    int opt;
    const char *host = "localhost";
    int port = 1883;
    const char *log_path = NULL;

    /*
     * getopt returns -1 when no options remain. optarg points at the value
     * for options that take one (H, P, o). Invalid options fall through to
     * default, where it prints a hint and exits with a failure status.
     */
    while ((opt = getopt(argc, argv, "H:P:o:h")) != -1) {
        switch (opt) {
            case 'H': 
                host = optarg;
                break;
            case 'P':{
                char *end;
                long v = strtol(optarg, &end, 10);

                /*
                 * Reject anything that is not a complete decimal number:
                 * end == optarg means no digits, *end != '\0' means trailing
                 * garbage, and the range check enforces a valid TCP port.
                 */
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

    /* optind is the index of the first non-option argument; this program
     * takes none, so any leftover argument is a usage error. */
    if (optind < argc) {
        fprintf(stderr, "Unexpected argument: %s\n", argv[optind]);
        return 1;
    }

    /* log_init(NULL) is valid and simply disables file logging. */
    int log_rc = log_init(log_path);
    if (log_rc == -1) {
        return 1;
    }

    /* Blocks here until SIGINT/SIGTERM or a setup failure. */
    int rc = mqtt_client(host, port);

    /*
     * mqtt_client has already stopped its network thread, so reading the
     * device table now is race-free. Print the summary before closing the
     * log so it is included in the -o file.
     */
    devices_print();
    log_close();

    if (rc == -1) {
        return 1;
    }
    return 0;
}