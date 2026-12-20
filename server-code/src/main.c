#include "serial.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <string.h>

static volatile sig_atomic_t running = 1;
static void stop_server(int signal_number) { (void)signal_number; running = 0; }

static void print_usage(const char *program_name)
{ fprintf(stderr, "Usage: %s [--device PATH] [--baud RATE] [--mock] [--once] [--send COMMAND]\n", program_name); }

int main(int argc, char **argv)
{
    const char *device_path = DARKBOX_SERIAL_DEFAULT_DEVICE, *command = NULL; unsigned int baud = 115200; int read_once = 0;
    darkbox_serial serial; char line[DARKBOX_SERIAL_MAX_LINE + 1];
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--mock") == 0) device_path = NULL;
        else if (strcmp(argv[i], "--once") == 0) read_once = 1;
        else if (strcmp(argv[i], "--send") == 0 && i + 1 < argc) command = argv[++i];
        else if (strcmp(argv[i], "--device") == 0 && i + 1 < argc) device_path = argv[++i];
        else if (strcmp(argv[i], "--baud") == 0 && i + 1 < argc) { char *end; unsigned long value = strtoul(argv[++i], &end, 10); if (*end != '\0' || value >  UINT_MAX) { print_usage(argv[0]); return 2; } baud = (unsigned int)value; }
        else { print_usage(argv[0]); return 2; }
    }
    signal(SIGINT, stop_server); signal(SIGTERM, stop_server);
    fprintf(stderr, "[serial] Connection attempt: %s\n", device_path == NULL ? "mock" : device_path);
    if (darkbox_serial_open(&serial, device_path, baud) != 0) { fprintf(stderr, "[serial] Connection failed: %s\n", strerror(errno)); return 1; }
    fprintf(stderr, "[USB] Connected to %s\n", device_path == NULL ? "mock" : device_path);
    if (command && darkbox_serial_send_command(&serial, 1, command) != 0) {
        fprintf(stderr, "[serial] Command write failed: %s\n", strerror(errno));
        darkbox_serial_close(&serial); return 1;
    }
    if (command) fprintf(stderr, "[serial] Sent command id=1 name=%s\n", command);
    while (running) {
        darkbox_measurement measurement; int result = darkbox_serial_read_line(&serial, line, sizeof(line));
        if (result == 0) { fprintf(stderr, "[serial] Connection lost (device disconnected).\n"); break; }
        if (result == -2) { fprintf(stderr, "[serial] Warning: empty or oversized line discarded.\n"); continue; }
        if (result < 0) { if (running) fprintf(stderr, "[serial] Read error: %s\n", strerror(errno)); break; }
        if (darkbox_serial_parse_measurement(line, &measurement) != 0) {
            /* command_result frames are expected replies to host commands */
            if (strstr(line, "\"type\":\"command_result\"") != NULL) fprintf(stderr, "[serial] Pico: %s\n", line);
            else fprintf(stderr, "[serial] Warning: invalid or unsupported message.\n");
        } else {
            printf("[serial] measurement seq=%u humidity=%.3f%% temperature=%.3f C light=%.3f lux uptime=%llu ms\n", measurement.sequence, measurement.humidity_percent, measurement.temperature_celsius, measurement.light_lux, (unsigned long long)measurement.uptime_ms); fflush(stdout);
        }
        if (read_once) break;
    }
    darkbox_serial_close(&serial); fprintf(stderr, "[serial] Closed.\n"); return 0;
}
