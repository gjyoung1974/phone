#include "modem.h"
#include "at.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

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
