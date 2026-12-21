#include "serial.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t running = 1;
static void stop_server(int signal_number) { (void)signal_number; running = 0; }

static void usage(const char *name)
{
    fprintf(stderr, "Usage: %s [--device PATH] [--baud RATE] [--mock] [--once] [--send COMMAND]\n", name);
}

static void process_console_line(char *input, darkbox_serial *serial, uint32_t *next_id)
{
    char *p = input;
    while (isspace((unsigned char)*p)) ++p;
    if (strncmp(p, "interval", 8) == 0 && isspace((unsigned char)p[8])) {
        char *value = p + 8;
        while (isspace((unsigned char)*value)) ++value;
        errno = 0;
        char *end;
        unsigned long interval = strtoul(value, &end, 10);
        while (isspace((unsigned char)*end)) ++end;
        if (errno || end == value || *end || interval > UINT32_MAX ||
            interval < DARKBOX_SERIAL_MIN_INTERVAL_MS || interval > DARKBOX_SERIAL_MAX_INTERVAL_MS) {
            fprintf(stderr, "[console] Usage: interval %u..%u ms\n", DARKBOX_SERIAL_MIN_INTERVAL_MS, DARKBOX_SERIAL_MAX_INTERVAL_MS);
            return;
        }
        uint32_t id = (*next_id)++;
        if (darkbox_serial_set_interval(serial, id, (uint32_t)interval) == 0)
            fprintf(stderr, "[console] Requested interval=%lu ms (id=%u); waiting for Pico confirmation.\n", interval, id);
        else fprintf(stderr, "[console] Could not send interval command: %s\n", strerror(errno));
    } else if (strcmp(p, "ping") == 0) {
        uint32_t id = (*next_id)++;
        if (darkbox_serial_send_command(serial, id, "ping") == 0) fprintf(stderr, "[console] Sent ping (id=%u).\n", id);
        else fprintf(stderr, "[console] Could not send ping: %s\n", strerror(errno));
    } else if (strcmp(p, "help") == 0) {
        fprintf(stderr, "Commands: interval <100..60000 ms>, ping, help, quit\n");
    } else if (strcmp(p, "quit") == 0) {
        running = 0;
    } else if (*p) {
        fprintf(stderr, "[console] Unknown command. Type 'help'.\n");
    }
}

int main(int argc, char **argv)
{
    const char *device = DARKBOX_SERIAL_DEFAULT_DEVICE, *startup_command = NULL;
    unsigned int baud = 115200;
    int once = 0;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--mock") == 0) device = NULL;
        else if (strcmp(argv[i], "--once") == 0) once = 1;
        else if (strcmp(argv[i], "--send") == 0 && i + 1 < argc) startup_command = argv[++i];
        else if (strcmp(argv[i], "--device") == 0 && i + 1 < argc) device = argv[++i];
        else if (strcmp(argv[i], "--baud") == 0 && i + 1 < argc) {
            char *end; unsigned long value = strtoul(argv[++i], &end, 10);
            if (*end || value > UINT_MAX) { usage(argv[0]); return 2; }
            baud = (unsigned int)value;
        } else { usage(argv[0]); return 2; }
    }

    darkbox_serial serial;
    char line[DARKBOX_SERIAL_MAX_LINE + 1], input[128];
    size_t input_length = 0;
    int stdin_open = !once;
    uint32_t next_id = 1;
    if (darkbox_serial_open(&serial, device, baud) != 0) {
        fprintf(stderr, "[serial] Open failed: %s\n", strerror(errno)); return 1;
    }
    fprintf(stderr, "[serial] Connected to %s. Type 'help' for commands.\n", device ? device : "mock");
    if (startup_command) {
        if (darkbox_serial_send_command(&serial, next_id++, startup_command) != 0)
            fprintf(stderr, "[serial] Startup command failed: %s\n", strerror(errno));
    }
    if (stdin_open && isatty(STDIN_FILENO)) fprintf(stderr, "> ");

    int first_mock = 1;
    while (running) {
        struct pollfd fds[2]; nfds_t count = 0; int serial_index = -1, stdin_index = -1;
        if (!serial.mock) { serial_index = (int)count; fds[count++] = (struct pollfd){serial.fd, POLLIN | POLLERR | POLLHUP, 0}; }
        if (stdin_open) { stdin_index = (int)count; fds[count++] = (struct pollfd){STDIN_FILENO, POLLIN | POLLHUP, 0}; }
        int timeout = serial.mock ? (first_mock ? 0 : 1000) : -1;
        int ready = poll(fds, count, timeout);
        if (ready < 0) { if (errno == EINTR) continue; fprintf(stderr, "[serial] poll failed: %s\n", strerror(errno)); break; }

        if (stdin_index >= 0 && (fds[stdin_index].revents & (POLLIN | POLLHUP))) {
            char ch; ssize_t n = read(STDIN_FILENO, &ch, 1);
            if (n <= 0) stdin_open = 0;
            else if (ch == '\n') {
                input[input_length] = '\0'; process_console_line(input, &serial, &next_id); input_length = 0;
                if (running && stdin_open && isatty(STDIN_FILENO)) fprintf(stderr, "> ");
            } else if (ch != '\r') {
                if (input_length + 1 < sizeof(input)) input[input_length++] = ch;
                else input_length = 0;
            }
        }

        int should_read = serial.mock ? (ready == 0) :
            (serial_index >= 0 && (fds[serial_index].revents & (POLLIN | POLLERR | POLLHUP)));
        if (should_read) {
            first_mock = 0;
            for (;;) {
                int result = darkbox_serial_read_line(&serial, line, sizeof(line));
                if (result == -4) break;
                if (result == -2) { fprintf(stderr, "[serial] Empty/oversized line discarded.\n"); continue; }
                if (result < 0) { fprintf(stderr, "[serial] Read error: %s\n", strerror(errno)); running = 0; break; }
                if (result == 0) { fprintf(stderr, "[serial] Device disconnected.\n"); running = 0; break; }
                darkbox_measurement measurement;
                if (darkbox_serial_parse_measurement(line, &measurement) == 0) {
                    printf("[serial] measurement seq=%u humidity=%.3f%% temperature=%.3f C light=%.3f lux uptime=%llu ms\n",
                           measurement.sequence, measurement.humidity_percent, measurement.temperature_celsius,
                           measurement.light_lux, (unsigned long long)measurement.uptime_ms);
                    fflush(stdout);
                    if (once) running = 0;
                } else if (strstr(line, "\"type\":\"command_result\"") != NULL) {
                    fprintf(stderr, "[serial] Pico response: %s\n", line);
                } else fprintf(stderr, "[serial] Invalid/unsupported frame: %s\n", line);
                if (serial.mock) break;
                if (!running) break;
            }
        }
    }
    darkbox_serial_close(&serial);
    fprintf(stderr, "[serial] Closed.\n");
    return 0;
}
