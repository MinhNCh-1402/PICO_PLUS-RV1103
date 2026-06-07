#include "include/gps_module.h"
#include "include/modbus_handler.h"
#include "include/mpu6050.h"
#include "include/uart_handler.h"
#include "include/web_server.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

// --- GPIO CONFIG ---
#define GPIO_PIN 4 // GPIO0_A4

// --- MUTEX DEFINITIONS ---
pthread_mutex_t gps_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mpu_mutex = PTHREAD_MUTEX_INITIALIZER;

// Global Data for MPU6050
mpu6050_data_t current_mpu_data = {0};

// --- HELPER FUNCTIONS ---
void export_gpio(int pin) {
  int fd = open("/sys/class/gpio/export", O_WRONLY);
  if (fd < 0)
    return;
  dprintf(fd, "%d", pin);
  close(fd);
  usleep(100000); // Wait for sysfs
}

void set_gpio_direction(int pin, const char *dir) {
  char path[64];
  snprintf(path, sizeof(path), "/sys/class/gpio/gpio%d/direction", pin);
  int fd = open(path, O_WRONLY);
  if (fd < 0)
    return;
  write(fd, dir, strlen(dir));
  close(fd);
}

void set_gpio_value(int pin, int value) {
  char path[64];
  snprintf(path, sizeof(path), "/sys/class/gpio/gpio%d/value", pin);
  int fd = open(path, O_WRONLY);
  if (fd < 0)
    return;
  dprintf(fd, "%d", value);
  close(fd);
}

// --- THREAD FUNCTIONS ---

// 1. GPS Thread (UART3)
void *gps_thread_func(void *arg) {
  int fd = *(int *)arg;
  printf("GPS Thread started (FD: %d)\n", fd);
  while (1) {
    pthread_mutex_lock(&gps_mutex);
    gps_process(fd);

    // Timeout check (2 seconds)
    uint32_t now = (uint32_t)time(NULL);
    if (now - current_gps_data.last_rx_time > 2) {
      current_gps_data.connected = 0;
    } else {
      current_gps_data.connected = 1;
    }

    pthread_mutex_unlock(&gps_mutex);
    usleep(10000); // 10ms yield
  }
  return NULL;
}

// 2. RS232 Thread (UART4) - Using Modbus Slave
void *rs232_thread_func(void *arg) {
  int fd = *(int *)arg;
  uint8_t buf[256];
  printf("RS232 Thread started (FD: %d) - Modbus Slave Mode\n", fd);
  while (1) {
    int len = uart_read(fd, (char *)buf, sizeof(buf));
    if (len > 0) {
      modbus_process_request(fd, buf, len, &rs232_modbus_stats);
    }
    usleep(10000); // 10ms yield
  }
  return NULL;
}

// 3. RS485 Thread (UART5) - Using Modbus Slave
void *rs485_thread_func(void *arg) {
  int fd = *(int *)arg;
  uint8_t buf[256];
  printf("RS485 Thread started (FD: %d) - Modbus Slave Mode\n", fd);
  while (1) {
    int len = uart_read(fd, (char *)buf, sizeof(buf));
    if (len > 0) {
      modbus_process_request(fd, buf, len, &rs485_modbus_stats);
    }
    usleep(10000); // 10ms yield
  }
  return NULL;
}

// 4. MPU6050 Thread (I2C3)
void *mpu_thread_func(void *arg) {
  printf("MPU Thread started\n");
  while (1) {
    pthread_mutex_lock(&mpu_mutex);
    mpu6050_read(&current_mpu_data);
    pthread_mutex_unlock(&mpu_mutex);

    static int mpu_cnt = 0;
    mpu_cnt++;
    // if (mpu_cnt % 10 == 0) printf("MPU: P[%.2f] R[%.2f]\n",
    // current_mpu_data.pitch, current_mpu_data.roll);

    usleep(100000); // 100ms polling rate
  }
  return NULL;
}

// 5. Web Server Thread
void *web_thread_func(void *arg) {
  int server_sock = *(int *)arg;
  printf("Web Thread started (Sock: %d)\n", server_sock);

  // Change to Blocking Mode
  int flags = fcntl(server_sock, F_GETFL, 0);
  fcntl(server_sock, F_SETFL, flags & ~O_NONBLOCK);

  while (1) {
    web_server_process(server_sock);
  }
  return NULL;
}

