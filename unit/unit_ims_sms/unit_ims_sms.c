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
#include "mtk_ims_sms.h"

#include <binder_ext_sms_impl.h>

static int completed;
static int destroyed;
static guint last_ref;
static BINDER_EXT_SMS_SEND_RESULT last_result;
static RadioClient* const client = (RadioClient*)&completed;
static const guint8 pdu[] = { 1, 2, 3, 4 };

static
void
on_complete(
    BinderExtSms* ext,
    BINDER_EXT_SMS_SEND_RESULT result,
    guint msg_ref,
    void* user_data)
{
    completed++;
    last_result = result;
    last_ref = msg_ref;
}

static
void
on_destroy(
    void* user_data)
{
    destroyed++;
}

static
BinderExtSms*
setup(void)
{
    completed = destroyed = 0;
    return mtk_ims_sms_new(test_radio_new(), client);
}

static
guint
send_sms(
    BinderExtSms* ext)
{
    return binder_ext_sms_send(ext, "+31600", pdu, sizeof(pdu), 0,
        BINDER_EXT_SMS_SEND_NO_FLAGS, on_complete, on_destroy, NULL);
}

static
void
test_send(void)
{
    BinderExtSms* ext = setup();

    g_assert(send_sms(ext));
    g_assert_cmpuint(test_radio.last_pdu_len, == ,sizeof(pdu));
    test_radio_complete(RADIO_ERROR_NONE, 42);
    g_assert_cmpint(completed, == ,1);
    g_assert_cmpint(last_result, == ,BINDER_EXT_SMS_SEND_RESULT_OK);
    g_assert_cmpuint(last_ref, == ,42);
    g_assert_cmpint(destroyed, == ,1);

    g_assert(send_sms(ext));
    test_radio_complete(RADIO_ERROR_GENERIC_FAILURE, 0);
    g_assert_cmpint(last_result, == ,BINDER_EXT_SMS_SEND_RESULT_ERROR);

    /* Unanswered, it may have gone out: failed, but not to be resent */
    g_assert(send_sms(ext));
    test_radio_complete(MTK_RADIO_EXT_RESULT_NO_ANSWER, 0);
#if defined(BINDER_EXT_SMS_INTERFACE_VERSION) && BINDER_EXT_SMS_INTERFACE_VERSION >= 2
    g_assert_cmpint(last_result, == ,BINDER_EXT_SMS_SEND_RESULT_ERROR_NO_RETRY);
#else
    g_assert_cmpint(last_result, == ,BINDER_EXT_SMS_SEND_RESULT_ERROR);
#endif
    g_assert_cmpuint(last_ref, == ,0);
    g_assert_cmpint(completed, == ,3);
    binder_ext_sms_unref(ext);
    g_assert_cmpint(test_radio.refs, == ,1);
}

static
void
test_submit_failure(void)
{
    BinderExtSms* ext = setup();

    test_radio.fail_submit = TRUE;
    g_assert_cmpuint(send_sms(ext), == ,0);

    /* It's up to the caller to clean up */
    g_assert_cmpint(completed, == ,0);
    g_assert_cmpint(destroyed, == ,0);
    binder_ext_sms_unref(ext);
    g_assert_cmpint(test_radio.refs, == ,1);
}

static
void
test_cancel(void)
{
    BinderExtSms* ext = setup();
    const guint id = send_sms(ext);

    binder_ext_sms_cancel(ext, id);
    g_assert_cmpint(test_radio.cancelled, == ,1);
    g_assert(!test_radio_pending());
    g_assert_cmpint(completed, == ,0);
    g_assert_cmpint(destroyed, == ,1);
    binder_ext_sms_unref(ext);
}

static
void
test_outlives_owner(void)
{
    BinderExtSms* ext = setup();

    /* The pending request keeps the object alive until it completes */
    g_assert(send_sms(ext));
    binder_ext_sms_unref(ext);
    g_assert_cmpint(test_radio.refs, == ,2);
    test_radio_complete(RADIO_ERROR_NONE, 1);
    g_assert_cmpint(completed, == ,1);
    g_assert_cmpint(test_radio.refs, == ,1);
}

static guint report_len;
static guint report_ref;
static int reports;

