#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>           // Cần cho clock_gettime
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <termios.h>
#include <linux/types.h>  // Thêm dòng này để dùng __u8, __u16

// I2C specific headers (Thường cần: linux/i2c-dev.h)
#include <linux/i2c-dev.h> 
//#include <linux/i2c-smbus.h> // Cần nếu dùng i2c_smbus_read_byte_data

// --- CẤU HÌNH ---
#define GPIO_PIN 4                      // GPIO0_A4 (Global Offset 4)
#define UDP_SERVER_IP "192.168.1.100"   // Thay bằng IP đích muốn gửi đến
#define UDP_SERVER_PORT 5005
#define UDP_LISTEN_PORT 5006
#define I2C_BUS_PATH "/dev/i2c-3"       // Sử dụng I2C-0
#define I2C_ADDRESS 0x68                // Địa chỉ giả định I2C (Ví dụ: MPU6050)
#define I2C_REGISTER 0x75               // Thanh ghi giả định (Ví dụ: WHO_AM_I)
const char* UART_DEVICES[] = {"/dev/ttyS3", "/dev/ttyS4", "/dev/ttyS5"};

// --- BỔ SUNG ĐỊNH NGHĨA THIẾU (FIX LỖI COMPILER) ---
#ifndef I2C_SMBUS_READ
#define I2C_SMBUS_READ  1
#endif

#ifndef I2C_SMBUS_WRITE
#define I2C_SMBUS_WRITE 0
#endif

#ifndef I2C_SMBUS_BYTE_DATA
#define I2C_SMBUS_BYTE_DATA 2
#endif

// Định nghĩa Union bị thiếu
union i2c_smbus_data {
    __u8 byte;
    __u16 word;
    __u8 block[34]; /* block[0] is used for length */
};
// ----------------------------------------------------

// Biến toàn cục cho GPIO
static int gpio_value_fd = -1;
static int gpio_state = 0; // 0 for low, 1 for high

// --- CHỨC NĂNG 1: THIẾT LẬP GPIO (Một lần) ---
void setup_gpio_for_loop(int pin) {
    char path[100];
    int fd;
    
    printf("\n--- Thiết lập GPIO%d cho việc nháy (Setup) ---\n", pin);

    // 1. Export và kiểm tra
    sprintf(path, "/sys/class/gpio/gpio%d/direction", pin);
    if ((fd = open(path, O_WRONLY)) < 0) {
        // Thử export nếu chưa có
        fd = open("/sys/class/gpio/export", O_WRONLY);
        if (fd < 0) { perror("open /sys/class/gpio/export"); return; }
        dprintf(fd, "%d", pin);
        close(fd);
        usleep(100000); // Cần chút thời gian để sysfs tạo thư mục
    } else {
        close(fd); // Đã có, đóng lại
    }

    // 2. Thiết lập direction là output
    sprintf(path, "/sys/class/gpio/gpio%d/direction", pin);
    fd = open(path, O_WRONLY);
    if (fd < 0) { perror("open direction"); return; }
    write(fd, "out", 3);
    close(fd);

    // 3. Mở file 'value' để ghi lặp lại (O_RDWR là an toàn hơn)
    sprintf(path, "/sys/class/gpio/gpio%d/value", pin);
    gpio_value_fd = open(path, O_RDWR);
    if (gpio_value_fd < 0) { 
        perror("open value for loop"); 
        // Thử unexport nếu không thành công để tránh lỗi lần sau
        fd = open("/sys/class/gpio/unexport", O_WRONLY);
        if (fd >= 0) { dprintf(fd, "%d", pin); close(fd); }
        return; 
    }
}

// --- CHỨC NĂNG 1: TOGGLE GPIO (Trong vòng lặp) ---
void toggle_gpio() {
    if (gpio_value_fd < 0) return;
    
    // Đảo trạng thái (0 -> 1, 1 -> 0)
    gpio_state = 1 - gpio_state;
    char val = gpio_state ? '1' : '0';

    // Ghi trạng thái mới
    // Phải lseek về đầu file trước khi ghi (sysfs requirement)
    lseek(gpio_value_fd, 0, SEEK_SET); 
    if (write(gpio_value_fd, &val, 1) < 0) {
        perror("write gpio value");
    }
}