// 6. UDP Streaming Thread
void *udp_thread_func(void *arg) {
  const char *target_ip = "192.168.1.10";
  int target_port = 5000;

  int sock = socket(AF_INET, SOCK_DGRAM, 0);
  if (sock < 0) {
    perror("UDP Socket creation failed");
    return NULL;
  }

  struct sockaddr_in dest_addr;
  memset(&dest_addr, 0, sizeof(dest_addr));
  dest_addr.sin_family = AF_INET;
  dest_addr.sin_port = htons(target_port);
  inet_pton(AF_INET, target_ip, &dest_addr.sin_addr);

  printf("UDP Thread started (Target: %s:%d)\n", target_ip, target_port);

  char json_buffer[512];
  mpu6050_data_t local_mpu;
  gps_data_t local_gps;

  while (1) {
    // Safe Copy MPU Data
    pthread_mutex_lock(&mpu_mutex);
    local_mpu = current_mpu_data;
    pthread_mutex_unlock(&mpu_mutex);

    // Safe Copy GPS Data
    pthread_mutex_lock(&gps_mutex);
    local_gps = current_gps_data;
    pthread_mutex_unlock(&gps_mutex);

    // Format JSON
    // Using int for boolean fix/valid to act as bool in JSON
    snprintf(json_buffer, sizeof(json_buffer),
             "{"
             "\"mpu\":{\"r\":%.2f,\"p\":%.2f,\"t\":%.2f,\"ax\":%.2f,\"ay\":%."
             "2f,\"az\":%.2f},"
             "\"gps\":{\"fix\":%d,\"lat\":%.6f,\"lon\":%.6f}"
             "}",
             local_mpu.roll, local_mpu.pitch, local_mpu.temp_c,
             local_mpu.accel_x, local_mpu.accel_y, local_mpu.accel_z,
             local_gps.valid, local_gps.latitude, local_gps.longitude);

    // Send
    sendto(sock, json_buffer, strlen(json_buffer), 0,
           (struct sockaddr *)&dest_addr, sizeof(dest_addr));

    usleep(100000); // 100ms
  }
  close(sock);
  return NULL;
}

// --- MAIN ---
int main() {
  printf("Starting Luckfox Application (Multithreaded)...\n");

  // 1. GPIO Init
  export_gpio(GPIO_PIN);
  set_gpio_direction(GPIO_PIN, "out");

// 2. Hardware Init
#ifndef GPS_UART_DEVICE
#define GPS_UART_DEVICE "/dev/ttyS4"
#endif
#ifndef RS232_UART_DEVICE
#define RS232_UART_DEVICE "/dev/ttyS3"
#endif
#ifndef RS485_UART_DEVICE
#define RS485_UART_DEVICE "/dev/ttyS5"
#endif

  int uart4_fd = uart_init(RS232_UART_DEVICE, B115200);
  int uart3_fd = uart_init(GPS_UART_DEVICE, B9600);
  int uart5_fd = uart_init(RS485_UART_DEVICE, B9600);

  // MPU Init
  if (mpu6050_init("/dev/i2c-3") != 0) {
    printf("Failed to init MPU6050. Thread will run but read fails.\n");
  }

  // Web Init
  int server_sock = web_server_init();

  // 3. Create Threads
  pthread_t threads[6];

  if (uart4_fd >= 0)
    pthread_create(&threads[0], NULL, gps_thread_func, &uart4_fd);
  if (uart3_fd >= 0)
    pthread_create(&threads[1], NULL, rs232_thread_func, &uart3_fd);
  if (uart5_fd >= 0)
    pthread_create(&threads[2], NULL, rs485_thread_func, &uart5_fd);
  pthread_create(&threads[3], NULL, mpu_thread_func, NULL);
  if (server_sock >= 0)
    pthread_create(&threads[4], NULL, web_thread_func, &server_sock);

  pthread_create(&threads[5], NULL, udp_thread_func, NULL);

  // 4. Main Loop (Heartbeat Only)
  int led_state = 0;
  while (1) {
    set_gpio_value(GPIO_PIN, led_state);
    led_state = !led_state;
    // Blink fast (200ms)
    usleep(100000);
  }

  return 0;
}