static
void
on_report(
    BinderExtSms* ext,
    const void* data,
    guint len,
    guint msg_ref,
    void* user_data)
{
    reports++;
    report_len = len;
    report_ref = msg_ref;
    g_assert(user_data == &reports);
}

/* SMSC of 2 octets, SMS-STATUS-REPORT, TP-MR 0x2a */
static const guint8 status_report[] = { 2, 0x91, 0x13, 0x06, 0x2a, 0, 0 };

static
void
test_status_report(void)
{
    BinderExtSms* ext = setup();
    const gulong id = binder_ext_sms_add_report_handler(ext, on_report,
        &reports);

    reports = 0;
    g_assert_cmpuint(id, != ,0);
    test_radio_sms_status_report(status_report, sizeof(status_report));
    g_assert_cmpint(reports, == ,1);
    g_assert_cmpuint(report_len, == ,sizeof(status_report));
    g_assert_cmpuint(report_ref, == ,0x2a);

    /* It's the handler's to acknowledge */
    g_assert_cmpint(test_radio.report_acks, == ,0);
    binder_ext_sms_ack_report(ext, report_ref, TRUE);
    g_assert_cmpint(test_radio.report_acks, == ,1);
    g_assert(test_radio.report_ack_ok);
    binder_ext_sms_ack_report(ext, report_ref, FALSE);
    g_assert_cmpint(test_radio.report_acks, == ,2);
    g_assert(!test_radio.report_ack_ok);

    binder_ext_sms_remove_handler(ext, id);
    test_radio_sms_status_report(status_report, sizeof(status_report));
    g_assert_cmpint(reports, == ,1);
    binder_ext_sms_unref(ext);

    /* Nothing is left listening to the radio */
    g_assert_cmpint(test_radio.handlers, == ,0);
    g_assert_cmpint(test_radio.refs, == ,1);
}

static
void
test_bad_status_report(void)
{
    static const guint8 not_a_report[] = { 0, 0x04, 0x2a };
    BinderExtSms* ext = setup();

    binder_ext_sms_add_report_handler(ext, on_report, &reports);
    reports = 0;
    test_radio_sms_status_report(not_a_report, sizeof(not_a_report));
    g_assert_cmpint(reports, == ,0);
    g_assert_cmpint(test_radio.report_acks, == ,1);
    g_assert(!test_radio.report_ack_ok);
    binder_ext_sms_unref(ext);
}

static int incoming;
static guint incoming_len;

static
void
on_incoming(
    BinderExtSms* ext,
    const void* data,
    guint len,
    void* user_data)
{
    incoming++;
    incoming_len = len;
}

static
void
test_incoming(void)
{
    static const guint8 deliver[] = { 0, 0x04, 0x02, 0x81, 0x21 };
    BinderExtSms* ext = setup();
    const gulong id = binder_ext_sms_add_incoming_handler(ext, on_incoming,
        NULL);

    incoming = 0;
    test_radio_new_sms(deliver, sizeof(deliver));
    g_assert_cmpint(incoming, == ,1);
    g_assert_cmpuint(incoming_len, == ,sizeof(deliver));

    /* It's the handler's to acknowledge, either way */
    g_assert_cmpint(test_radio.incoming_acks, == ,0);
    binder_ext_sms_ack_incoming(ext, TRUE);
    g_assert_cmpint(test_radio.incoming_acks, == ,1);
    g_assert(test_radio.incoming_ack_ok);
    binder_ext_sms_ack_incoming(ext, FALSE);
    g_assert(!test_radio.incoming_ack_ok);

    binder_ext_sms_remove_handler(ext, id);
    test_radio_new_sms(deliver, sizeof(deliver));
    g_assert_cmpint(incoming, == ,1);
    binder_ext_sms_unref(ext);
    g_assert_cmpint(test_radio.handlers, == ,0);
}

int
main(
    int argc,
    char* argv[])
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/ims_sms/send", test_send);
    g_test_add_func("/ims_sms/incoming", test_incoming);
    g_test_add_func("/ims_sms/status_report", test_status_report);
    g_test_add_func("/ims_sms/bad_status_report", test_bad_status_report);
    g_test_add_func("/ims_sms/submit_failure", test_submit_failure);
    g_test_add_func("/ims_sms/cancel", test_cancel);
    g_test_add_func("/ims_sms/outlives_owner", test_outlives_owner);
    return g_test_run();
}
