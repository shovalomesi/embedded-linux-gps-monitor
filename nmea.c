#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#include "nmea.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <math.h>

/* Validate NMEA checksum */
static int validate_checksum(const char *line)
{
    if (line == NULL || line[0] != '$')
        return 0;

    const char *star = strchr(line, '*');

    if (star == NULL)
        return 0;

    /* Require exactly two hexadecimal digits */
    if (strlen(star + 1) != 2)
        return 0;

    unsigned int received;

    if (!isxdigit((unsigned char)star[1]) ||
        !isxdigit((unsigned char)star[2]))
        return 0;

    if (sscanf(star + 1, "%2x", &received) != 1)
        return 0;

    unsigned char checksum = 0;

    /* XOR all characters between '$' and '*' */
    for (const char *p = line + 1; p < star; p++) {
        checksum ^= (unsigned char)*p;
    }

    return checksum == received;
}

/*
 * Convert NMEA coordinates to decimal degrees.
 * Return 1 on success or 0 if the coordinate is invalid.
 */
static int convert_coordinate(const char *value,
                       int max_degrees,
                       double *coordinate)
{
    char *end;

    if (value == NULL || *value == '\0' ||
        coordinate == NULL)
        return 0;
    
    /* Validate NMEA coordinate format */
    int decimal_points = 0;
    int digits = 0;

    for (const char *p = value; *p; p++) {
        if (*p >= '0' && *p <= '9') {
            digits++;
        } else if (*p == '.') {
            decimal_points++;

            if (decimal_points > 1)
                return 0;
        } else {
            return 0;
        }
    }

    if (digits == 0)
        return 0;

    /* Convert the numeric string and check for errors */
    errno = 0;
    double raw = strtod(value, &end);

    if (errno != 0 || end == value || *end != '\0')
        return 0;

    /* Reject invalid values before integer conversion */
    if (!(raw >= 0.0 && raw <= max_degrees * 100.0))
        return 0;

    int degrees = (int)(raw / 100);
    double minutes = raw - degrees * 100;

    /* Validate the coordinate range */
    if (minutes < 0.0 || minutes >= 60.0)
        return 0;

    *coordinate = degrees + minutes / 60.0;

    return 1;
}

/* Validate and parse the number of satellites */
static int parse_satellites(const char *value, long *satellites)
{
    char *end;

    if (value == NULL || *value == '\0' ||
        satellites == NULL)
        return 0;

    /* Accept decimal digits only */
    for (const char *p = value; *p; p++) {
        if (*p < '0' || *p > '9')
            return 0;
    }

    errno = 0;
    long result = strtol(value, &end, 10);

    if (errno != 0 || end == value || *end != '\0')
        return 0;

    if (result < 0 || result > 99)
        return 0;

    *satellites = result;

    return 1;
}

/* Validate and parse a decimal numeric field */
static int parse_decimal(const char *value, double *number)
{
    char *end;
    int digits = 0;
    int decimal_points = 0;

    if (value == NULL || *value == '\0' ||
        number == NULL)
        return 0;

    const char *p = value;

    /* Allow an optional negative sign */
    if (*p == '-')
        p++;

    /* Accept digits and at most one decimal point */
    for (; *p; p++) {
        if (*p >= '0' && *p <= '9') {
            digits++;
        } else if (*p == '.') {
            decimal_points++;

            if (decimal_points > 1)
                return 0;
        } else {
            return 0;
        }
    }

    if (digits == 0)
        return 0;

    errno = 0;
    double result = strtod(value, &end);

    if (errno != 0 || end == value ||
        *end != '\0' || !isfinite(result))
        return 0;

    *number = result;

    return 1;
}

/* Parse a GGA sentence into GPS data */
nmea_result_t parse_gga(char *line, gps_data_t *data)
{
    if (line == NULL || data == NULL)
        return NMEA_INVALID;

    /* Initialize all GPS data fields */
    *data = (gps_data_t){0};

    /* Accept only supported GGA sentences */
    if (strncmp(line, "$GNGGA,", 7) != 0 &&
        strncmp(line, "$GPGGA,", 7) != 0)
        return NMEA_INVALID;

    /* Validate checksum before modifying the sentence */
    if (!validate_checksum(line))
        return NMEA_INVALID;

    char *fields[20] = {0};
    int count = 0;

    /* Split the message, preserving empty fields */
    fields[count++] = line;

    for (char *p = line; *p && count < 20; p++) {
        if (*p == ',') {
            *p = '\0';
            fields[count++] = p + 1;
        }
    }

    /* Validate the minimum number of GGA fields */
    if (count < 10)
        return NMEA_INVALID;

    /* Validate GPS fix quality */
    if (strlen(fields[6]) != 1 ||
        fields[6][0] < '0' || fields[6][0] > '8')
        return NMEA_INVALID;

    data->fix = fields[6][0] - '0';

    /* Validate UTC time */
    data->time_available = (fields[1][0] != '\0');

    if (!data->time_available) {
        if (data->fix != 0)
            return NMEA_INVALID;
    } else {
        if (strlen(fields[1]) < 6)
            return NMEA_INVALID;

        for (int i = 0; i < 6; i++) {
            if (!isdigit((unsigned char)fields[1][i]))
                return NMEA_INVALID;
        }

        if (sscanf(fields[1], "%2d%2d%2d",
                   &data->hour,
                   &data->minute,
                   &data->second) != 3)
            return NMEA_INVALID;

        if (data->hour < 0 || data->hour > 23 ||
            data->minute < 0 || data->minute > 59 ||
            data->second < 0 || data->second > 60)
            return NMEA_INVALID;
    }

    /* A valid NO FIX message requires no coordinates */
    if (data->fix == 0)
        return NMEA_VALID;

    /* Validate and convert GPS coordinates */
    if (!convert_coordinate(fields[2], 90,
                            &data->latitude) ||
        !convert_coordinate(fields[4], 180,
                            &data->longitude) ||
        (strcmp(fields[3], "N") != 0 &&
         strcmp(fields[3], "S") != 0) ||
        (strcmp(fields[5], "E") != 0 &&
         strcmp(fields[5], "W") != 0)) {

        return NMEA_INVALID_COORDINATES;
    }

    /* Apply hemisphere signs */
    if (fields[3][0] == 'S')
        data->latitude = -data->latitude;

    if (fields[5][0] == 'W')
        data->longitude = -data->longitude;

    /* Validate satellite count */
    data->satellites_available =
        parse_satellites(fields[7], &data->satellites);

    /* Validate HDOP */
    data->hdop_available =
        parse_decimal(fields[8], &data->hdop) &&
        data->hdop >= 0.0;

    /* Validate altitude and measurement unit */
    data->altitude_available =
        count > 10 &&
        strcmp(fields[10], "M") == 0 &&
        parse_decimal(fields[9], &data->altitude);

    return NMEA_VALID;
}