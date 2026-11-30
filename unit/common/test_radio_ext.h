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
    int reg_queries;
    int handlers_at_query; /* how many were there to hear the answer */
    int hangup_all;
    int conf_removes;
    gboolean no_conf_remove; /* the interface hasn't got it */
    guint last_conf_id;
    guint last_conf_call_id;
    char last_conf_address[32];
    int wifi_enabled;
    gboolean last_wifi_on;
    gboolean last_wfc_in_apm;
    char last_wifi_ifname[16];
    int wifi_ip;
    int wifi_associated;
    gboolean last_associated;
    char last_ssid[32];
    char last_bssid[32];
    guint last_mtu;
    char last_mac[32];
    int signal_levels;
    gint32 last_rssi;
    int wfc_profiles;
    guint last_wfc;
    int locations;
    char last_account[8];
    char last_flag[8];
    char last_country[8];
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
    MTK_IMS_BEARER bearer;
} TestRadioState;

extern TestRadioState test_radio;

MtkRadioExt* test_radio_new(void);
gboolean test_radio_pending(void);

/* Completes the pending request, as a response from the modem would */
void test_radio_complete(int error, guint msg_ref);

void test_radio_call_info(guint id, CallInfoMsgType type, const char* number);
void test_radio_call_info_mode(guint id, CallInfoMsgType type, guint mode,
    const char* number);
void test_radio_econf(guint conf_id, guint call_id, gboolean added);
/* The parties still in the conference, NULL terminated */
void test_radio_conf_info(const char* const* parties);
void test_radio_conf_info_gone(const char* const* parties,
    const char* const* gone);
void test_radio_ims_reg_status(ImsRegStatusReportType status);
void test_radio_ims_registration_info(int register_state, int capability);
/* Sets the bearer and tells the bearer handlers */
void test_radio_ims_bearer(MTK_IMS_BEARER bearer);
void test_radio_sms_status_report(const void* pdu, guint len);
void test_radio_new_sms(const void* pdu, guint len);
void test_radio_location_request(const char* account, const char* flag);
void test_radio_rssi_thresholds(gboolean enabled, const gint32* thresholds,
    guint count);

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

/* Fake properties, NetworkManager and ConnMan */
extern const char* test_wifi_interface;
extern const char* test_wfc_enable; /* persist.vendor.mtk.wfc.enable */
extern int test_nm_initialized;
extern int test_nm_freed;
extern gboolean test_nm_found;
extern int test_cm_created;
extern int test_cm_live;

/* Calls the live ConnMan watch's or NetworkManager backend's function */
void test_cm_address(const char* addr);
/* NULL ssid: connected to no access point */
void test_cm_wifi(const char* ssid, const char* bssid, guint strength);

#endif /* TEST_RADIO_EXT_H */
