#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#include "uart.h"

#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>

/* Open and configure the UART device */
int uart_open(uart_t *uart,
              const char *device,
              speed_t baud_rate)
{
    uart->fd = open(device, O_RDONLY | O_NOCTTY);

    if (uart->fd == -1) {
        perror("Cannot open GPS device");
        return -1;
    }

    /* Save the original UART configuration */
    if (tcgetattr(uart->fd, &uart->original_tty) != 0) {
        perror("tcgetattr failed");
        close(uart->fd);
        uart->fd = -1;
        return -1;
    }

    /* Create a working copy */
    struct termios tty = uart->original_tty;

    /* Configure UART: selected baud rate, 8N1, raw mode */
    cfmakeraw(&tty);

    if (cfsetispeed(&tty, baud_rate) == -1 ||
        cfsetospeed(&tty, baud_rate) == -1) {
        perror("Failed to set UART baud rate");
        close(uart->fd);
        uart->fd = -1;
        return -1;
    }

    tty.c_cflag |= CLOCAL | CREAD;
    tty.c_cflag &= ~CSIZE;
    tty.c_cflag |= CS8;
    tty.c_cflag &= ~(PARENB | CSTOPB | CRTSCTS);

    tty.c_cc[VMIN] = 1;
    tty.c_cc[VTIME] = 0;

    /* Apply the new UART configuration */
    if (tcsetattr(uart->fd, TCSANOW, &tty) != 0) {
        perror("tcsetattr failed");
        uart_close(uart);
        return -1;
    }

    /* Discard stale input data */
    if (tcflush(uart->fd, TCIFLUSH) == -1) {
        perror("tcflush failed");
        uart_close(uart);
        return -1;
    }

    return 0;
}


/* Restore the original configuration and close UART */
int uart_close(uart_t *uart)
{
    int status = 0;

    if (uart->fd == -1)
        return 0;

    /* Restore the original UART configuration */
    if (tcsetattr(uart->fd, TCSANOW,
                  &uart->original_tty) == -1) {
        perror("Failed to restore original UART configuration");
        status = -1;
    }

    /* Close the UART device */
    if (close(uart->fd) == -1) {
        perror("close failed");
        status = -1;
    }

    uart->fd = -1;

    return status;
}