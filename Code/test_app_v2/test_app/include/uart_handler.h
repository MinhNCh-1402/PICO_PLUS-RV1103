#ifndef UART_HANDLER_H
#define UART_HANDLER_H

#include <termios.h>

// UART Device Paths
#define GPS_UART_DEVICE "/dev/ttyS3"
#define RS232_UART_DEVICE "/dev/ttyS4"
#define RS485_UART_DEVICE "/dev/ttyS5"

// Global file descriptors
extern int gps_fd;
extern int rs232_fd;
extern int rs485_fd;

/**
 * @brief Initialize a UART device
 * @param device_path Path to the device (e.g., "/dev/ttyS3")
 * @param baud_rate Baud rate (e.g., 9600, 115200)
 * @return File descriptor on success, -1 on failure
 */
int uart_init(const char *device_path, int baud_rate);

/**
 * @brief Send data to a UART device
 * @param fd File descriptor
 * @param data Data buffer
 * @param len Length of data
 * @return Number of bytes written, or -1 on error
 */
int uart_send(int fd, const char *data, int len);

/**
 * @brief Read data from a UART device (non-blocking)
 * @param fd File descriptor
 * @param buffer Buffer to store data
 * @param buffer_size Size of buffer
 * @return Number of bytes read, or -1 on error (errno=EAGAIN if no data)
 */
int uart_read(int fd, char *buffer, int buffer_size);

/**
 * @brief Close all UART devices
 */
void uart_close_all();

/**
 * @brief Initialize all UARTs for this project
 * @return 0 on success, -1 on failure
 */
int init_all_uarts();

#endif // UART_HANDLER_H
