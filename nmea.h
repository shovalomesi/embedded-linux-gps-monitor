#ifndef NMEA_H
#define NMEA_H

/* Parsed GPS data */
typedef struct {
    int time_available;
    int hour;
    int minute;
    int second;

    int fix;

    double latitude;
    double longitude;

    int satellites_available;
    long satellites;

    int hdop_available;
    double hdop;

    int altitude_available;
    double altitude;
} gps_data_t;


/* GGA parsing result */
typedef enum {
    NMEA_INVALID = 0,
    NMEA_VALID = 1,
    NMEA_INVALID_COORDINATES = -1
} nmea_result_t;

/* Parse a GGA sentence into GPS data */
nmea_result_t parse_gga(char *line, gps_data_t *data);

#endif