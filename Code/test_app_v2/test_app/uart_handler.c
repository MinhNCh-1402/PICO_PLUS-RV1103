#include "include/uart_handler.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>


int gps_fd = -1;
int rs232_fd = -1;
int rs485_fd = -1;

int uart_init(const char *device_path, int baud_rate) {
  int fd;
  struct termios tio;
  speed_t speed;

  switch (baud_rate) {
  case 9600:
    speed = B9600;
    break;
  case 115200:
    speed = B115200;
    break;
  default:
    speed = B9600;
    break;
  }

  // Open UART device
  // O_RDWR: Read and Write
  // O_NOCTTY: No controlling terminal
  // O_NDELAY: Non-blocking open
  fd = open(device_path, O_RDWR | O_NOCTTY | O_NDELAY);
  if (fd < 0) {
    perror("UART: Failed to open device");
    return -1;
  }

  // Clear O_NDELAY flag for configuration (we might want blocking or
  // non-blocking read later) Here we keep it blocking or setup via termios, but
  // usually good to clear NDELAY to ensure we can configure
  fcntl(fd, F_SETFL, 0);

  memset(&tio, 0, sizeof(tio));
  if (tcgetattr(fd, &tio) != 0) {
    perror("UART: tcgetattr failed");
    close(fd);
    return -1;
  }

  // Set Baud Rate
  cfsetospeed(&tio, speed);
  cfsetispeed(&tio, speed);

  // CFLAG
  tio.c_cflag |=
      (CLOCAL | CREAD); // Enable receiver, ignore modem control lines
  tio.c_cflag &= ~CSIZE;
  tio.c_cflag |= CS8;      // 8-bit data
  tio.c_cflag &= ~PARENB;  // No parity
  tio.c_cflag &= ~CSTOPB;  // 1 stop bit
  tio.c_cflag &= ~CRTSCTS; // No hardware flow control

  // LFLAG (Raw mode)
  tio.c_lflag &= ~(ICANON | ECHO | ECHOE | ISIG);

  // OFLAG (Raw output)
  tio.c_oflag &= ~OPOST;

  // IF_LAG (Raw input)
  tio.c_iflag &= ~(IXON | IXOFF | IXANY); // Disable software flow control
  tio.c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL);

  // Timeouts
  // VMIN = 0, VTIME = 0 -> Non-blocking read (return immediately)
  // VMIN = 0, VTIME = 10 -> Read with timeout (1.0s)
  // Here use non-blocking approach usually handled by fcntl O_NONBLOCK later if
  // needed
  tio.c_cc[VMIN] = 0;
  tio.c_cc[VTIME] = 1; // 0.1s timeout

  tcflush(fd, TCIFLUSH);

  if (tcsetattr(fd, TCSANOW, &tio) != 0) {
    perror("UART: tcsetattr failed");
    close(fd);
    return -1;
  }

  // Set to non-blocking explicitly if desired for main loop polling
  fcntl(fd, F_SETFL, FNDELAY);

  return fd;
}

int uart_send(int fd, const char *data, int len) {
  if (fd < 0)
    return -1;
  int count = write(fd, data, len);
  if (count < 0) {
    perror("UART Write Failed");
  }
  return count;
}

int uart_read(int fd, char *buffer, int buffer_size) {
  if (fd < 0)
    return -1;
  int count = read(fd, buffer, buffer_size);
  return count;
}

void uart_close_all() {
  if (gps_fd >= 0)
    close(gps_fd);
  if (rs232_fd >= 0)
    close(rs232_fd);
  if (rs485_fd >= 0)
    close(rs485_fd);
}

int init_all_uarts() {
  // GPS UART 3 - Usually 9600 for NMEA
  gps_fd = uart_init(GPS_UART_DEVICE, 9600);
  if (gps_fd < 0)
    fprintf(stderr, "Failed to init GPS UART\n");
  else
    printf("Initialized GPS UART 3\n");

  // RS232 UART 4 - 115200
  rs232_fd = uart_init(RS232_UART_DEVICE, 115200);
  if (rs232_fd < 0)
    fprintf(stderr, "Failed to init RS232 UART\n");
  else
    printf("Initialized RS232 UART 4\n");

  // RS485 UART 5 - 9600 (Example)
  rs485_fd = uart_init(RS485_UART_DEVICE, 9600);
  if (rs485_fd < 0)
    fprintf(stderr, "Failed to init RS485 UART\n");
  else
    printf("Initialized RS485 UART 5\n");

  return 0;
}
