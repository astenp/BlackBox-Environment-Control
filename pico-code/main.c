/**
*    Raspberry Pi Pico sensor board  
* 
*    Date: 23.11.2026
*    Authors: Bartlomiej Sokal, Przemyslaw Lukaszyk
**/

#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/stdio_usb.h"
#include "tusb.h"
#include "hardware/i2c.h"
#include "hardware/uart.h"
#include "hts221.h"
#include "stlm75.h"
#include "tsl25721.h"

// I2C defines
#define I2C_PORT i2c0
#define I2C_SDA 8
#define I2C_SCL 9

// i2c slave address defines for sensors
#define STLM75_ADDR   0x48
#define TSL25721_ADDR 0x39
#define LPS331_ADDR   0x5D
#define HTS221_ADDR   0x5F

// LPS331 reg map defines

// UART defines
// By default the stdout UART is `uart0`, so we will use the second one
#define UART_ID uart1
#define BAUD_RATE 115200

// Use pins 4 and 5 for UART1
// Pins can be changed, see the GPIO function select table in the datasheet for information on GPIO assignments
#define UART_TX_PIN 4
#define UART_RX_PIN 5

#define DEFAULT_INTERVAL_MS 1000U
#define MIN_INTERVAL_MS 100U
#define MAX_INTERVAL_MS 60000U

static char command_line[256];
static size_t command_length;

/* USB CDC receive is polled so sensor reads and the one-second cadence continue. */
static int json_uint(const char *line, const char *key, unsigned long *value)
{
    char field[40];
    if (snprintf(field, sizeof(field), "\"%s\":", key) >= (int)sizeof(field)) return 0;
    const char *p = strstr(line, field);
    if (!p) return 0;
    p += strlen(field);
    char *end;
    unsigned long parsed = strtoul(p, &end, 10);
    if (end == p || (*end != ',' && *end != '}')) return 0;
    *value = parsed;
    return 1;
}

static void poll_commands(uint32_t *interval_ms)
{
    while (tud_cdc_available()) {
        char ch = (char)tud_cdc_read_char();
        if (ch == '\r') continue;
        if (ch != '\n') {
            if (command_length + 1 < sizeof(command_line)) command_line[command_length++] = ch;
            else command_length = 0; /* discard an oversized frame */
            continue;
        }
        command_line[command_length] = '\0';
        unsigned long parsed_id = 0, requested_interval = 0;
        unsigned id = 0;
        const char *type = strstr(command_line, "\"type\":\"command\"");
        const char *version = strstr(command_line, "\"protocol_version\":1");
        const char *id_field = strstr(command_line, "\"id\":");
        const char *command_field = strstr(command_line, "\"command\":\"");
        if (type && version && id_field && command_field && json_uint(command_line, "id", &parsed_id) && parsed_id <= UINT32_MAX) {
            id = (unsigned)parsed_id;
            const char *name = command_field + strlen("\"command\":\"");
            if (strncmp(name, "ping\"", 5) == 0) {
                printf("{\"type\":\"command_result\",\"protocol_version\":1,\"id\":%u,\"ok\":true,\"message\":\"pong\"}\n", id);
                tud_cdc_write_flush();
            } else if (strncmp(name, "set_interval\"", 13) == 0 && json_uint(command_line, "interval_ms", &requested_interval)) {
                if (requested_interval >= MIN_INTERVAL_MS && requested_interval <= MAX_INTERVAL_MS) {
                    *interval_ms = (uint32_t)requested_interval;
                    printf("{\"type\":\"command_result\",\"protocol_version\":1,\"id\":%u,\"ok\":true,\"message\":\"interval_updated\",\"interval_ms\":%u}\n", id, *interval_ms);
                } else {
                    printf("{\"type\":\"command_result\",\"protocol_version\":1,\"id\":%u,\"ok\":false,\"message\":\"interval_out_of_range\",\"min_interval_ms\":%u,\"max_interval_ms\":%u}\n", id, MIN_INTERVAL_MS, MAX_INTERVAL_MS);
                }
                tud_cdc_write_flush();
            } else {
                printf("{\"type\":\"command_result\",\"protocol_version\":1,\"id\":%u,\"ok\":false,\"message\":\"unsupported\"}\n", id);
                tud_cdc_write_flush();
            }
        }
        command_length = 0;
    }
}

int main()
{
    stdio_init_all();


    // I2C Initialisation 400Khz
    i2c_init(I2C_PORT, 400*1000);
    
    gpio_set_function(I2C_SDA, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL, GPIO_FUNC_I2C);
    // nucleo expander has built in pull-up resistors
    //gpio_pull_up(I2C_SDA);
    //gpio_pull_up(I2C_SCL);

    // UART setup
    //uart_init(UART_ID, BAUD_RATE);
    //gpio_set_function(UART_TX_PIN, GPIO_FUNC_UART);
    //gpio_set_function(UART_RX_PIN, GPIO_FUNC_UART);
    
    //uart_puts(UART_ID, " Hello, UART!\n");

    hts221_wakeup(); 

    // HTS221 calibration
    float H0_rH_x2;
    float H1_rH_x2;
    int16_t H0_T0_OUT;
    int16_t H1_T0_OUT;
    hts221_humidityCalib(&H0_rH_x2, &H1_rH_x2, &H0_T0_OUT, &H1_T0_OUT);

    float T0_degC;
    float T1_degC;
    int16_t T0_OUT;
    int16_t T1_OUT;
    hts221_tempCalib(&T0_degC, &T1_degC, &T0_OUT, &T1_OUT);

    tsl25721_init();

    uint32_t interval_ms = DEFAULT_INTERVAL_MS;
    while (true) {
        poll_commands(&interval_ms);
        float h = hts221_readHumidity(H0_rH_x2,H1_rH_x2,H0_T0_OUT,H1_T0_OUT);
        float t = hts221_readTemp(T0_degC, T1_degC, T0_OUT, T1_OUT);
        float lux = tsl25721_readLux();

        /* USB CDC is polled and the frame is dropped if the host is absent or
         * the endpoint cannot accept it immediately. Sensor acquisition is
         * therefore never held up by a disconnected/slow CM4. */
        static uint32_t sequence = 0;
        char message[256];
        int length = snprintf(message, sizeof(message),
            "{\"type\":\"measurement\",\"protocol_version\":1,\"sequence\":%lu,\"humidity_percent\":%.3f,\"temperature_celsius\":%.3f,\"light_lux\":%.3f,\"uptime_ms\":%llu}\n",
            (unsigned long)sequence++, h, t, lux,
            (unsigned long long)to_ms_since_boot(get_absolute_time()));
        if (length > 0 && length < (int)sizeof(message) &&
            stdio_usb_connected() && tud_cdc_write_available() >= (uint32_t)length) {
            tud_cdc_write(message, (uint32_t)length);
            tud_cdc_write_flush();
        }

        poll_commands(&interval_ms);

        /* Poll between measurements so a live host command is not delayed by
         * the full (possibly long) sampling interval. */
        absolute_time_t sleep_deadline = make_timeout_time_ms(interval_ms);
        while (!time_reached(sleep_deadline)) {
            uint32_t old_interval_ms = interval_ms;
            poll_commands(&interval_ms);
            if (interval_ms != old_interval_ms) sleep_deadline = make_timeout_time_ms(interval_ms);
            sleep_ms(10);
        }
    }
    return 0;
}
