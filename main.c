/*
 * Project: GPS UART Monitor
 * Author: Shoval Omesi
 * Platform: BeagleBone Green (Embedded Linux)
 * Language: C
 *
 * Description:
 * Receives NMEA GPS sentences through UART1, validates
 * message checksums, parses GGA messages, and displays
 * GPS positioning information in real time.
 *
 * Features:
 * - UART communication using POSIX termios
 * - NMEA GGA message parsing
 * - Checksum validation
 * - GPS coordinate conversion
 * - Communication timeout detection using poll()
 * - Graceful shutdown using SIGINT
 */

#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#include "uart.h"
#include "nmea.h"
#include "display.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <poll.h>
#include <time.h>

/* UART device and NMEA buffer configuration */
#ifndef GPS_DEVICE
#define GPS_DEVICE "/dev/ttyS1"
#endif

#define LINE_SIZE 256
#define READ_BUFFER_SIZE 256

/* Communication timing configuration */
#define POLL_TIMEOUT_MS 500
#define GPS_TIMEOUT_SEC 5

/* Application termination flag */
static volatile sig_atomic_t running = 1;

/* Handle termination signals */
static void handle_signal(int signum)
{
    (void)signum;
    running = 0;
}

int main(int argc, char *argv[])
{
    /* Default runtime configuration */
    const char *device = GPS_DEVICE;
    speed_t baud_rate = B9600;
    double timeout_sec = GPS_TIMEOUT_SEC;

    /* Parse command-line arguments */
    int opt;

    while ((opt = getopt(argc, argv, "d:b:t:h")) != -1) {
        switch (opt) {
            case 'd':
                device = optarg;
                break;

            case 'b':
                if (strcmp(optarg, "4800") == 0)
                    baud_rate = B4800;
                else if (strcmp(optarg, "9600") == 0)
                    baud_rate = B9600;
                else if (strcmp(optarg, "19200") == 0)
                    baud_rate = B19200;
                else if (strcmp(optarg, "38400") == 0)
                    baud_rate = B38400;
                else if (strcmp(optarg, "57600") == 0)
                    baud_rate = B57600;
                else if (strcmp(optarg, "115200") == 0)
                    baud_rate = B115200;
                else {
                    fprintf(stderr, "Unsupported baud rate: %s\n", optarg);
                    return 1;
                }
                break;

            case 't': {
                char *end;

                errno = 0;
                double value = strtod(optarg, &end);

                if (errno != 0 || end == optarg ||
                    *end != '\0' ||
                    !(value >= 0.1 && value <= 3600.0)) {

                    fprintf(stderr, "Invalid timeout: %s\n", optarg);
                    return 1;
                }

                timeout_sec = value;
                break;
            }

            case 'h':
                printf("Usage: %s [options]\n", argv[0]);
                printf("\nOptions:\n");
                printf("  -d DEVICE   UART device (default: %s)\n", GPS_DEVICE);
                printf("  -b BAUD     Baud rate (default: 9600)\n");
                printf("              Supported: 4800, 9600, 19200,\n");
                printf("              38400, 57600, 115200\n");
                printf("  -t SECONDS  GPS timeout (default: %.1f)\n",
                    (double)GPS_TIMEOUT_SEC);
                printf("              Range: 0.1-3600 seconds\n");
                printf("  -h          Display this help message\n");
                return 0;

            default:
                return 1;
        }
    }

    /* Reject unexpected positional arguments */
    if (optind < argc) {
        fprintf(stderr, "Unexpected argument: %s\n", argv[optind]);
        return 1;
    }

    /* Handle termination signals gracefully */
    struct sigaction sa = {0};
    sa.sa_handler = handle_signal;
    sigemptyset(&sa.sa_mask);

    if (sigaction(SIGINT, &sa, NULL) == -1 ||
        sigaction(SIGTERM, &sa, NULL) == -1 ||
        sigaction(SIGHUP, &sa, NULL) == -1) {

        perror("sigaction failed");
        return 1;
    }

    /* Open and configure the UART device */
    uart_t uart = {.fd = -1};

    if (uart_open(&uart, device, baud_rate) == -1)
        return 1;

    int fd = uart.fd;
   
    display_startup(device);

    char line[LINE_SIZE];
    int position = 0;
    char read_buffer[READ_BUFFER_SIZE];

    /* Track the last valid GGA message */
    struct timespec last_gga_time;

    if (clock_gettime(CLOCK_MONOTONIC, &last_gga_time) == -1) {
        perror("clock_gettime failed");
        uart_close(&uart);
        return 1;
    }

    int warning_shown = 0;
    int exit_status = 0;

    struct pollfd gps_poll = {
        .fd = fd,
        .events = POLLIN,
        .revents = 0
    };

    while (running) {

        /* Wait up to 500 milliseconds for UART data */
        int result = poll(&gps_poll, 1, POLL_TIMEOUT_MS);

        if (result < 0) {
            if (errno == EINTR)
                continue;

            perror("poll failed");
            exit_status = 1;
            break;
        }

        if (!running)
            break;

        if (result > 0) {

            if (gps_poll.revents & (POLLERR | POLLNVAL)) {
                fprintf(stderr, "UART polling error\n");
                exit_status = 1;
                break;
            }

            if (gps_poll.revents & POLLHUP) {
                fprintf(stderr, "UART disconnected\n");
                exit_status = 1;
                break;
            }

            if (gps_poll.revents & POLLIN) {

                ssize_t bytes = read(fd, read_buffer, sizeof(read_buffer));

                if (bytes < 0) {
                    if (errno == EINTR)
                        continue;

                    perror("UART read failed");
                    exit_status = 1;
                    break;
                }

                if (bytes == 0)
                    continue;
                /* Process all bytes received from UART */
                for (ssize_t i = 0; i < bytes; i++) {
                    char ch = read_buffer[i];

                    /* Resynchronize on the start of a new NMEA sentence */
                    if (ch == '$') {
                        position = 0;
                        line[position++] = ch;
                        continue;
                    }

                    /* Ignore bytes until a new NMEA sentence starts */
                    if (position == 0)
                        continue;

                    if (ch == '\n') {
                        line[position] = '\0';

                        gps_data_t data;
                        nmea_result_t parse_result = parse_gga(line, &data);

                        if (parse_result == NMEA_VALID) {
                            display_gps_data(&data);

                            if (clock_gettime(CLOCK_MONOTONIC, &last_gga_time) == -1) {
                                perror("clock_gettime failed");
                                exit_status = 1;
                                break;
                            }

                            warning_shown = 0;

                        } else if (parse_result == NMEA_INVALID_COORDINATES) {
                            display_coordinate_error();
                        }

                        position = 0;
                    }
                    else if (ch != '\r') {
                        if (position < LINE_SIZE - 1) {
                            line[position++] = ch;
                        } else {
                            position = 0;
                        }
                    }
                }
            }
        }
        
        /* Exit the main loop if byte processing failed */
        if (exit_status != 0)
            break;

        /* Measure elapsed time using a monotonic clock */
        struct timespec now;

        if (clock_gettime(CLOCK_MONOTONIC, &now) == -1) {
            perror("clock_gettime failed");
            exit_status = 1;
            break;
        }

        double elapsed =
            difftime(now.tv_sec, last_gga_time.tv_sec) +
            (now.tv_nsec - last_gga_time.tv_nsec) / 1000000000.0;

        /* Warn if no valid GGA message arrives within the timeout */
        if (!warning_shown && elapsed >= timeout_sec) {
            display_timeout();
            warning_shown = 1;
        }
    }

    /* Restore UART configuration and close the device */
    if (uart_close(&uart) == -1)
        exit_status = 1;

    display_shutdown();

    return exit_status;
}

