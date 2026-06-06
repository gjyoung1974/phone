# Phone

A Linux CLI phone for the SIM7600G-H LTE modem.

## Hardware

- **Modem:** SIMCOM SIM7600G-H (USB ID `1e0e:9001`)
- **Interfaces exposed after plug-in:**

| Device | Purpose |
|---|---|
| `/dev/ttyUSB0` | Modem/AT commands |
| `/dev/ttyUSB1` | AT commands (used by this program) |
| `/dev/ttyUSB2` | Diagnostics |
| `/dev/ttyUSB3` | NMEA GPS |
| `/dev/ttyUSB4` | Audio/AT |
| `/dev/cdc-wdm1` | QMI (data connection) |
| `wwp0s20f0u1u1i5` | WWAN network interface |

## Build

Requires `gcc`, `libreadline-dev`.

```bash
make
```

## Run

```bash
sudo ./phone /dev/ttyUSB1
```

Or add yourself to the `dialout` group to avoid sudo:

```bash
sudo usermod -aG dialout $USER
# log out and back in for it to take effect
```

## Commands

```
Call:
  dial <number>          Place a voice call
  answer                 Answer incoming call
  hangup                 End current call
  dtmf <digits>          Send DTMF tones (0-9 * # A-D)
  status                 Show active calls
  speaker                Switch audio to speaker
  earphone               Switch audio to earphone
  volume [0-5]           Get or set call volume
  mute / unmute          Mute or unmute microphone

SMS:
  sms send <num> <text>  Send SMS
  sms list               List all SMS messages
  sms read <n>           Read message n
  sms del <n>            Delete message n

GPS:
  gps on / off           Enable or disable GPS
  gps                    Show current GPS location

Modem:
  signal                 Show signal quality
  info                   Show modem and network info

Other:
  at <cmd>               Send a raw AT command
  help                   Show this help
  quit                   Exit
```

Incoming SMS triggers a `+CMTI` notification printed inline; use `sms read <n>` to fetch it.

## Architecture

```
serial.c/h   — termios serial I/O, readline with per-call deadline
at.c/h       — AT engine: background reader thread separates command
               responses from URCs; at_cmd() sends and waits
call.c/h     — dial/answer/hangup/status; registers RING/CLIP/NO CARRIER URCs
sms.c/h      — send/list/read/delete SMS; registers +CMTI URC for incoming
gps.c/h      — GNSS power on/off and position query
modem.c/h    — signal quality and modem/network info
main.c       — readline-based CLI
```

## Audio

Call *control* (dial, answer, hangup) works over AT commands on the serial port. Voice *audio* is separate and goes through the modem's physical pins, not over USB serial.

Three options in order of effort:

**1. Hardware audio pins (fastest)**
Wire the modem's SPKP/SPKN and MICP/MICN to a speaker and electret mic. Analog, no software config needed.

**2. USB PCM audio**
Try from the CLI:
```
at AT+CPCMREG=1
```
If the modem supports it, a USB sound card will appear (`aplay -l`). Audio can then be piped through ALSA.

**3. AT+CAUDIO routing**
Software audio path configuration — fall back to this if neither option above works.


-----

