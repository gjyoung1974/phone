#include "modem.h"
#include "at.h"
#include "call.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>

void modem_signal(void) {
    at_response_t *r = at_cmd("AT+CSQ", 3000);
    if (!r) { printf("No response\n"); return; }
    for (int i = 0; i < r->nlines; i++) {
        const char *line = r->lines[i];
        if (strncmp(line, "+CSQ:", 5) != 0) continue;
        int rssi = 99, ber = 99;
        sscanf(line + 5, " %d,%d", &rssi, &ber);
        if (rssi == 99) {
            printf("Signal: unknown\n");
        } else {
            int dbm  = -113 + 2 * rssi;
            int bars = rssi < 5 ? 1 : rssi < 10 ? 2 : rssi < 15 ? 3 : rssi < 20 ? 4 : 5;
            printf("Signal: %d/31 (%d dBm) [", rssi, dbm);
            for (int b = 0; b < 5; b++) printf(b < bars ? "#" : ".");
            printf("]\n");
        }
    }
    at_response_free(r);
}

void modem_reset(void) {
    printf("Resetting modem (AT+CFUN=1,1)...\n");
    fflush(stdout);

    at_response_t *r = at_cmd("AT+CFUN=1,1", 5000);
    at_response_free(r);  /* response (or NULL) doesn't matter — reset is in flight */

    /* Give the modem a moment to actually go down before we start polling. */
    struct timespec ts = { .tv_sec = 2, .tv_nsec = 0 };
    nanosleep(&ts, NULL);

    /* Poll up to 30 s, printing a dot each attempt so the user sees progress. */
    struct timespec deadline;
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += 30;

    printf("Waiting for modem");
    fflush(stdout);

    int ready = 0;
    for (;;) {
        struct timespec now;
        clock_gettime(CLOCK_REALTIME, &now);
        if (now.tv_sec > deadline.tv_sec ||
            (now.tv_sec == deadline.tv_sec && now.tv_nsec >= deadline.tv_nsec))
            break;

        putchar('.');
        fflush(stdout);

        r = at_cmd("AT", 1000);
        if (r && r->result == AT_OK) {
            at_response_free(r);
            ready = 1;
            break;
        }
        at_response_free(r);

        ts.tv_sec = 0;
        ts.tv_nsec = 500000000L;
        nanosleep(&ts, NULL);
    }

    if (ready) {
        call_setup_modem();
        printf("\nModem ready.\n");
    } else {
        printf("\nModem did not respond within 30 s.\n");
    }
}

void modem_info(void) {
    static const struct { const char *cmd; const char *label; int ms; } Q[] = {
        { "AT+CGSN",  "IMEI",     3000 },
        { "AT+CGMR",  "Firmware", 3000 },
        { "AT+CNUM",  "Number",   3000 },
        { "AT+COPS?", "Operator", 5000 },
        { "AT+CPSI?", "Network",  5000 },
        { "AT+CREG?", "Reg",      3000 },
    };
    for (size_t i = 0; i < sizeof(Q)/sizeof(*Q); i++) {
        at_response_t *r = at_cmd(Q[i].cmd, Q[i].ms);
        if (!r || r->nlines == 0) { at_response_free(r); continue; }
        for (int j = 0; j < r->nlines; j++)
            printf("%-10s: %s\n", j == 0 ? Q[i].label : "", r->lines[j]);
        at_response_free(r);
    }
}
