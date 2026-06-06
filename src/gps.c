#include "gps.h"
#include "at.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

void gps_on(void) {
    at_response_t *r = at_cmd("AT+CGPS=1", 3000);
    if (!r || r->result != AT_OK)
        printf("GPS start failed: %s\n", r ? at_result_str(r->result) : "no response");
    else
        printf("GPS enabled.\n");
    at_response_free(r);
}

void gps_off(void) {
    at_response_t *r = at_cmd("AT+CGPS=0", 3000);
    if (!r || r->result != AT_OK)
        printf("GPS stop failed: %s\n", r ? at_result_str(r->result) : "no response");
    else
        printf("GPS disabled.\n");
    at_response_free(r);
}

static void print_gps_info(const char *d) {
    /* +CGPSINFO: HHMM.SSSS,N/S,DDDMM.SSSS,E/W,DDMMYY,HHMMSS.S,alt,speed,course */
    char lat[16]="", ns[4]="", lon[16]="", ew[4]="", date[8]="", tstr[16]="";
    float alt=0, speed=0, course=0;
    int n = sscanf(d, "%15[^,],%3[^,],%15[^,],%3[^,],%7[^,],%15[^,],%f,%f,%f",
                   lat, ns, lon, ew, date, tstr, &alt, &speed, &course);
    if (n < 2 || lat[0] == '\0') {
        printf("No fix (waiting for satellites)\n");
        return;
    }

    double flat, flon;
    sscanf(lat, "%lf", &flat);
    int lat_d = (int)(flat / 100);
    double lat_dd = lat_d + (flat - lat_d * 100) / 60.0;
    if (ns[0] == 'S') lat_dd = -lat_dd;

    sscanf(lon, "%lf", &flon);
    int lon_d = (int)(flon / 100);
    double lon_dd = lon_d + (flon - lon_d * 100) / 60.0;
    if (ew[0] == 'W') lon_dd = -lon_dd;

    printf("Lat      : %.6f\n", lat_dd);
    printf("Lon      : %.6f\n", lon_dd);
    if (date[0] && date[0] != '\0' && n >= 5)
        printf("Date     : %c%c/%c%c/20%c%c\n",
               date[0], date[1], date[2], date[3], date[4], date[5]);
    if (tstr[0] && n >= 6)
        printf("Time     : %c%c:%c%c:%c%c UTC\n",
               tstr[0], tstr[1], tstr[2], tstr[3], tstr[4], tstr[5]);
    if (n >= 7) printf("Altitude : %.1f m\n", alt);
    if (n >= 8) printf("Speed    : %.1f km/h\n", speed);
    if (n >= 9) printf("Course   : %.1f deg\n", course);
}

void gps_info(void) {
    at_response_t *r = at_cmd("AT+CGPSINFO", 5000);
    if (!r) { printf("No response\n"); return; }
    bool found = false;
    for (int i = 0; i < r->nlines; i++) {
        const char *line = r->lines[i];
        if (strncmp(line, "+CGPSINFO:", 10) == 0) {
            const char *d = line + 10;
            if (*d == ' ') d++;
            print_gps_info(d);
            found = true;
        }
    }
    if (!found) printf("No GPS data.\n");
    at_response_free(r);
}
