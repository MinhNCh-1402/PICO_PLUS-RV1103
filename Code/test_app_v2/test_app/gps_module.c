#include "include/gps_module.h"
#include "include/uart_handler.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <unistd.h>

gps_data_t current_gps_data;

/* ================= NMEA PARSER ================= */

void gps_parse_nmea(char *buffer) {
    if (strncmp(buffer, "$GNGGA", 6) == 0 || strncmp(buffer, "$GPGGA", 6) == 0) {
        char temp[256];
        strncpy(temp, buffer, sizeof(temp) - 1);
        temp[sizeof(temp) - 1] = '\0';

        char *token = strtok(temp, ",");
        int field = 0;
        double raw_lat = 0.0, raw_lon = 0.0;
        char lat_dir = 'N', lon_dir = 'E';

        while (token) {
            switch (field) {
                case 1: // UTC Time (hhmmss.ss)
                    strncpy(current_gps_data.time, token, sizeof(current_gps_data.time) - 1);
                    current_gps_data.time[sizeof(current_gps_data.time) - 1] = '\0';
                    break;
                case 2: // Latitude (ddmm.mmmm)
                    raw_lat = atof(token);
                    break;
                case 3: // N/S Indicator
                    lat_dir = token[0];
                    break;
                case 4: // Longitude (dddmm.mmmm)
                    raw_lon = atof(token);
                    break;
                case 5: // E/W Indicator
                    lon_dir = token[0];
                    break;
                case 6: // Fix Quality
                    current_gps_data.fix_quality = atoi(token);
                    break;
                case 7: // Number of Satellites
                    current_gps_data.satellites = atoi(token);
                    break;
                // We could parse additional fields (e.g., altitude) here if needed.
            }
            token = strtok(NULL, ",");
            field++;
        }

        // Convert raw latitude (ddmm.mmmm) to decimal degrees
        if (raw_lat > 0.0) {
            int deg = (int)(raw_lat / 100.0);
            double minutes = raw_lat - (deg * 100.0);
            current_gps_data.latitude = deg + minutes / 60.0;
            if (lat_dir == 'S') {
                current_gps_data.latitude = -current_gps_data.latitude;
            }
        }
        // Convert raw longitude (dddmm.mmmm) to decimal degrees
        if (raw_lon > 0.0) {
            int deg = (int)(raw_lon / 100.0);
            double minutes = raw_lon - (deg * 100.0);
            current_gps_data.longitude = deg + minutes / 60.0;
            if (lon_dir == 'W') {
                current_gps_data.longitude = -current_gps_data.longitude;
            }
        }

        // Format UTC time from "hhmmss" to "hh:mm:ss" for readability
        if (strlen(current_gps_data.time) >= 6) {
            int hh = (current_gps_data.time[0] - '0') * 10 + (current_gps_data.time[1] - '0');
            int mm = (current_gps_data.time[2] - '0') * 10 + (current_gps_data.time[3] - '0');
            int ss = (current_gps_data.time[4] - '0') * 10 + (current_gps_data.time[5] - '0');
            snprintf(current_gps_data.time, sizeof(current_gps_data.time),
                     "%02d:%02d:%02d", hh, mm, ss);
        }

        // Update validity
        current_gps_data.valid = (current_gps_data.fix_quality > 0) ? 1 : 0;

        printf("[GPS] Time=%s Lat=%.6f Lon=%.6f Fix=%d Sats=%d\n",
               current_gps_data.time,
               current_gps_data.latitude,
               current_gps_data.longitude,
               current_gps_data.fix_quality,
               current_gps_data.satellites);
    }
}

/* ================= UART PROCESS ================= */

void gps_process(int fd) {
    static char rxbuf[1024];
    static int rxlen = 0;

    char buf[256];
    int len = uart_read(fd, buf, sizeof(buf));

    if (len < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            usleep(2000);
            return;
        }
        perror("[GPS] UART read error");
        usleep(10000);
        return;
    }
    if (len == 0) {
        usleep(2000);
        return;
    }

    current_gps_data.last_rx_time = (uint32_t)time(NULL);
    current_gps_data.connected   = 1;

    for (int i = 0; i < len; i++) {
        char c = buf[i];
        if (c == '\r') continue;

        if (c == '\n') {
            rxbuf[rxlen] = '\0';
            if (rxlen > 6 && rxbuf[0] == '$') {
                strncpy(current_gps_data.last_raw, rxbuf,
                        sizeof(current_gps_data.last_raw) - 1);
                current_gps_data.last_raw[sizeof(current_gps_data.last_raw) - 1] = '\0';
                gps_parse_nmea(rxbuf);
            }
            rxlen = 0;
        } else {
            if (rxlen < (int)sizeof(rxbuf) - 1) {
                rxbuf[rxlen++] = c;
            } else {
                rxlen = 0;
            }
        }
    }
}

/* ================= GPS STATUS ================= */

void gps_status_update(void) {
    time_t now = time(NULL);
    if ((now - current_gps_data.last_rx_time) > 2) {
        current_gps_data.connected = 0;
        current_gps_data.valid = 0;
    }
}
