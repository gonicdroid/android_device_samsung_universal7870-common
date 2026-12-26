/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "fm_bt_proxy.h"
#include "fm_proto.h"
#include "fm_uart.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define SOCKET_ENV      "ANDROID_SOCKET_fmd"
#define SOCKET_PATH     "/dev/socket/fmd"
#define TTY_PATH        "/dev/ttySAC0"
#define RFKILL_PATH     "/sys/class/rfkill/rfkill0/state"
#define FW_DIR          "/vendor/firmware"

#define BAND_LOW_KHZ    87500
#define BAND_HIGH_KHZ   108000
#define DEFAULT_KHZ     100000

#define ARRAY_SIZE(a)   (sizeof(a) / sizeof((a)[0]))

/* Broadcom BCM4343x I2S/PCM pinmux routing into the Exynos7870 AudioMixer. */
static const uint8_t default_pins[FM_PIN_PAYLOAD_LEN] = {
    0x05, 0xf9, 0xf8, 0xf8, 0xf8,
};

/* Broadcom BCM4343x Bluetooth SCO PCM pinmux (restored when FM powers down
 * while sharing the combo chip with Bluetooth over @bt_fm_hci). */
static const uint8_t bt_pcm_pins[FM_PIN_PAYLOAD_LEN] = {
    0x01, 0xb9, 0xb8, 0xb9, 0xb9,
};

struct fmd_state {
    struct fm_bt_proxy *proxy;
    struct fm_uart *uart;
    struct fm_transport *tp;
    uint8_t pins[FM_PIN_PAYLOAD_LEN];
    unsigned int freq_khz;
    int tuned;
    uint8_t volume;
    int muted;
    int audio_i2s;
    int audio_dac;
    int powered;
    int rds_on;
    const char *power_stage;
};

static struct fmd_state fmd;

static void fmd_msleep(int ms)
{
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

static int fm_read_rfkill(void)
{
    char buf[32];
    ssize_t n;
    int fd;

    fd = open(RFKILL_PATH, O_RDONLY);
    if (fd < 0)
        return -1;
    n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0)
        return -1;
    buf[n] = 0;
    return atoi(buf);
}

static void reply(int fd, const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof(buf) - 2, fmt, ap);
    va_end(ap);
    if (n < 0)
        return;
    buf[n++] = '\n';
    (void)!write(fd, buf, n);
}

static int valid_freq(unsigned int khz)
{
    return khz >= BAND_LOW_KHZ && khz <= BAND_HIGH_KHZ;
}

static int parse_u8(const char *s, uint8_t *out)
{
    char *end;
    long v;

    if (!s)
        return -1;
    errno = 0;
    v = strtol(s, &end, 0);
    if (errno || end == s || *end != '\0' || v < 0 || v > 255)
        return -1;
    *out = (uint8_t)v;
    return 0;
}

static void bytes_to_hex(const uint8_t *buf, int len, char *out, int outsz)
{
    static const char digits[] = "0123456789abcdef";
    int i, pos = 0;

    for (i = 0; i < len && pos + 3 < outsz; i++) {
        out[pos++] = digits[buf[i] >> 4];
        out[pos++] = digits[buf[i] & 0x0f];
        out[pos++] = ' ';
    }
    if (pos > 0)
        pos--;
    out[pos] = 0;
}

static int fm_apply_state(struct fm_transport *t)
{
    fmd.power_stage = "fm-enable";
    if (fm_enable(t, fmd.rds_on) < 0)
        return -1;
    fmd.power_stage = "band";
    if (fm_set_band_europe(t) < 0)
        return -1;
    fmd.power_stage = "audio";
    if (fm_set_audio(t, fmd.audio_i2s, fmd.audio_dac, fmd.muted) < 0)
        return -1;
    fmd.power_stage = "volume";
    if (fm_set_volume(t, fmd.volume) < 0)
        return -1;
    fmd.power_stage = "pins";
    if (fm_set_pins(t, fmd.pins) < 0)
        return -1;
    if (fmd.tuned && valid_freq(fmd.freq_khz)) {
        fmd.power_stage = "tune";
        if (fm_tune(t, fmd.freq_khz) < 0)
            return -1;
    }
    return 0;
}

