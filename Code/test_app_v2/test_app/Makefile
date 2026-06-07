# Tên của file thực thi cuối cùng
TARGET = test_app

# --- Phần cấu hình Toolchain ---
# Chỉ cần định nghĩa CROSS_COMPILE, GCC sẽ tự tìm sysroot của nó
CROSS_COMPILE = arm-linux-gnueabihf-
CC      = $(CROSS_COMPILE)gcc
CXX     = $(CROSS_COMPILE)g++

# --- Phần cấu hình cờ biên dịch và liên kết ---
# Xóa bỏ các tham chiếu đến SYSROOT_PATH
CPPFLAGS := -I. -I./include
CFLAGS   := -Wall -O2 -g
LDFLAGS  := -lm -lrt -lpthread #-li2c 
# Giữ lại -li2c

# --- Phần tự động tìm kiếm file mã nguồn (Giữ nguyên) ---
SRCS := $(shell find . -name '*.c')
OBJS := $(SRCS:.c=.o)
DEPS := $(OBJS:.o=.d)

# --- Phần định nghĩa các quy tắc (Rules) (Giữ nguyên) ---
all: $(TARGET)

$(TARGET): $(OBJS)
	@echo "Linking target: $@"
	# Xóa bỏ --sysroot
	$(CC) -o $@ $^ $(LDFLAGS)

%.o: %.c
	@echo "Compiling: $<"
	# Xóa bỏ --sysroot
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@ -MMD -MP -MF"$(@:%.o=%.d)"

clean:
	@echo "Cleaning project..."
	rm -f $(TARGET) $(OBJS) $(DEPS)

-include $(DEPS)

.PHONY: all clean