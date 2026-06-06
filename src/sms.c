#include "sms.h"
#include "at.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>

static void on_cmti(const char *line, void *ctx) {
    (void)ctx;
    /* +CMTI: "SM",<index> */
    const char *p = strrchr(line, ',');
    if (!p) return;
    const char *idx = p + 1;
    char buf[80];
    int n = snprintf(buf, sizeof(buf),
                     "\n*** NEW SMS (index %s) — type 'sms read %s' ***\n", idx, idx);
    write(STDOUT_FILENO, buf, n);
    kill(getpid(), SIGWINCH);
}

void sms_init(void) {
    at_register_urc("+CMTI:", on_cmti, NULL);
}

static int set_text_mode(void) {
    at_response_t *r = at_cmd("AT+CMGF=1", 2000);
    int ok = r && r->result == AT_OK;
    at_response_free(r);
    if (!ok) printf("Failed to set SMS text mode\n");
    return ok ? 0 : -1;
}

int sms_send(const char *number, const char *text) {
    if (set_text_mode() < 0) return -1;

    char cmd[64];
    snprintf(cmd, sizeof(cmd), "AT+CMGS=\"%s\"", number);
    at_response_t *r = at_cmd(cmd, 5000);
    if (!r) { printf("No response\n"); return -1; }
    if (r->result != AT_PROMPT) {
        printf("SMS: unexpected: %s\n", at_result_str(r->result));
        at_response_free(r);
        return -1;
    }
    at_response_free(r);

    /* Send text followed by Ctrl-Z to submit */
    char data[512];
    snprintf(data, sizeof(data), "%s\x1a", text);
    r = at_cmd_continue(data, 15000);
    if (!r || r->result != AT_OK) {
        printf("Send failed: %s\n", r ? at_result_str(r->result) : "no response");
        at_response_free(r);
        return -1;
    }
    int ref = -1;
    for (int i = 0; i < r->nlines; i++)
        if (strncmp(r->lines[i], "+CMGS:", 6) == 0)
            sscanf(r->lines[i] + 6, " %d", &ref);
    at_response_free(r);
    if (ref >= 0)
        printf("Sent (ref %d)\n", ref);
    else
        printf("Sent\n");
    return ref;
}

void sms_list(void) {
    if (set_text_mode() < 0) return;
    at_response_t *r = at_cmd("AT+CMGL=\"ALL\"", 10000);
    if (!r) { printf("Error listing messages\n"); return; }
    if (r->nlines == 0) {
        printf("No messages.\n");
    } else {
        for (int i = 0; i < r->nlines; i++)
            printf("%s\n", r->lines[i]);
    }
    at_response_free(r);
}

void sms_read(int index) {
    if (set_text_mode() < 0) return;
    char cmd[32];
    snprintf(cmd, sizeof(cmd), "AT+CMGR=%d", index);
    at_response_t *r = at_cmd(cmd, 5000);
    if (!r) { printf("Error reading message\n"); return; }
    if (r->nlines == 0)
        printf("Not found.\n");
    else
        for (int i = 0; i < r->nlines; i++)
            printf("%s\n", r->lines[i]);
    at_response_free(r);
}

void sms_delete(int index) {
    char cmd[32];
    snprintf(cmd, sizeof(cmd), "AT+CMGD=%d", index);
    at_response_t *r = at_cmd(cmd, 5000);
    if (!r || r->result != AT_OK)
        printf("Delete failed: %s\n", r ? at_result_str(r->result) : "no response");
    else
        printf("Deleted.\n");
    at_response_free(r);
}
