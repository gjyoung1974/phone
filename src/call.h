#pragma once
#include <stdbool.h>

typedef enum {
    CALL_IDLE,
    CALL_DIALING,
    CALL_RINGING,   /* incoming */
    CALL_ACTIVE,
} call_state_t;

typedef struct {
    call_state_t state;
    bool         incoming;
    char         number[32];
} call_info_t;

typedef void (*call_event_fn)(const call_info_t *info, void *ctx);

void call_init(call_event_fn handler, void *ctx);
void call_setup_modem(void);
int  call_dial(const char *number);
int  call_answer(void);
int  call_hangup(void);
void call_status(void);
const call_info_t *call_get_info(void);

/* In-call controls */
int  call_dtmf(const char *digits);   /* 0-9 * # A-D */
int  call_volume(int level);          /* 0-5, or -1 to query current */
int  call_audio_output(int mode);     /* 1=earphone, 3=speaker */
int  call_mute(bool on);
