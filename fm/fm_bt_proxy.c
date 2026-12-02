/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "fm_bt_proxy.h"

#include <errno.h>
#include <poll.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define EVT_CMD_COMPLETE 0x0e
#define EVT_VENDOR       0xff
#define EVENT_QUEUE_MAX  8
#define BT_FM_SOCK_NAME  "bt_fm_hci"

struct pending_event {
    uint8_t data[300];
    int len;
};

struct fm_bt_proxy {
    int fd;
    struct fm_transport transport;
    struct pending_event queue[EVENT_QUEUE_MAX];
    int queue_head;
    int queue_count;
};

static int proxy_send(struct fm_bt_proxy *p, uint16_t opcode,
                      const uint8_t *param, uint8_t plen)
{
    uint8_t buf[260];
    int len = 3 + plen;
    ssize_t n;

    buf[0] = (uint8_t)(opcode & 0xff);
    buf[1] = (uint8_t)(opcode >> 8);
    buf[2] = plen;
    if (plen)
        memcpy(buf + 3, param, plen);

    do {
        n = send(p->fd, buf, (size_t)len, MSG_NOSIGNAL);
    } while (n < 0 && errno == EINTR);

    return n == len ? 0 : -1;
}

static int proxy_recv(struct fm_bt_proxy *p, uint8_t *evt, int evtsz, int timeout_ms)
{
    struct pollfd pfd;
    ssize_t n;
    int r;

    pfd.fd = p->fd;
    pfd.events = POLLIN;
    pfd.revents = 0;

    do {
        r = poll(&pfd, 1, timeout_ms);
    } while (r < 0 && errno == EINTR);

    if (r <= 0 || !(pfd.revents & POLLIN))
        return -1;

    do {
        n = recv(p->fd, evt, (size_t)evtsz, 0);
    } while (n < 0 && errno == EINTR);

    if (n <= 0)
        return -1;

    return (int)n;
}

static void queue_push(struct fm_bt_proxy *p, const uint8_t *evt, int len)
{
    int idx;

    if (p->queue_count == EVENT_QUEUE_MAX) {
        p->queue_head = (p->queue_head + 1) % EVENT_QUEUE_MAX;
        p->queue_count--;
    }
    idx = (p->queue_head + p->queue_count) % EVENT_QUEUE_MAX;
    if (len > (int)sizeof(p->queue[idx].data))
        len = (int)sizeof(p->queue[idx].data);
    memcpy(p->queue[idx].data, evt, (size_t)len);
    p->queue[idx].len = len;
    p->queue_count++;
}

static int queue_pop(struct fm_bt_proxy *p, uint8_t *out, int outsz)
{
    struct pending_event *e;
    int len;

    if (p->queue_count == 0)
        return -1;
    e = &p->queue[p->queue_head];
    len = e->len > outsz ? outsz : e->len;
    memcpy(out, e->data, (size_t)len);
    p->queue_head = (p->queue_head + 1) % EVENT_QUEUE_MAX;
    p->queue_count--;
    return len;
}

static int proxy_cmd(void *priv, uint16_t opcode, const uint8_t *param,
                     uint8_t plen, uint8_t *resp, int respsz, int timeout_ms)
{
    struct fm_bt_proxy *p = (struct fm_bt_proxy *)priv;
    uint8_t evt[300];
    int n, tries;

    if (proxy_send(p, opcode, param, plen) < 0)
        return -1;

    for (tries = 0; tries < 16; tries++) {
        n = proxy_recv(p, evt, sizeof(evt), timeout_ms);
        if (n < 0)
            return -1;
        if (evt[0] == EVT_CMD_COMPLETE && n >= 5) {
            uint16_t op = (uint16_t)evt[3] | ((uint16_t)evt[4] << 8);
            if (op != opcode)
                continue;
            if (resp) {
                int cp = n - 5 > respsz ? respsz : n - 5;
                memcpy(resp, evt + 5, (size_t)cp);
                return cp;
            }
            return n - 5;
        }
        if (evt[0] == EVT_VENDOR)
            queue_push(p, evt, n);
    }
    return -1;
}

static int proxy_wait_event(void *priv, uint8_t *evt, int evtsz, int timeout_ms)
{
    struct fm_bt_proxy *p = (struct fm_bt_proxy *)priv;
    int n;

    n = queue_pop(p, evt, evtsz);
    if (n > 0)
        return n;
    return proxy_recv(p, evt, evtsz, timeout_ms);
}

struct fm_bt_proxy *fm_bt_proxy_open(void)
{
    struct fm_bt_proxy *p;
    struct sockaddr_un addr;
    socklen_t addrlen;
    int fd;

    fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return NULL;

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    addr.sun_path[0] = '\0';
    memcpy(addr.sun_path + 1, BT_FM_SOCK_NAME, sizeof(BT_FM_SOCK_NAME) - 1);
    addrlen = (socklen_t)(offsetof(struct sockaddr_un, sun_path) +
                          1 + sizeof(BT_FM_SOCK_NAME) - 1);

    if (connect(fd, (struct sockaddr *)&addr, addrlen) < 0) {
        close(fd);
        return NULL;
    }

    p = calloc(1, sizeof(*p));
    if (!p) {
        close(fd);
        return NULL;
    }

    p->fd = fd;
    p->transport.priv = p;
    p->transport.cmd = proxy_cmd;
    p->transport.wait_event = proxy_wait_event;
    return p;
}

void fm_bt_proxy_close(struct fm_bt_proxy *p)
{
    if (!p)
        return;
    if (p->fd >= 0)
        close(p->fd);
    free(p);
}

struct fm_transport *fm_bt_proxy_transport(struct fm_bt_proxy *p)
{
    return p ? &p->transport : NULL;
}

int fm_bt_proxy_fd(struct fm_bt_proxy *p)
{
    return p ? p->fd : -1;
}
