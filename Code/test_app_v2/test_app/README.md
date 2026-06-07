# Luckfox UART and Web Server

I have implemented the requested features, modularizing the application into specific handlers for GPS, UART communication, and a Web Server.

## Features Implemented

### 1. UART Handlers
- **GPS (UART 3)**: Reads NMEA data from `/dev/ttyS3`.
- **RS232 (UART 4)** & **RS485 (UART 5)**: Configured for bidirectional communication.

### 2. Web Server (System Monitor)
- Runs on **Port 80** (Default PPPwn service disabled).
- **System Status**:
    - Uptime counter.
    - RAM Usage (Used / Total).
    - Load Average (1m, 5m, 15m).
    - **Process List**: Displays running processes (PID, User, Command).
- **Interface Status**:
    - Real-time GPS data with auto-refresh (5s).
    - Status of RS232 and RS485.

## Evidence of Success

The application is running correctly on the Luckfox board.

![System Monitor](/C:/Users/ADMIN/.gemini/antigravity/brain/052b6ed9-5fb6-4184-825a-73799d21509e/uploaded_media_1769858209591.png)
*Screenshot: Web Dashboard showing System Statistics and Process List.*

## Prerequisites (First Run Only)

### 1. Install Toolchain (Run on PC)
You need to install the ARM cross-compiler.
```bash
sudo apt install gcc-arm-linux-gnueabihf g++-arm-linux-gnueabihf
```
*(Optional) For debugging:*
```bash
sudo apt install gdb-multiarch
```
*Verify installation:*
```bash
arm-linux-gnueabihf-gcc --version
```

### 2. Copy Libraries (Run on PC)
If running for the first time, you must copy the Glibc libraries...
Run these commands on your PC terminal (Replace `192.168.1.199` with your Luckfox IP):

```bash
# 1. Loader (Critical)
scp /usr/arm-linux-gnueabihf/lib/ld-linux-armhf.so.3 root@192.168.1.199:/lib/

# 2. Standard C Lib
scp /usr/arm-linux-gnueabihf/lib/libc-2.31.so root@192.168.1.199:/lib/

# 3. Thread Lib
scp /usr/arm-linux-gnueabihf/lib/libpthread-2.31.so root@192.168.1.199:/lib/

# 4. Dynamic Linker
scp /usr/arm-linux-gnueabihf/lib/libdl-2.31.so root@192.168.1.199:/lib/

# 5. Math Lib
scp /usr/arm-linux-gnueabihf/lib/libm-2.31.so root@192.168.1.199:/lib/

# 6. C++ Standard Lib
scp /usr/arm-linux-gnueabihf/lib/libstdc++.so.6.0.28 root@192.168.1.199:/lib/
```

### 3. Configure Links (Run on Luckfox)
SSH into the board and run these commands to create symbolic links:

```bash
ssh root@192.168.1.199
cd /lib

# Create links
ln -s libc-2.31.so libc.so.6
ln -s libpthread-2.31.so libpthread.so.0
ln -s libdl-2.31.so libdl.so.2
ln -s libm-2.31.so libm.so.6

# Update C++ link (Remove old uClibc link first)
rm libstdc++.so.6
ln -s libstdc++.so.6.0.28 libstdc++.so.6
```

## How to Compile and Run

1.  **Compile**:
    ```bash
    make
    ```

2.  **Deploy** (Transfer to Board):
    ```bash
    scp test_app root@192.168.1.199:/root/
    ```
    *Password: `luckfox`*

3.  **Run** (On Board):
    ```bash
    ./test_app
    ```

4.  **Check**:
    Open browser to `http://<luckfox-ip>/`.
