/*
 *  Copyright (C) 2026 Herman van Hazendonk <github.com@herrie.org>
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License version 2 as
 *  published by the Free Software Foundation.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 */

#ifndef TEST_RADIO_EXT_H
#define TEST_RADIO_EXT_H

#include <gbinder.h>
#include <radio_types.h>

#include <string.h>

#include "mtk_radio_ext_types.h"
#include "mtk_radio_ext.h"

/* What the fake MtkRadioExt has seen, reset by test_radio_new() */
typedef struct test_radio_state {
    int refs;
    int handlers;
    int hangup_all;
    int wifi_enabled;
    int wifi_ip;
    int cfg_feature;
    int set_enabled;
    int cancelled;
    int report_acks;
    gboolean report_ack_ok;
    int incoming_acks;
    gboolean incoming_ack_ok;
    gboolean fail_submit;
    guint last_id;
    const char* last_smsc;
    gsize last_pdu_len;
} TestRadioState;

extern TestRadioState test_radio;

MtkRadioExt* test_radio_new(void);
gboolean test_radio_pending(void);

/* Completes the pending request, as a response from the modem would */
void test_radio_complete(int error, guint msg_ref);

void test_radio_call_info(guint id, CallInfoMsgType type, const char* number);
void test_radio_ims_reg_status(ImsRegStatusReportType status);
void test_radio_sms_status_report(const void* pdu, guint len);
void test_radio_new_sms(const void* pdu, guint len);

/* Fake RadioRequest */
typedef struct test_request_state {
    gboolean fail_submit;
    gboolean submitted;
    guint code;
    int live;
    int cancelled;
    gboolean aidl;      /* the client is an AIDL IRadioVoice */
    int ints;           /* what the request wrote after its serial */
    gint32 last_int;
    char last_string[32];
} TestRequestState;

extern TestRequestState test_request;

void test_request_complete(int tx_status, int error);

/* Fake properties and NetworkManager */
extern const char* test_wifi_interface;
extern int test_nm_initialized;
extern int test_nm_freed;

#endif /* TEST_RADIO_EXT_H */
