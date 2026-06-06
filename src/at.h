#pragma once
#include <stdbool.h>

typedef enum {
    AT_OK,
    AT_ERROR,
    AT_TIMEOUT,
    AT_CME_ERROR,
    AT_CMS_ERROR,
    AT_NO_CARRIER,
    AT_BUSY,
    AT_NO_ANSWER,
    AT_PROMPT,   /* modem waiting for input (e.g. SMS '> ' prompt) */
} at_result_t;

typedef struct {
    at_result_t  result;
    char       **lines;
    int          nlines;
} at_response_t;

typedef void (*urc_handler_t)(const char *line, void *ctx);

/* at_register_urc must be called before at_init. */
void at_register_urc(const char *prefix, urc_handler_t fn, void *ctx);

int  at_init(const char *dev);
void at_deinit(void);

/* Send AT command, block until final response or timeout. Caller frees. */
at_response_t *at_cmd(const char *cmd, int timeout_ms);

/* After at_cmd() returns AT_PROMPT, feed the remaining data (include \x1a
 * for SMS Ctrl-Z) and wait for the final response. */
at_response_t *at_cmd_continue(const char *data, int timeout_ms);

void           at_response_free(at_response_t *r);
const char    *at_result_str(at_result_t r);