static void fm_drop_transport(int release_uart_only)
{
    if (fmd.proxy) {
        fm_bt_proxy_close(fmd.proxy);
        fmd.proxy = NULL;
    }
    if (fmd.uart) {
        if (release_uart_only)
            fm_uart_release(fmd.uart);
        else
            fm_uart_close(fmd.uart);
        fmd.uart = NULL;
    }
    fmd.tp = NULL;
}

static void fm_power_down(void)
{
    if (!fmd.powered)
        return;
    if (fmd.tp) {
        fm_disable(fmd.tp);
        if (fmd.proxy)
            fm_set_pins(fmd.tp, bt_pcm_pins);
    }
    fm_drop_transport(0);
    fmd.powered = 0;
    fmd.tuned = 0;
    fmd.rds_on = 1;
    fmd.muted = 0;
    fmd.volume = 0xff;
    fmd.audio_i2s = 1;
    fmd.audio_dac = 0;
}

static int fm_power_up(void)
{
    if (fmd.powered)
        return 0;

    fmd.rds_on = 1;
    fmd.muted = 0;
    fmd.volume = 0xff;
    fmd.audio_i2s = 1;
    fmd.audio_dac = 0;
    fmd.tuned = 0;

    fmd.power_stage = "bt-proxy";
    fmd.proxy = fm_bt_proxy_open();
    if (fmd.proxy) {
        fmd.tp = fm_bt_proxy_transport(fmd.proxy);
    } else {
        fmd.power_stage = "transport";
        errno = 0;
        fmd.uart = fm_uart_open(TTY_PATH, RFKILL_PATH, NULL, FW_DIR);
        if (!fmd.uart)
            return errno ? -errno : -EIO;
        fmd.tp = fm_uart_transport(fmd.uart);
    }

    if (fm_apply_state(fmd.tp) < 0) {
        fm_disable(fmd.tp);
        if (fmd.proxy)
            fm_set_pins(fmd.tp, bt_pcm_pins);
        fm_drop_transport(0);
        return -EIO;
    }

    fmd.powered = 1;
    return 0;
}

static int fm_recover_transport(void)
{
    int i;

    if (!fmd.powered)
        return -1;

    if (fmd.proxy) {
        fm_drop_transport(0);
        for (i = 0; i < 50; i++) {
            fmd.proxy = fm_bt_proxy_open();
            if (fmd.proxy) {
                fmd.tp = fm_bt_proxy_transport(fmd.proxy);
                break;
            }
            if (fm_read_rfkill() == 0)
                break;
            fmd_msleep(50);
        }
        if (!fmd.tp) {
            fmd.uart = fm_uart_open(TTY_PATH, RFKILL_PATH, NULL, FW_DIR);
            if (fmd.uart)
                fmd.tp = fm_uart_transport(fmd.uart);
        }
    } else if (fmd.uart) {
        fm_drop_transport(1);
        for (i = 0; i < 30; i++) {
            fmd.proxy = fm_bt_proxy_open();
            if (fmd.proxy) {
                fmd.tp = fm_bt_proxy_transport(fmd.proxy);
                break;
            }
            fmd_msleep(100);
        }
        if (!fmd.tp && fm_read_rfkill() == 0) {
            fmd.uart = fm_uart_open(TTY_PATH, RFKILL_PATH, NULL, FW_DIR);
            if (fmd.uart)
                fmd.tp = fm_uart_transport(fmd.uart);
        }
    } else {
        fmd.proxy = fm_bt_proxy_open();
        if (fmd.proxy) {
            fmd.tp = fm_bt_proxy_transport(fmd.proxy);
        } else if (fm_read_rfkill() == 0) {
            fmd.uart = fm_uart_open(TTY_PATH, RFKILL_PATH, NULL, FW_DIR);
            if (fmd.uart)
                fmd.tp = fm_uart_transport(fmd.uart);
        }
    }

    if (!fmd.tp)
        return -1;

    if (fm_apply_state(fmd.tp) < 0) {
        fm_drop_transport(fmd.proxy == NULL);
        return -1;
    }
    return 0;
}

static void fm_poll_uart_handover(void)
{
    struct fm_bt_proxy *p;

    if (!fmd.powered || !fmd.uart)
        return;

    p = fm_bt_proxy_open();
    if (!p)
        return;

    fm_drop_transport(1);
    fmd.proxy = p;
    fmd.tp = fm_bt_proxy_transport(p);
    if (fm_apply_state(fmd.tp) < 0)
        fm_recover_transport();
}

