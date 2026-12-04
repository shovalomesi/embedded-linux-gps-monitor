#ifndef DISPLAY_H
#define DISPLAY_H

#include "nmea.h"

/* Display application startup information */
void display_startup(const char *device);

/* Display parsed GPS data */
void display_gps_data(const gps_data_t *data);

/* Display invalid coordinates error */
void display_coordinate_error(void);

/* Display GPS communication timeout warning */
void display_timeout(void);

/* Display application shutdown information */
void display_shutdown(void);

#endif