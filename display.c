#include "display.h"

#include <stdio.h>

/* Clear terminal and display the common GPS header */
static void print_header(void)
{
    printf("\033[2J\033[H");

    printf("\n========================================\n");
    printf("             GPS LIVE DATA              \n");
    printf("========================================\n");
}

/* Display application startup information */
void display_startup(const char *device)
{
    printf("GPS Monitor started.\n");
    printf("Reading from %s\n", device);
    printf("Waiting for GGA messages...\n");
    printf("Press Ctrl+C to stop.\n");

    fflush(stdout);
}


/* Display parsed GPS data */
void display_gps_data(const gps_data_t *data)
{
    print_header();

    if (data->time_available) {
        printf(" UTC Time   : %02d:%02d:%02d\n",
               data->hour,
               data->minute,
               data->second);
    } else {
        printf(" UTC Time   : N/A\n");
    }

    if (data->fix == 0) {
        printf(" GPS Status : NO FIX\n");
        printf(" Waiting for satellite positioning...\n");
    } else {
        printf(" Latitude   : %.6f degrees\n",
               data->latitude);

        printf(" Longitude  : %.6f degrees\n",
               data->longitude);

        /* Display satellite count */
        if (data->satellites_available) {
            printf(" Satellites : %02ld\n",
                   data->satellites);
        } else {
            printf(" Satellites : N/A\n");
        }

        /* Display HDOP */
        if (data->hdop_available) {
            printf(" HDOP       : %.2f\n",
                   data->hdop);
        } else {
            printf(" HDOP       : N/A\n");
        }

        /* Display altitude */
        if (data->altitude_available) {
            printf(" Altitude   : %.2f meters\n",
                   data->altitude);
        } else {
            printf(" Altitude   : N/A\n");
        }

        /* Display GPS fix quality */
        switch (data->fix) {
            case 1:
                printf(" GPS Status : FIX OK (GPS)\n");
                break;

            case 2:
                printf(" GPS Status : DGPS FIX\n");
                break;

            case 3:
                printf(" GPS Status : PPS FIX\n");
                break;

            case 4:
                printf(" GPS Status : RTK FIXED\n");
                break;

            case 5:
                printf(" GPS Status : RTK FLOAT\n");
                break;

            case 6:
                printf(" GPS Status : ESTIMATED (Dead Reckoning)\n");
                break;

            case 7:
                printf(" GPS Status : MANUAL INPUT\n");
                break;

            case 8:
                printf(" GPS Status : SIMULATION\n");
                break;
        }
    }

    printf("========================================\n");

    fflush(stdout);
}


/* Display invalid coordinates error */
void display_coordinate_error(void)
{
    printf("\033[2J\033[H");
    printf("GPS ERROR: Invalid or missing coordinates\n");

    fflush(stdout);
}


/* Display GPS communication timeout warning */
void display_timeout(void)
{
    print_header();
    
    printf(" GPS WARNING: No new GPS data received!\n");
    printf(" Waiting for GPS connection...\n");
    printf("========================================\n");

    fflush(stdout);
}


/* Display application shutdown information */
void display_shutdown(void)
{
    printf("\nGPS Monitor stopped.\n");
    printf("UART port closed.\n");

    fflush(stdout);
}