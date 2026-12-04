#ifndef UART_H
#define UART_H

#include <termios.h>

/* UART device state */
typedef struct {
    int fd;
    struct termios original_tty;
} uart_t;

/* Open and configure the UART device */
int uart_open(uart_t *uart,
              const char *device,
              speed_t baud_rate);

/* Restore the original configuration and close UART */
int uart_close(uart_t *uart);

#endif