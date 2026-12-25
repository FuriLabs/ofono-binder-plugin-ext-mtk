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

#include "test_radio_ext.h"

#define MAX_HANDLERS (8)

TestRadioState test_radio;

static struct test_radio_pending {
    guint id;
    MtkRadioExtResultFunc complete;
    MtkRadioExtSmsResultFunc sms_complete;
    GDestroyNotify destroy;
    void* user_data;
} pending;

static struct test_radio_handler {
    gulong id;
    MtkRadioExtCallInfoFunc call_info;
    MtkRadioExtImsRegStatusFunc reg_status;
    MtkRadioExtImsRegistrationInfoFunc reg_info;
    MtkRadioExtSmsReportFunc sms_report;
    MtkRadioExtSmsIncomingFunc new_sms;
    void* user_data;
} handlers[MAX_HANDLERS];

static gulong last_handler;

/* The object is never looked into, any unique pointer will do */
#define RADIO ((MtkRadioExt*)&test_radio)

MtkRadioExt*
test_radio_new(void)
{
    memset(&test_radio, 0, sizeof(test_radio));
    memset(&pending, 0, sizeof(pending));
    memset(handlers, 0, sizeof(handlers));
    test_radio.refs = 1;
    return RADIO;
}

gboolean
test_radio_pending(void)
{
    return pending.id != 0;
}

static
void
test_radio_release(void)
{
    struct test_radio_pending p = pending;

    memset(&pending, 0, sizeof(pending));
    if (p.destroy) {
        p.destroy(p.user_data);
    }
}

void
test_radio_complete(
    int error,
    guint msg_ref)
{
    g_assert_cmpuint(pending.id, != ,0);
    if (pending.complete) {
        pending.complete(RADIO, error, pending.user_data);
    } else if (pending.sms_complete) {
        pending.sms_complete(RADIO, error, msg_ref, pending.user_data);
    }
    test_radio_release();
}

void
test_radio_call_info(
    guint id,
    CallInfoMsgType type,
    const char* number)
{
    guint i;

    for (i = 0; i < MAX_HANDLERS; i++) {
        if (handlers[i].call_info) {
            handlers[i].call_info(RADIO, id, type, 0, number,
                handlers[i].user_data);
        }
    }
}

void
test_radio_ims_reg_status(
    ImsRegStatusReportType status)
{
    guint i;

    for (i = 0; i < MAX_HANDLERS; i++) {
        if (handlers[i].reg_status) {
            handlers[i].reg_status(RADIO, status, handlers[i].user_data);
        }
    }
}

void
test_radio_sms_status_report(
    const void* pdu,
    guint len)
{
    guint i;

    for (i = 0; i < MAX_HANDLERS; i++) {
        if (handlers[i].sms_report) {
            handlers[i].sms_report(RADIO, pdu, len, handlers[i].user_data);
        }
    }
}

void
test_radio_new_sms(
    const void* pdu,
    guint len)
{
    guint i;

    for (i = 0; i < MAX_HANDLERS; i++) {
        if (handlers[i].new_sms) {
            handlers[i].new_sms(RADIO, pdu, len, handlers[i].user_data);
        }
    }
}

static
struct test_radio_handler*
test_radio_new_handler(
    void* user_data)
{
    guint i;

    for (i = 0; i < MAX_HANDLERS; i++) {
        if (!handlers[i].id) {
            handlers[i].id = ++last_handler;
            handlers[i].user_data = user_data;
            test_radio.handlers++;
            return handlers + i;
        }
    }
    g_assert_not_reached();
    return NULL;
}

MtkRadioExt*
mtk_radio_ext_ref(
    MtkRadioExt* self)
{
    test_radio.refs++;
    return self;
}

void
mtk_radio_ext_unref(
    MtkRadioExt* self)
{
    g_assert_cmpint(test_radio.refs, > ,0);
    test_radio.refs--;
}

void
mtk_radio_ext_remove_handler(
    MtkRadioExt* self,
    gulong id)
{
    guint i;

    for (i = 0; i < MAX_HANDLERS; i++) {
        if (id && handlers[i].id == id) {
            memset(handlers + i, 0, sizeof(handlers[i]));
            test_radio.handlers--;
        }
    }
}