static int selftest(void)
{
    static const unsigned int freqs[] = { 87500, 88100, 95000, 100000, 105300, 108000 };
    struct fm_transport *t;
    char name[64] = "";
    unsigned int i, found = 0;
    int rssi = 0, snr = 0;

    if (fm_power_up() < 0) {
        fprintf(stderr, "selftest: power-up failed at %s\n",
                fmd.power_stage ? fmd.power_stage : "?");
        return 1;
    }

    t = fmd.tp;
    if (fmd.proxy)
        snprintf(name, sizeof(name), "BCM4343x (BT-HCI)");
    else
        fm_uart_chip_name(fmd.uart, name, sizeof(name));
    printf("chip=%s\n", name);

    for (i = 0; i < (unsigned int)ARRAY_SIZE(freqs); i++) {
        if (fm_tune(t, freqs[i]) < 0) {
            printf("tune=%u failed\n", freqs[i]);
            continue;
        }
        fm_get_rssi(t, &rssi);
        fm_get_snr(t, &snr);
        printf("tune=%u rssi=%d snr=%d\n", freqs[i], rssi, snr);
    }

    if (fm_seek(t, 87500, 1, &found) < 0)
        printf("seek=failed\n");
    else
        printf("seek=ok %u\n", found);

    fm_power_down();
    return 0;
}

static void handle_pincfg(int fd, int ntok, char **tok)
{
    uint8_t pins[FM_PIN_PAYLOAD_LEN];
    uint8_t raw[64];
    char hex[3 * sizeof(raw) + 1];
    int i, n;

    if (ntok == 1) {
        n = fmd.tp ? fm_read_pins(fmd.tp, raw, sizeof(raw)) : -1;
        if (n < 0 && fm_recover_transport() == 0)
            n = fm_read_pins(fmd.tp, raw, sizeof(raw));
        if (n < 0) {
            reply(fd, "err");
            return;
        }
        bytes_to_hex(raw, n, hex, sizeof(hex));
        reply(fd, "ok %s", hex);
        return;
    }
    if (ntok != 1 + FM_PIN_PAYLOAD_LEN) {
        reply(fd, "err usage: pincfg [b0 b1 b2 b3 b4]");
        return;
    }
    for (i = 0; i < FM_PIN_PAYLOAD_LEN; i++) {
        if (parse_u8(tok[i + 1], &pins[i]) < 0) {
            reply(fd, "err bad-byte");
            return;
        }
    }
    memcpy(fmd.pins, pins, sizeof(fmd.pins));
    if ((!fmd.tp || fm_set_pins(fmd.tp, pins) < 0) &&
        !(fm_recover_transport() == 0 && fm_set_pins(fmd.tp, pins) == 0)) {
        reply(fd, "err");
        return;
    }
    reply(fd, "ok");
}