// --- CHỨC NĂNG 2: GỬI TIN NHẮN QUA UART ---
void send_uart_messages() {
    //printf("\n--- Gửi tin nhắn qua 3 cổng UART (Định kỳ) ---\n");
    int fd;
    struct termios tio;
    char message[100];

    for (int i = 0; i < 3; i++) {
        const char *device = UART_DEVICES[i];
        
        // Mở cổng Serial
        fd = open(device, O_WRONLY | O_NOCTTY | O_NDELAY);
        if (fd < 0) {
            fprintf(stderr, "LỖI UART [%s]: %s\n", device, strerror(errno));
            continue;
        }

        // Cấu hình Serial Port (115200 8N1)
        if (tcgetattr(fd, &tio) == 0) {
            cfsetospeed(&tio, B115200);
            cfsetispeed(&tio, B115200);
            // Thiết lập cấu hình raw
            tio.c_cflag |= (CLOCAL | CREAD);
            tio.c_cflag &= ~PARENB;
            tio.c_cflag &= ~CSTOPB;
            tio.c_cflag &= ~CSIZE;
            tio.c_cflag |= CS8;
            tio.c_lflag = 0;
            tio.c_oflag = 0;
            
            tcsetattr(fd, TCSANOW, &tio);
        }

        // Gửi dữ liệu
        sprintf(message, "Hello from Luckfox via %s (Time: %ld)\n", device, time(NULL));
        write(fd, message, strlen(message));
        //printf("[%s] Gửi thành công: %s", device, message);
        
        close(fd);
    }
}

// --- CHỨC NĂNG 3: ĐỌC DỮ LIỆU I2C (Sử dụng IOCTL) ---
int read_i2c_data() {
    printf("\n--- Đọc dữ liệu I2C ---\n");
    int fd;
    int data = -1;
    
    // Cấu trúc cho lệnh I2C_SMBUS, được định nghĩa trong <linux/i2c-dev.h>
    struct i2c_smbus_ioctl_data args;
    union i2c_smbus_data smbus_data;

    // Mở bus I2C
    if ((fd = open(I2C_BUS_PATH, O_RDWR)) < 0) {
        fprintf(stderr, "LỖI I2C: Không thể mở %s. %s\n", I2C_BUS_PATH, strerror(errno));
        return -1;
    }

    // Thiết lập địa chỉ Slave
    if (ioctl(fd, I2C_SLAVE, I2C_ADDRESS) < 0) {
        fprintf(stderr, "LỖI I2C: Không thể thiết lập địa chỉ 0x%x. %s\n", I2C_ADDRESS, strerror(errno));
        close(fd);
        return -1;
    }

    // Cấu hình lệnh Đọc 1 byte từ thanh ghi (SMBUS_READ_BYTE_DATA)
    args.read_write = I2C_SMBUS_READ;
    args.command    = I2C_REGISTER; // Thanh ghi cần đọc (0x75)
    args.size       = I2C_SMBUS_BYTE_DATA;
    args.data       = &smbus_data;

    // Thực hiện lệnh IOCTL
    if (ioctl(fd, I2C_SMBUS, &args) == -1) {
        fprintf(stderr, "LỖI I2C: Không thể đọc thanh ghi 0x%x. %s\n", I2C_REGISTER, strerror(errno));
    } else {
        data = 0xFF & smbus_data.byte; // Lấy giá trị byte đọc được
        printf("Đọc I2C thành công: Thanh ghi 0x%x, Giá trị: 0x%x\n", I2C_REGISTER, data);
    }

    close(fd);
    return data;
}