void
mtk_radio_ext_ack_sms_status_report(
    MtkRadioExt* self,
    gboolean ok)
{
    test_radio.report_acks++;
    test_radio.report_ack_ok = ok;
}

gulong
mtk_radio_ext_add_sms_status_report_handler(
    MtkRadioExt* self,
    MtkRadioExtSmsReportFunc handler,
    void* user_data)
{
    struct test_radio_handler* h = test_radio_new_handler(user_data);

    h->sms_report = handler;
    return h->id;
}

void
mtk_radio_ext_ack_incoming_sms(
    MtkRadioExt* self,
    gboolean ok)
{
    test_radio.incoming_acks++;
    test_radio.incoming_ack_ok = ok;
}

gulong
mtk_radio_ext_add_new_sms_handler(
    MtkRadioExt* self,
    MtkRadioExtSmsIncomingFunc handler,
    void* user_data)
{
    struct test_radio_handler* h = test_radio_new_handler(user_data);

    h->new_sms = handler;
    return h->id;
}

gulong
mtk_radio_ext_add_call_info_handler(
    MtkRadioExt* self,
    MtkRadioExtCallInfoFunc handler,
    void* user_data)
{
    struct test_radio_handler* h = test_radio_new_handler(user_data);

    h->call_info = handler;
    return h->id;
}

gulong
mtk_radio_ext_add_ims_reg_status_handler(
    MtkRadioExt* self,
    MtkRadioExtImsRegStatusFunc handler,
    void* user_data)
{
    struct test_radio_handler* h = test_radio_new_handler(user_data);

    h->reg_status = handler;
    return h->id;
}

gulong
mtk_radio_ext_add_ims_registration_info_handler(
    MtkRadioExt* self,
    MtkRadioExtImsRegistrationInfoFunc handler,
    void* user_data)
{
    struct test_radio_handler* h = test_radio_new_handler(user_data);

    h->reg_info = handler;
    return h->id;
}

void
mtk_radio_ext_cancel(
    MtkRadioExt* self,
    guint id)
{
    if (id && pending.id == id) {
        test_radio.cancelled++;
        test_radio_release();
    }
}

static
guint
test_radio_submit(
    MtkRadioExtResultFunc complete,
    MtkRadioExtSmsResultFunc sms_complete,
    GDestroyNotify destroy,
    void* user_data)
{
    if (test_radio.fail_submit) {
        /* The real thing doesn't call destroy in this case */
        return 0;
    }
    g_assert_cmpuint(pending.id, == ,0);
    pending.id = ++test_radio.last_id;
    pending.complete = complete;
    pending.sms_complete = sms_complete;
    pending.destroy = destroy;
    pending.user_data = user_data;
    return pending.id;
}

guint
mtk_radio_ext_set_enabled(
    MtkRadioExt* self,
    gboolean enabled,
    MtkRadioExtResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    test_radio.set_enabled++;
    return test_radio_submit(complete, NULL, destroy, user_data);
}

guint
mtk_radio_ext_set_ims_cfg_feature_value(
    MtkRadioExt* self,
    guint32 feature_id,
    guint32 network,
    guint32 value,
    guint32 is_last,
    MtkRadioExtResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    test_radio.cfg_feature++;
    return 1;
}

void
mtk_radio_ext_set_wifi_enabled(
    MtkRadioExt* self,
    char* ifname,
    guint32 is_wifi_enabled,
    guint32 is_flight_mode_on)
{
    test_radio.wifi_enabled++;
}

void
mtk_radio_ext_set_wifi_ip_address(
    MtkRadioExt* self,
    const char* iface,
    const char* ipv4_addr,
    guint32 ipv4_prefix_len,
    const char* ipv4_gateway,
    guint32 dns_count,
    const char* dns_servers)
{
    test_radio.wifi_ip++;
}

guint
mtk_radio_ext_hangup_all(
    MtkRadioExt* self,
    MtkRadioExtResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    test_radio.hangup_all++;
    return 1;
}

guint
mtk_radio_ext_send_ims_sms_ex(
    MtkRadioExt* self,
    const char* smsc,
    const void* pdu,
    gsize pdu_len,
    MtkRadioExtSmsResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    test_radio.last_smsc = smsc;
    test_radio.last_pdu_len = pdu_len;
    return test_radio_submit(NULL, complete, destroy, user_data);
}
