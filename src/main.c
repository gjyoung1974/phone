#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#ifndef NO_READLINE
#include <readline/readline.h>
#include <readline/history.h>
#endif
#include "at.h"
#include "call.h"
#include "sms.h"
#include "gps.h"
#include "modem.h"

static volatile int g_quit = 0;

static void on_call_event(const call_info_t *info, void *ctx) {
    (void)ctx;
    /* Called from the reader thread — must not touch readline internals.
     * Use write() (async-signal-safe, thread-safe) and let SIGWINCH cause
     * readline to redraw the prompt on the main thread. */
    switch (info->state) {
    case CALL_RINGING: {
        char buf[128];
        int n;
        if (info->number[0])
            n = snprintf(buf, sizeof(buf), "\n*** INCOMING CALL from %s ***\n"
                         "Type 'answer' to pick up or 'hangup' to reject.\n",
                         info->number);
        else
            n = snprintf(buf, sizeof(buf), "\n*** INCOMING CALL ***\n"
                         "Type 'answer' to pick up or 'hangup' to reject.\n");
        write(STDOUT_FILENO, buf, n);
        break;
    }
    case CALL_IDLE:
        write(STDOUT_FILENO, "\n*** CALL ENDED ***\n", 20);
        break;
    default:
        break;
    }
    kill(getpid(), SIGWINCH);
}

static void sighandler(int sig) { (void)sig; g_quit = 1; }

static void print_usage(void) {
    printf(
        "Call:\n"
        "  dial <number>          Place a voice call\n"
        "  answer                 Answer incoming call\n"
        "  hangup                 End current call\n"
        "  dtmf <digits>          Send DTMF tones (0-9 * # A-D)\n"
        "  status                 Show active calls\n"
        "  speaker                Switch audio to speaker\n"
        "  earphone               Switch audio to earphone\n"
        "  volume [0-5]           Get or set call volume\n"
        "  mute / unmute          Mute or unmute microphone\n"
        "SMS:\n"
        "  sms send <num> <text>  Send SMS\n"
        "  sms list               List all SMS messages\n"
        "  sms read <n>           Read message n\n"
        "  sms del <n>            Delete message n\n"
        "GPS:\n"
        "  gps on / off           Enable or disable GPS\n"
        "  gps                    Show current GPS location\n"
        "Modem:\n"
        "  signal                 Show signal quality\n"
        "  info                   Show modem and network info\n"
        "  reset                  Soft-reset modem and wait for it to come back\n"
        "Other:\n"
        "  at <cmd>               Send a raw AT command\n"
        "  help                   Show this help\n"
        "  quit                   Exit\n"
    );
}

static void cmd_at(const char *rest) {
    if (!rest || *rest == '\0') { printf("Usage: at <command>\n"); return; }
    at_response_t *r = at_cmd(rest, 5000);
    if (!r) { printf("No response\n"); return; }
    for (int i = 0; i < r->nlines; i++) printf("%s\n", r->lines[i]);
    printf("%s\n", at_result_str(r->result));
    at_response_free(r);
}

static void cmd_sms(void) {
    char *sub = strtok(NULL, " \t");
    if (!sub) { printf("Usage: sms send|list|read|del ...\n"); return; }

    if (!strcmp(sub, "send")) {
        char *num  = strtok(NULL, " \t");
        char *text = strtok(NULL, "\n");
        if (!num || !text) { printf("Usage: sms send <number> <text>\n"); return; }
        while (*text == ' ') text++;
        sms_send(num, text);
    } else if (!strcmp(sub, "list")) {
        sms_list();
    } else if (!strcmp(sub, "read")) {
        char *idx = strtok(NULL, " \t");
        if (!idx) { printf("Usage: sms read <n>\n"); return; }
        sms_read(atoi(idx));
    } else if (!strcmp(sub, "del")) {
        char *idx = strtok(NULL, " \t");
        if (!idx) { printf("Usage: sms del <n>\n"); return; }
        sms_delete(atoi(idx));
    } else {
        printf("Unknown sms subcommand '%s'\n", sub);
    }
}

static void cmd_gps(void) {
    char *sub = strtok(NULL, " \t");
    if (!sub || !strcmp(sub, "info")) gps_info();
    else if (!strcmp(sub, "on"))  gps_on();
    else if (!strcmp(sub, "off")) gps_off();
    else printf("Usage: gps [on|off]\n");
}

