#ifndef GPS_MODULE_H
#define GPS_MODULE_H

#include <pthread.h>
#include <stdint.h>


// Structure to hold parsed GPS data
typedef struct {
  double latitude;
  double longitude;
  char time[11]; // HHMMSS.SS
  int fix_quality;
  int satellites;
  int valid;
  char last_raw[256];
  int connected;
  uint32_t last_rx_time;
} gps_data_t;

extern gps_data_t current_gps_data;
extern pthread_mutex_t gps_mutex;

/**
 * @brief Parse NMEA sentence
 * @param buffer Raw NMEA string
 */
void gps_parse_nmea(char *buffer);

/**
 * @brief Read and process data from GPS UART
 */
void gps_process();

#endif // GPS_MODULE_H
