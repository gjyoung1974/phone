#include "call.h"
#include "at.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static call_event_fn g_handler;
static void         *g_ctx;
static call_info_t   g_info = { .state = CALL_IDLE };

static void emit(void) {
    if (g_handler) g_handler(&g_info, g_ctx);
}

static void on_ring(const char *line, void *ctx) {
    (void)line; (void)ctx;
    if (g_info.state != CALL_RINGING) {
        g_info.state    = CALL_RINGING;
        g_info.incoming = true;
        emit();
    }
}

static void on_clip(const char *line, void *ctx) {
    (void)ctx;
    /* +CLIP: "number",type,... */
    const char *p = strchr(line, '"');
    if (!p) return;
    p++;
    const char *e = strchr(p, '"');
    if (!e) return;
    size_t n = (size_t)(e - p);
    if (n >= sizeof(g_info.number)) n = sizeof(g_info.number) - 1;
    memcpy(g_info.number, p, n);
    g_info.number[n] = '\0';
}

static void on_no_carrier(const char *line, void *ctx) {
    (void)line; (void)ctx;
    if (g_info.state == CALL_IDLE) return;
    g_info.state      = CALL_IDLE;
    g_info.number[0]  = '\0';
    emit();
}

static void on_busy(const char *line, void *ctx) {
    (void)line; (void)ctx;
    g_info.state      = CALL_IDLE;
    g_info.number[0]  = '\0';
    emit();
}

void call_init(call_event_fn handler, void *ctx) {
    g_handler = handler;
    g_ctx     = ctx;

    at_register_urc("RING",       on_ring,       NULL);
    at_register_urc("+CRING:",    on_ring,       NULL);
    at_register_urc("+CLIP:",     on_clip,       NULL);
    at_register_urc("NO CARRIER", on_no_carrier, NULL);
    at_register_urc("BUSY",       on_busy,       NULL);
}

/* Called by main after at_init() to configure the modem. */
void call_setup_modem(void) {
    at_response_t *r;
    r = at_cmd("ATE0",      1000); at_response_free(r); /* echo off       */
    r = at_cmd("AT+CLIP=1", 1000); at_response_free(r); /* caller ID      */
    r = at_cmd("AT+CRC=1",  1000); at_response_free(r); /* extended RING  */
}

int call_dial(const char *number) {
    char cmd[64];
    /* Trailing semicolon = voice call (not data) */
    snprintf(cmd, sizeof(cmd), "ATD%s;", number);
    at_response_t *r = at_cmd(cmd, 10000);
    int ret = 0;
    if (!r || r->result != AT_OK) {
        fprintf(stderr, "Dial failed: %s\n", r ? at_result_str(r->result) : "no response");
        ret = -1;
    } else {
        g_info.state    = CALL_DIALING;
        g_info.incoming = false;
        strncpy(g_info.number, number, sizeof(g_info.number) - 1);
    }
    at_response_free(r);
    return ret;
}

int call_answer(void) {
    at_response_t *r = at_cmd("ATA", 10000);
    int ret = 0;
    if (!r || r->result != AT_OK) {
        fprintf(stderr, "Answer failed: %s\n", r ? at_result_str(r->result) : "no response");
        ret = -1;
    } else {
        g_info.state = CALL_ACTIVE;
    }
    at_response_free(r);
    return ret;
}

static bool hangup_ok(at_result_t res) {
    return res == AT_OK || res == AT_NO_CARRIER;
}

int call_hangup(void) {
    if (g_info.state == CALL_IDLE) return 0;
    at_response_t *r = at_cmd("AT+CHUP", 5000);
    int ret = 0;
    if (!r || !hangup_ok(r->result)) {
        fprintf(stderr, "Hangup failed\n");
        ret = -1;
    } else {
        g_info.state     = CALL_IDLE;
        g_info.number[0] = '\0';
        emit();
    }
    at_response_free(r);
    return ret;
}

void call_status(void) {
    at_response_t *r = at_cmd("AT+CLCC", 3000);
    if (!r) { printf("Error getting call status\n"); return; }
    if (r->nlines == 0) {
        printf("No active calls.\n");
    } else {
        for (int i = 0; i < r->nlines; i++)
            printf("  %s\n", r->lines[i]);
    }
    at_response_free(r);
}

const call_info_t *call_get_info(void) { return &g_info; }

int call_dtmf(const char *digits) {
    if (g_info.state != CALL_ACTIVE) { printf("No active call.\n"); return -1; }
    for (const char *p = digits; *p; p++) {
        char cmd[16];
        snprintf(cmd, sizeof(cmd), "AT+VTS=%c", *p);
        at_response_t *r = at_cmd(cmd, 3000);
        int ok = r && r->result == AT_OK;
        at_response_free(r);
        if (!ok) { printf("DTMF '%c' failed\n", *p); return -1; }
    }
    return 0;
}

int call_volume(int level) {
    at_response_t *r;
    if (level < 0) {
        r = at_cmd("AT+CLVL?", 3000);
        if (!r) { printf("No response\n"); return -1; }
        for (int i = 0; i < r->nlines; i++) printf("%s\n", r->lines[i]);
        at_response_free(r);
        return 0;
    }
    char cmd[24];
    snprintf(cmd, sizeof(cmd), "AT+CLVL=%d", level);
    r = at_cmd(cmd, 3000);
    if (!r || r->result != AT_OK) {
        printf("Volume set failed\n");
        at_response_free(r);
        return -1;
    }
    printf("Volume: %d\n", level);
    at_response_free(r);
    return 0;
}

int call_audio_output(int mode) {
    char cmd[16];
    snprintf(cmd, sizeof(cmd), "AT+CSDVC=%d", mode);
    at_response_t *r = at_cmd(cmd, 3000);
    if (!r || r->result != AT_OK) {
        printf("Audio switch failed\n");
        at_response_free(r);
        return -1;
    }
    printf("Audio: %s\n", mode == 1 ? "earphone" : "speaker");
    at_response_free(r);
    return 0;
}

int call_mute(bool on) {
    at_response_t *r = at_cmd(on ? "AT+CMUT=1" : "AT+CMUT=0", 3000);
    if (!r || r->result != AT_OK) {
        printf("Mute failed\n");
        at_response_free(r);
        return -1;
    }
    printf("%s\n", on ? "Muted." : "Unmuted.");
    at_response_free(r);
    return 0;
}