static void cmd_volume(void) {
    char *arg = strtok(NULL, " \t");
    if (!arg) { call_volume(-1); return; }
    int level = atoi(arg);
    if (level < 0 || level > 5) { printf("Volume must be 0-5\n"); return; }
    call_volume(level);
}

int main(int argc, char *argv[]) {
    const char *dev = "/dev/ttyUSB2";
    if (argc > 1) dev = argv[1];

    /* Register URCs before at_init so the reader thread sees them immediately. */
    call_init(on_call_event, NULL);
    sms_init();

    printf("Opening %s...\n", dev);
    if (at_init(dev) < 0) {
        fprintf(stderr, "Failed to open %s: check permissions (are you in 'dialout' group?)\n", dev);
        return 1;
    }

    at_response_t *r = at_cmd("AT", 2000);
    if (!r || r->result != AT_OK) {
        fprintf(stderr, "Modem not responding on %s\n", dev);
        at_response_free(r);
        at_deinit();
        return 1;
    }
    at_response_free(r);

    call_setup_modem();

    signal(SIGINT,  sighandler);
    signal(SIGTERM, sighandler);

    printf("Modem ready.\n");
    print_usage();
    printf("\n");

#ifdef NO_READLINE
    char _linebuf[256];
#endif
    char *line;
    while (!g_quit) {
#ifdef NO_READLINE
        fputs("> ", stdout); fflush(stdout);
        if (!fgets(_linebuf, sizeof(_linebuf), stdin)) break;
        _linebuf[strcspn(_linebuf, "\n")] = '\0';
        line = _linebuf;
#else
        line = readline("> ");
        if (!line) break;
        if (*line) add_history(line);
#endif
        char *tok = strtok(line, " \t\n");
        if (!tok) {
#ifndef NO_READLINE
            free(line);
#endif
            continue;
        }

        if (!strcmp(tok, "quit") || !strcmp(tok, "q") || !strcmp(tok, "exit")) {
#ifndef NO_READLINE
            free(line);
#endif
            break;
        } else if (!strcmp(tok, "help") || !strcmp(tok, "?")) {
            print_usage();
        } else if (!strcmp(tok, "dial")) {
            char *num = strtok(NULL, " \t\n");
            if (!num) printf("Usage: dial <number>\n");
            else      call_dial(num);
        } else if (!strcmp(tok, "answer")) {
            call_answer();
        } else if (!strcmp(tok, "hangup") || !strcmp(tok, "hang") || !strcmp(tok, "h")) {
            call_hangup();
        } else if (!strcmp(tok, "status") || !strcmp(tok, "s")) {
            call_status();
        } else if (!strcmp(tok, "dtmf")) {
            char *digits = strtok(NULL, " \t\n");
            if (!digits) printf("Usage: dtmf <digits>\n");
            else         call_dtmf(digits);
        } else if (!strcmp(tok, "speaker") || !strcmp(tok, "spk")) {
            call_audio_output(3);
        } else if (!strcmp(tok, "earphone") || !strcmp(tok, "ear")) {
            call_audio_output(1);
        } else if (!strcmp(tok, "volume") || !strcmp(tok, "vol")) {
            cmd_volume();
        } else if (!strcmp(tok, "mute")) {
            call_mute(true);
        } else if (!strcmp(tok, "unmute")) {
            call_mute(false);
        } else if (!strcmp(tok, "sms")) {
            cmd_sms();
        } else if (!strcmp(tok, "gps")) {
            cmd_gps();
        } else if (!strcmp(tok, "signal") || !strcmp(tok, "sig")) {
            modem_signal();
        } else if (!strcmp(tok, "info")) {
            modem_info();
        } else if (!strcmp(tok, "reset")) {
            modem_reset();
        } else if (!strcmp(tok, "at")) {
            char *rest = strtok(NULL, "\n");
            cmd_at(rest);
        } else {
            printf("Unknown command '%s'. Type 'help' for commands.\n", tok);
        }

#ifndef NO_READLINE
        free(line);
#endif
    }

    printf("\nShutting down...\n");
    call_hangup();
    at_deinit();
    return 0;
}