// --- CHỨC NĂNG 4: THIẾT LẬP LẮNG NGHE UDP (Một lần) ---
int setup_udp_listener() {
    int listen_sock;
    struct sockaddr_in server_addr;

    if ((listen_sock = socket(AF_INET, SOCK_DGRAM, 0)) < 0) {
        perror("UDP socket creation failed");
        return -1;
    }

    // Cấu hình địa chỉ lắng nghe
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(UDP_LISTEN_PORT);

    // Bind socket
    if (bind(listen_sock, (const struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("UDP bind failed");
        close(listen_sock);
        return -1;
    }
    
    // Đặt socket về non-blocking (O_NONBLOCK)
    int flags = fcntl(listen_sock, F_GETFL, 0);
    if (flags < 0) { perror("fcntl F_GETFL failed"); close(listen_sock); return -1; }
    if (fcntl(listen_sock, F_SETFL, flags | O_NONBLOCK) < 0) {
        perror("fcntl F_SETFL O_NONBLOCK failed");
        close(listen_sock);
        return -1;
    }
    
    printf("Đã thiết lập lắng nghe UDP trên cổng %d (Non-blocking).\n", UDP_LISTEN_PORT);
    return listen_sock;
}

// --- CHỨC NĂNG 4: NHẬN VÀ GỬI UDP (Trong vòng lặp) ---
void receive_and_respond_udp(int listen_sock, int i2c_data) {
    if (listen_sock < 0) return;
    
    int bytes_received;
    struct sockaddr_in client_addr;
    socklen_t addr_len = sizeof(client_addr);
    char buffer[1024];
    char response_msg[1024];

    // Nhận dữ liệu (non-blocking - sẽ trả về -1 với errno là EAGAIN/EWOULDBLOCK nếu không có gói tin)
    bytes_received = recvfrom(listen_sock, buffer, 1024, 0, (struct sockaddr *)&client_addr, &addr_len);
    
    if (bytes_received > 0) {
        buffer[bytes_received] = '\0';
        printf("[NHẬN UDP] Từ %s:%d: %s\n", inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port), buffer);

        // Gửi phản hồi
        sprintf(response_msg, "ACK: Received '%s'. I2C Data: 0x%x", buffer, i2c_data);
        
        sendto(listen_sock, (const char *)response_msg, strlen(response_msg), 
               0, (const struct sockaddr *) &client_addr, addr_len);
        printf("[GỬI UDP] Phản hồi tới %s:%d\n", inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));

    } else if (bytes_received < 0) {
        // Kiểm tra xem lỗi có phải là do non-blocking hay không
        if (errno != EAGAIN && errno != EWOULDBLOCK) {
            perror("recvfrom failed (non-blocking)");
        }
        // Không có gói tin, tiếp tục vòng lặp
    }
}

// --- CLEANUP ---
void cleanup_gpio(int pin) {
    if (gpio_value_fd >= 0) {
        close(gpio_value_fd);
        gpio_value_fd = -1;
    }
    int fd = open("/sys/class/gpio/unexport", O_WRONLY);
    if (fd >= 0) {
        dprintf(fd, "%d", pin);
        close(fd);
    }
}


// --- MAIN (Vòng lặp) ---
int main() {
    
    // --- 1. Thiết lập GPIO một lần ---
    setup_gpio_for_loop(GPIO_PIN);
    if (gpio_value_fd < 0) {
        fprintf(stderr, "LỖI: Không thể thiết lập GPIO. Thoát.\n");
        return 1;
    }

    // --- 2. Thiết lập lắng nghe UDP một lần (Non-blocking) ---
    int udp_listen_sock = setup_udp_listener();
    if (udp_listen_sock < 0) {
        fprintf(stderr, "CẢNH BÁO: Không thể thiết lập UDP Listener. Vẫn chạy tiếp.\n");
    }

    // Biến cho các tác vụ định kỳ
    const long uart_period_ms = 100; // Gửi UART mỗi 5 giây
    const long blink_toggle_delay_us = 250000; // Toggle mỗi 250ms (Chu kỳ 500ms)
    long last_uart_time_ms = 0;
    
    // Lấy thời gian bắt đầu
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    last_uart_time_ms = ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
    
    printf("\n--- BẮT ĐẦU VÒNG LẶP CHÍNH (Loop 500ms) ---\n");
    
    while (1) {
        
        // --- 1. Nháy GPIO (Toggle) ---
        toggle_gpio();
        
        // Lấy thời gian hiện tại
        clock_gettime(CLOCK_MONOTONIC, &ts);
        long current_time_ms = ts.tv_sec * 1000 + ts.tv_nsec / 1000000;

        // --- 2. Gửi bản tin UART định kỳ (mỗi 5s) ---
        if (current_time_ms - last_uart_time_ms >= uart_period_ms) {
            send_uart_messages(); // Mở, gửi, đóng
            last_uart_time_ms = current_time_ms;
        }

        // --- 3. Đọc I2C (Giả định) ---
        int i2c_data = read_i2c_data(); 
        //int i2c_data = 0xAA; // Giá trị giả định

        // --- 4. Xử lý UDP (Non-blocking - rất nhanh) ---
        receive_and_respond_udp(udp_listen_sock, i2c_data); 
        
        // --- Delay để hoàn thành chu kỳ nháy 250ms ---
        usleep(blink_toggle_delay_us);
    }

    // Cleanup (Mã này sẽ không chạy trừ khi vòng lặp bị ngắt)
    if (udp_listen_sock >= 0) close(udp_listen_sock);
    cleanup_gpio(GPIO_PIN);

    return 0;
}