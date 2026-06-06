#define _DEFAULT_SOURCE
#include "at.h"
#include "serial.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_URCS      32
#define MAX_RESP_LINES 64
#define LINE_BUF      512

static int  g_fd      = -1;
static bool g_running = false;
static pthread_t g_reader_tid;

static pthread_mutex_t g_mu   = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_cond = PTHREAD_COND_INITIALIZER;

/* Protected by g_mu */
static char        *g_resp_lines[MAX_RESP_LINES];
static int          g_resp_nlines;
static at_result_t  g_resp_result;
static bool         g_resp_ready;
static bool         g_cmd_pending;
static bool         g_prompt_seen;  /* modem sent '> ' input prompt */

static struct {
    char         prefix[48];
    urc_handler_t fn;
    void         *ctx;
} g_urcs[MAX_URCS];
static int g_nurc;

void at_register_urc(const char *prefix, urc_handler_t fn, void *ctx) {
    if (g_nurc >= MAX_URCS) return;
    strncpy(g_urcs[g_nurc].prefix, prefix, sizeof(g_urcs[g_nurc].prefix) - 1);
    g_urcs[g_nurc].fn  = fn;
    g_urcs[g_nurc].ctx = ctx;
    g_nurc++;
}

static bool is_final(const char *line, at_result_t *out) {
    static const struct { const char *s; at_result_t r; } T[] = {
        { "OK",         AT_OK        },
        { "ERROR",      AT_ERROR     },
        { "NO CARRIER", AT_NO_CARRIER},
        { "BUSY",       AT_BUSY      },
        { "NO ANSWER",  AT_NO_ANSWER },
    };
    for (size_t i = 0; i < sizeof(T)/sizeof(*T); i++) {
        if (strcmp(line, T[i].s) == 0) { *out = T[i].r; return true; }
    }
    if (strncmp(line, "+CME ERROR:", 11) == 0) { *out = AT_CME_ERROR; return true; }
    if (strncmp(line, "+CMS ERROR:", 11) == 0) { *out = AT_CMS_ERROR; return true; }
    return false;
}

static bool line_is_urc(const char *line) {
    for (int i = 0; i < g_nurc; i++)
        if (strncmp(line, g_urcs[i].prefix, strlen(g_urcs[i].prefix)) == 0)
            return true;
    return false;
}

static void dispatch_urc(const char *line) {
    for (int i = 0; i < g_nurc; i++)
        if (strncmp(line, g_urcs[i].prefix, strlen(g_urcs[i].prefix)) == 0)
            g_urcs[i].fn(line, g_urcs[i].ctx);
}

static void *reader_thread(void *arg) {
    (void)arg;
    char buf[LINE_BUF];

    while (g_running) {
        int n = serial_readline(g_fd, buf, sizeof(buf), 100);
        if (n < 0) {
            /* Timeout: check for input-prompt (SMS/USSD sends '> ' with no newline) */
            if (buf[0] == '>' && (buf[1] == ' ' || buf[1] == '\0')) {
                pthread_mutex_lock(&g_mu);
                if (g_cmd_pending && !g_prompt_seen) {
                    g_prompt_seen = true;
                    pthread_cond_signal(&g_cond);
                }
                pthread_mutex_unlock(&g_mu);
            }
            continue;
        }
        if (n == 0) continue;  /* blank line */

        at_result_t final_result;
        bool final = is_final(buf, &final_result);

        pthread_mutex_lock(&g_mu);

        if (g_cmd_pending && !final && !line_is_urc(buf)) {
            /* Response data for current command */
            if (g_resp_nlines < MAX_RESP_LINES)
                g_resp_lines[g_resp_nlines++] = strdup(buf);
            pthread_mutex_unlock(&g_mu);
        } else if (g_cmd_pending && final) {
            /* Command completed */
            g_resp_result = final_result;
            g_resp_ready  = true;
            g_cmd_pending = false;
            pthread_cond_signal(&g_cond);
            pthread_mutex_unlock(&g_mu);
        } else {
            /* URC (or stray final with no command pending) */
            pthread_mutex_unlock(&g_mu);
            dispatch_urc(buf);
        }
    }
    return NULL;
}

int at_init(const char *dev) {
    g_fd = serial_open(dev, B115200);
    if (g_fd < 0) return -1;

    g_running = true;
    if (pthread_create(&g_reader_tid, NULL, reader_thread, NULL) != 0) {
        serial_close(g_fd);
        g_fd = -1;
        return -1;
    }
    return 0;
}

void at_deinit(void) {
    g_running = false;
    pthread_join(g_reader_tid, NULL);
    serial_close(g_fd);
    g_fd = -1;
}