static void handle_command(int fd, char *line)
{
    char *tok[8];
    char *p;
    int ntok = 0;
    const char *cmd;

    for (p = strtok(line, " \t"); p != NULL && ntok < (int)ARRAY_SIZE(tok);
         p = strtok(NULL, " \t"))
        tok[ntok++] = p;
    if (ntok == 0)
        return;
    cmd = tok[0];

    if (!strcmp(cmd, "open")) {
        int rc = fm_power_up();
        char name[64] = "";

        if (rc < 0) {
            if (rc == -EBUSY)
                reply(fd, "err bt-enabled");
            else
                reply(fd, "err power-up-failed %s", fmd.power_stage);
            return;
        }
        if (fmd.proxy)
            snprintf(name, sizeof(name), "BCM4343x (BT-HCI)");
        else
            fm_uart_chip_name(fmd.uart, name, sizeof(name));
        reply(fd, "ok %s", name[0] ? name : "bcm4343");
        return;
    }

    if (!strcmp(cmd, "close")) {
        fm_power_down();
        reply(fd, "ok");
        return;
    }

    if (!fmd.powered) {
        reply(fd, "err not-open");
        return;
    }

    if (!strcmp(cmd, "tune")) {
        unsigned int khz = ntok > 1 ? (unsigned int)strtoul(tok[1], NULL, 10)
                                    : DEFAULT_KHZ;
        if (!valid_freq(khz)) {
            reply(fd, "err bad-freq");
            return;
        }
        fmd.freq_khz = khz;
        fmd.tuned = 1;
        if ((!fmd.tp || fm_tune(fmd.tp, khz) < 0) &&
            fm_recover_transport() < 0) {
            reply(fd, "err tune-failed");
            return;
        }
        reply(fd, "ok %u", khz);
    } else if (!strcmp(cmd, "seek")) {
        unsigned int found = 0;
        unsigned int start = ntok > 2 ? (unsigned int)strtoul(tok[2], NULL, 10)
                                      : fmd.freq_khz;
        int up = ntok < 2 || !strcmp(tok[1], "up");
        int rc;
        if (!valid_freq(start))
            start = DEFAULT_KHZ;
        rc = fmd.tp ? fm_seek(fmd.tp, start, up, &found) : -1;
        if (rc < 0 && fm_recover_transport() == 0)
            rc = fm_seek(fmd.tp, start, up, &found);
        if (rc < 0) {
            reply(fd, "err seek-failed");
            return;
        }
        fmd.freq_khz = found;
        fmd.tuned = 1;
        reply(fd, "ok %u", found);
    } else if (!strcmp(cmd, "smtune")) {
        unsigned int khz = ntok > 1 ? (unsigned int)strtoul(tok[1], NULL, 10) : 0;
        int rssi = 0, snr = 0;
        int rc;

        if (!valid_freq(khz)) {
            reply(fd, "err bad-freq");
            return;
        }
        fmd.freq_khz = khz;
        fmd.tuned = 1;
        rc = fmd.tp ? fm_tune(fmd.tp, khz) : -1;
        if (rc < 0 && fm_recover_transport() == 0)
            rc = fm_tune(fmd.tp, khz);
        if (rc < 0) {
            reply(fd, "err tune-failed");
            return;
        }
        if (fm_get_rssi(fmd.tp, &rssi) < 0) {
            if (fm_recover_transport() < 0 || fm_get_rssi(fmd.tp, &rssi) < 0) {
                reply(fd, "err");
                return;
            }
        }
        fm_get_snr(fmd.tp, &snr);
        reply(fd, "ok %u %d %d", khz, rssi, snr);
    } else if (!strcmp(cmd, "freq")) {
        unsigned int khz = 0;
        int rc = fmd.tp ? fm_get_frequency(fmd.tp, &khz) : -1;
        if (rc < 0 && fm_recover_transport() == 0)
            rc = fm_get_frequency(fmd.tp, &khz);
        if (rc < 0)
            reply(fd, "err");
        else
            reply(fd, "ok %u", khz);
    } else if (!strcmp(cmd, "rssi")) {
        int rssi = 0;
        int rc = fmd.tp ? fm_get_rssi(fmd.tp, &rssi) : -1;
        if (rc < 0 && fm_recover_transport() == 0)
            rc = fm_get_rssi(fmd.tp, &rssi);
        if (rc < 0)
            reply(fd, "err");
        else
            reply(fd, "ok %d", rssi);
    } else if (!strcmp(cmd, "snr")) {
        int snr = 0;
        int rc = fmd.tp ? fm_get_snr(fmd.tp, &snr) : -1;
        if (rc < 0 && fm_recover_transport() == 0)
            rc = fm_get_snr(fmd.tp, &snr);
        if (rc < 0)
            reply(fd, "err");
        else
            reply(fd, "ok %d", snr);
    } else if (!strcmp(cmd, "mute")) {
        int on = ntok > 1 ? atoi(tok[1]) : 1;
        fmd.muted = on ? 1 : 0;
        if ((!fmd.tp || fm_set_mute(fmd.tp, fmd.muted) < 0) &&
            fm_recover_transport() < 0) {
            reply(fd, "err");
            return;
        }
        reply(fd, "ok");
    } else if (!strcmp(cmd, "volume")) {
        int vol = ntok > 1 ? atoi(tok[1]) : 255;
        if (vol < 0)
            vol = 0;
        if (vol > 255)
            vol = 255;
        fmd.volume = (uint8_t)vol;
        if ((!fmd.tp || fm_set_volume(fmd.tp, fmd.volume) < 0) &&
            fm_recover_transport() < 0) {
            reply(fd, "err");
            return;
        }
        reply(fd, "ok");
    } else if (!strcmp(cmd, "rds")) {
        int on = ntok > 1 ? atoi(tok[1]) : 1;
        fmd.rds_on = on ? 1 : 0;
        if ((!fmd.tp || fm_enable_rds(fmd.tp, fmd.rds_on) < 0) &&
            fm_recover_transport() < 0) {
            reply(fd, "err");
            return;
        }
        reply(fd, "ok");
    } else if (!strcmp(cmd, "audio")) {
        int i2s = ntok < 2 || !strcmp(tok[1], "i2s") || !strcmp(tok[1], "both");
        int dac = ntok > 1 && (!strcmp(tok[1], "dac") || !strcmp(tok[1], "both"));
        fmd.audio_i2s = i2s;
        fmd.audio_dac = dac;
        if ((!fmd.tp || fm_set_audio(fmd.tp, i2s, dac, fmd.muted) < 0) &&
            fm_recover_transport() < 0) {
            reply(fd, "err");
            return;
        }
        reply(fd, "ok");
    } else if (!strcmp(cmd, "flags")) {
        uint16_t flags = 0;
        int rc = fmd.tp ? fm_read_flags(fmd.tp, &flags) : -1;
        if (rc < 0 && fm_recover_transport() == 0)
            rc = fm_read_flags(fmd.tp, &flags);
        if (rc < 0)
            reply(fd, "err");
        else
            reply(fd, "ok 0x%04x", flags);
    } else if (!strcmp(cmd, "pincfg")) {
        handle_pincfg(fd, ntok, tok);
    } else if (!strcmp(cmd, "status")) {
        const char *tp_name = fmd.proxy ? "bt-hci" : (fmd.uart ? "uart" : "none");
        reply(fd, "ok on %u rds %d transport %s", fmd.freq_khz, fmd.rds_on, tp_name);
    } else {
        reply(fd, "err unknown-command");
    }
}

