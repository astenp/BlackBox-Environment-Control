#include "darkbox/protocol.h"
#include "darkbox/transport.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <string.h>

static volatile sig_atomic_t running = 1;
static void stop_server(int signal_number) { (void)signal_number; running = 0; }

static void print_usage(const char *program_name)
{ fprintf(stderr, "Usage: %s [--device PATH] [--baud RATE] [--mock] [--once]\n", program_name); }

int main(int argc, char **argv)
{
    const char *device_path = DARKBOX_TRANSPORT_DEFAULT_DEVICE; unsigned int baud = 115200; int read_once = 0;
    darkbox_transport transport; char line[DARKBOX_TRANSPORT_MAX_MESSAGE + 1];
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--mock") == 0) device_path = NULL;
        else if (strcmp(argv[i], "--once") == 0) read_once = 1;
        else if (strcmp(argv[i], "--device") == 0 && i + 1 < argc) device_path = argv[++i];
        else if (strcmp(argv[i], "--baud") == 0 && i + 1 < argc) { char *end; unsigned long value = strtoul(argv[++i], &end, 10); if (*end != '\0' || value >  UINT_MAX) { print_usage(argv[0]); return 2; } baud = (unsigned int)value; }
        else { print_usage(argv[0]); return 2; }
    }
    signal(SIGINT, stop_server); signal(SIGTERM, stop_server);
    fprintf(stderr, "[USB] Connection attempt: %s\n", device_path == NULL ? "mock" : device_path);
    if (darkbox_transport_open(&transport, device_path, baud) != 0) { fprintf(stderr, "[USB] Connection failed: %s\n", strerror(errno)); return 1; }
    fprintf(stderr, "[USB] Connected to %s\n", device_path == NULL ? "mock" : device_path);
    while (running) {
        darkbox_measurement measurement; int result = darkbox_transport_read_line(&transport, line, sizeof(line));
        if (result == 0) { fprintf(stderr, "[USB] Connection lost (device disconnected).\n"); break; }
        if (result == -2) { fprintf(stderr, "[USB] Warning: oversized message discarded.\n"); continue; }
        if (result == -3) { fprintf(stderr, "[USB] Warning: empty message discarded.\n"); continue; }
        if (result < 0) { if (running) fprintf(stderr, "[USB] Read error: %s\n", strerror(errno)); break; }
        if (darkbox_protocol_parse_line(line, &measurement) != DARKBOX_PROTOCOL_OK) {
            fprintf(stderr, "[USB] Warning: invalid JSON message.\n");
        } else {
            printf("[USB] Received:\n%s\n", line); fflush(stdout);
        }
        if (read_once) break;
    }
    darkbox_transport_close(&transport); fprintf(stderr, "[USB] Closed.\n"); return 0;
}