at_response_t *at_cmd(const char *cmd, int timeout_ms) {
    pthread_mutex_lock(&g_mu);
    for (int i = 0; i < g_resp_nlines; i++) { free(g_resp_lines[i]); g_resp_lines[i] = NULL; }
    g_resp_nlines = 0;
    g_resp_ready  = false;
    g_prompt_seen = false;
    g_cmd_pending = true;
    pthread_mutex_unlock(&g_mu);

    char buf[256];
    snprintf(buf, sizeof(buf), "%s\r", cmd);
    serial_write(g_fd, buf);

    struct timespec deadline;
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec  += timeout_ms / 1000;
    deadline.tv_nsec += (long)(timeout_ms % 1000) * 1000000L;
    if (deadline.tv_nsec >= 1000000000L) { deadline.tv_sec++; deadline.tv_nsec -= 1000000000L; }

    pthread_mutex_lock(&g_mu);
    int rc = 0;
    while (!g_resp_ready && !g_prompt_seen && rc == 0)
        rc = pthread_cond_timedwait(&g_cond, &g_mu, &deadline);

    at_response_t *resp = malloc(sizeof(*resp));
    if (g_resp_ready) {
        resp->result = g_resp_result;
        resp->nlines = g_resp_nlines;
        resp->lines  = g_resp_nlines ? malloc(g_resp_nlines * sizeof(char *)) : NULL;
        for (int i = 0; i < g_resp_nlines; i++) {
            resp->lines[i]  = g_resp_lines[i];
            g_resp_lines[i] = NULL;
        }
        g_resp_nlines = 0;
        g_prompt_seen = false;
    } else if (g_prompt_seen) {
        /* Modem waiting for data (e.g. SMS text) — leave g_cmd_pending for at_cmd_continue */
        resp->result  = AT_PROMPT;
        resp->lines   = NULL;
        resp->nlines  = 0;
        g_prompt_seen = false;
    } else {
        /* Timeout */
        g_cmd_pending = false;
        g_prompt_seen = false;
        resp->result  = AT_TIMEOUT;
        resp->lines   = NULL;
        resp->nlines  = 0;
        for (int i = 0; i < g_resp_nlines; i++) { free(g_resp_lines[i]); g_resp_lines[i] = NULL; }
        g_resp_nlines = 0;
    }
    pthread_mutex_unlock(&g_mu);
    return resp;
}

at_response_t *at_cmd_continue(const char *data, int timeout_ms) {
    struct timespec deadline;
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec  += timeout_ms / 1000;
    deadline.tv_nsec += (long)(timeout_ms % 1000) * 1000000L;
    if (deadline.tv_nsec >= 1000000000L) { deadline.tv_sec++; deadline.tv_nsec -= 1000000000L; }

    pthread_mutex_lock(&g_mu);
    g_resp_ready = false;
    pthread_mutex_unlock(&g_mu);

    serial_write(g_fd, data);

    pthread_mutex_lock(&g_mu);
    int rc = 0;
    while (!g_resp_ready && rc == 0)
        rc = pthread_cond_timedwait(&g_cond, &g_mu, &deadline);

    at_response_t *resp = malloc(sizeof(*resp));
    if (rc != 0) {
        g_cmd_pending = false;
        resp->result  = AT_TIMEOUT;
        resp->lines   = NULL;
        resp->nlines  = 0;
        for (int i = 0; i < g_resp_nlines; i++) { free(g_resp_lines[i]); g_resp_lines[i] = NULL; }
        g_resp_nlines = 0;
    } else {
        resp->result = g_resp_result;
        resp->nlines = g_resp_nlines;
        resp->lines  = g_resp_nlines ? malloc(g_resp_nlines * sizeof(char *)) : NULL;
        for (int i = 0; i < g_resp_nlines; i++) {
            resp->lines[i]  = g_resp_lines[i];
            g_resp_lines[i] = NULL;
        }
        g_resp_nlines = 0;
    }
    pthread_mutex_unlock(&g_mu);
    return resp;
}

void at_response_free(at_response_t *r) {
    if (!r) return;
    for (int i = 0; i < r->nlines; i++) free(r->lines[i]);
    free(r->lines);
    free(r);
}

const char *at_result_str(at_result_t r) {
    switch (r) {
    case AT_OK:         return "OK";
    case AT_ERROR:      return "ERROR";
    case AT_TIMEOUT:    return "TIMEOUT";
    case AT_CME_ERROR:  return "CME ERROR";
    case AT_CMS_ERROR:  return "CMS ERROR";
    case AT_NO_CARRIER: return "NO CARRIER";
    case AT_BUSY:       return "BUSY";
    case AT_NO_ANSWER:  return "NO ANSWER";
    case AT_PROMPT:     return "PROMPT";
    }
    return "?";
}
