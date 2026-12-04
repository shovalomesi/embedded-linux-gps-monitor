/*
 * GPS UART Monitor - NMEA Unit Tests
 * CR-13: Independent NMEA parser testing
 */

#include "nmea.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

static int passed = 0;
static int total = 0;

/* Generate an NMEA sentence with a valid checksum */
static void make_sentence(char *buffer, size_t size,
                          const char *body)
{
    unsigned char checksum = 0;

    for (const char *p = body; *p; p++) {
        checksum ^= (unsigned char)*p;
    }

    snprintf(buffer, size, "$%s*%02X",
             body, (unsigned int)checksum);
}

/* Report an individual test result */
static void check(const char *name, int condition)
{
    total++;

    if (condition)
        passed++;

    printf("[%s] %s\n",
           condition ? "PASS" : "FAIL", name);
}

int main(void)
{
    char line[256];
    gps_data_t data;
    nmea_result_t result;

    printf("\nGPS UART Monitor - NMEA Unit Tests\n");
    printf("========================================\n");

    /* Test 1: Valid GPS fix */
    make_sentence(line, sizeof(line),
        "GPGGA,123519,4807.038,N,01131.000,E,"
        "1,08,0.9,545.4,M,46.9,M,,");

    result = parse_gga(line, &data);

    check("Valid GGA message",
          result == NMEA_VALID);

    check("UTC time",
          result == NMEA_VALID &&
          data.time_available &&
          data.hour == 12 &&
          data.minute == 35 &&
          data.second == 19);

    check("GPS fix quality",
          result == NMEA_VALID && data.fix == 1);

    check("Latitude conversion",
          result == NMEA_VALID &&
          fabs(data.latitude - 48.117300) < 0.000001);

    check("Longitude conversion",
          result == NMEA_VALID &&
          fabs(data.longitude - 11.516667) < 0.000001);

    check("Satellite count",
          result == NMEA_VALID &&
          data.satellites_available &&
          data.satellites == 8);

    check("HDOP value",
          result == NMEA_VALID &&
          data.hdop_available &&
          fabs(data.hdop - 0.9) < 0.000001);

    check("Altitude value",
          result == NMEA_VALID &&
          data.altitude_available &&
          fabs(data.altitude - 545.4) < 0.000001);

    /* Test 2: Southern and western coordinates */
    make_sentence(line, sizeof(line),
        "GNGGA,123519,4807.038,S,01131.000,W,"
        "1,08,0.9,545.4,M,46.9,M,,");

    result = parse_gga(line, &data);

    check("Southern latitude",
          result == NMEA_VALID &&
          fabs(data.latitude + 48.117300) < 0.000001);

    check("Western longitude",
          result == NMEA_VALID &&
          fabs(data.longitude + 11.516667) < 0.000001);

    /* Test 3: Cold start without GPS fix */
    make_sentence(line, sizeof(line),
        "GPGGA,,,,,,0,00,99.99,,,,,,");

    result = parse_gga(line, &data);

    check("Cold start - no fix",
          result == NMEA_VALID && data.fix == 0);

    check("Cold start - unavailable UTC",
          result == NMEA_VALID && !data.time_available);

    /* Test 4: Invalid checksum */
    make_sentence(line, sizeof(line),
        "GPGGA,123519,4807.038,N,01131.000,E,"
        "1,08,0.9,545.4,M,46.9,M,,");

    size_t length = strlen(line);

    line[length - 1] =
        line[length - 1] == '0' ? '1' : '0';

    check("Invalid checksum rejected",
          parse_gga(line, &data) == NMEA_INVALID);

    /* Test 5: Invalid coordinates */
    make_sentence(line, sizeof(line),
        "GPGGA,123519,4860.000,N,01131.000,E,"
        "1,08,0.9,545.4,M,46.9,M,,");

    check("Invalid coordinates rejected",
          parse_gga(line, &data) ==
          NMEA_INVALID_COORDINATES);

    /* Test 6: Invalid UTC */
    make_sentence(line, sizeof(line),
        "GPGGA,999999,4807.038,N,01131.000,E,"
        "1,08,0.9,545.4,M,46.9,M,,");

    check("Invalid UTC rejected",
          parse_gga(line, &data) == NMEA_INVALID);

    /* Test 7: Unsupported sentence type */
    make_sentence(line, sizeof(line),
        "GPRMC,123519,A,4807.038,N,01131.000,E");

    check("Unsupported sentence rejected",
          parse_gga(line, &data) == NMEA_INVALID);

    printf("========================================\n");
    printf("Results: %d/%d passed\n", passed, total);

    return passed == total ? 0 : 1;
}