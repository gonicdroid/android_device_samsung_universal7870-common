/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef FM_BT_PROXY_H
#define FM_BT_PROXY_H

#include "fm_proto.h"

struct fm_bt_proxy;

struct fm_bt_proxy *fm_bt_proxy_open(void);
void fm_bt_proxy_close(struct fm_bt_proxy *p);
struct fm_transport *fm_bt_proxy_transport(struct fm_bt_proxy *p);
int fm_bt_proxy_fd(struct fm_bt_proxy *p);

#endif