static void serve_client(int fd)
{
    char buf[512];
    int used = 0;

    for (;;) {
        struct pollfd fds[2];
        nfds_t nfds = 1;
        int timeout_ms = -1;
        int r;

        fds[0].fd = fd;
        fds[0].events = POLLIN;
        fds[0].revents = 0;

        if (fmd.powered && fmd.proxy) {
            fds[1].fd = fm_bt_proxy_fd(fmd.proxy);
            fds[1].events = 0;
            fds[1].revents = 0;
            nfds = 2;
        } else if (fmd.powered && fmd.uart) {
            timeout_ms = 250;
        }

        do {
            r = poll(fds, nfds, timeout_ms);
        } while (r < 0 && errno == EINTR);

        if (r < 0)
            return;

        if (r == 0) {
            fm_poll_uart_handover();
            continue;
        }

        if (nfds == 2 && (fds[1].revents & (POLLHUP | POLLERR))) {
            fm_recover_transport();
            continue;
        }

        if (fds[0].revents & (POLLIN | POLLHUP | POLLERR)) {
            int n = read(fd, buf + used, (int)sizeof(buf) - used - 1);
            char *nl;
            if (n <= 0)
                return;
            used += n;
            buf[used] = 0;
            while ((nl = strchr(buf, '\n')) != NULL) {
                int consumed;
                *nl = 0;
                if (nl > buf && nl[-1] == '\r')
                    nl[-1] = 0;
                if (!strcmp(buf, "quit"))
                    return;
                handle_command(fd, buf);
                consumed = (int)(nl - buf) + 1;
                memmove(buf, buf + consumed, used - consumed + 1);
                used -= consumed;
            }
            if (used >= (int)sizeof(buf) - 1)
                used = 0;
        }
    }
}

static int listen_socket(const char *path)
{
    struct sockaddr_un addr;
    const char *env = getenv(SOCKET_ENV);
    int fd;

    if (env) {
        fd = atoi(env);
        if (fd > 2 && listen(fd, 4) == 0)
            return fd;
    }
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    unlink(path);
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, path, sizeof(addr.sun_path) - 1);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(fd);
        return -1;
    }
    chmod(path, 0660);
    if (listen(fd, 4) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : SOCKET_PATH;
    int lfd;

    signal(SIGPIPE, SIG_IGN);

    memcpy(fmd.pins, default_pins, sizeof(fmd.pins));
    fmd.freq_khz = DEFAULT_KHZ;

    if (argc > 1 && !strcmp(argv[1], "--selftest"))
        return selftest();

    lfd = listen_socket(path);
    if (lfd < 0) {
        fprintf(stderr, "fmd: cannot listen on %s: %s\n", path, strerror(errno));
        return 1;
    }

    for (;;) {
        int cfd = accept(lfd, NULL, NULL);
        if (cfd < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        serve_client(cfd);
        close(cfd);
        fm_power_down();
    }
    close(lfd);
    return 0;
}
