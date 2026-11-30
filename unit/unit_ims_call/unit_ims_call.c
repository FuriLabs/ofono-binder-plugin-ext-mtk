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
#include "mtk_ims_call.h"

#include <binder_ext_call.h>

#include <radio_request.h>
#include <radio_voice_types.h>

static int completed;
static int destroyed;
static int changes;
static int disconnects;
static BINDER_EXT_CALL_RESULT last_result;
static BINDER_EXT_CALL_DISCONNECT_REASON last_reason;

static RadioClient* const client = (RadioClient*)&completed;

static
void
on_complete(
    BinderExtCall* ext,
    BINDER_EXT_CALL_RESULT result,
    void* user_data)
{
    completed++;
    last_result = result;
}

static
void
on_destroy(
    void* user_data)
{
    destroyed++;
}

static
void
on_changed(
    BinderExtCall* ext,
    void* user_data)
{
    changes++;
}

static
void
on_disconnect(
    BinderExtCall* ext,
    guint call_id,
    BINDER_EXT_CALL_DISCONNECT_REASON reason,
    void* user_data)
{
    disconnects++;
    last_reason = reason;
}

static
BinderExtCall*
setup_with(
    gboolean aidl)
{
    MtkRadioExt* radio = test_radio_new();
    BinderExtCall* ext;

    memset(&test_request, 0, sizeof(test_request));
    test_request.aidl = aidl;
    ext = mtk_ims_call_new(radio, client);
    completed = destroyed = changes = disconnects = 0;
    last_reason = BINDER_EXT_CALL_DISCONNECT_ERROR;
    binder_ext_call_add_calls_changed_handler(ext, on_changed, NULL);
    binder_ext_call_add_disconnect_handler(ext, on_disconnect, NULL);
    return ext;
}

static
BinderExtCall*
setup(void)
{
    return setup_with(FALSE);
}

static
void
teardown(
    BinderExtCall* ext)
{
    binder_ext_call_unref(ext);
    g_assert_cmpint(test_radio.handlers, == ,0);
    g_assert_cmpint(test_radio.refs, == ,1);
    g_assert_cmpint(test_request.live, == ,0);
}

static
guint
count_calls(
    BinderExtCall* ext)
{
    const BinderExtCallInfo* const* calls = binder_ext_call_get_calls(ext);
    guint n = 0;

    g_assert(calls);
    while (calls[n]) {
        g_assert_cmpuint(calls[n]->call_id, > ,0);
        n++;
    }
    return n;
}

static
guint
dial(
    BinderExtCall* ext)
{
    return binder_ext_call_dial(ext, "+31612", BINDER_EXT_TOA_INTERNATIONAL,
        BINDER_EXT_CALL_CLIR_DEFAULT, BINDER_EXT_CALL_DIAL_FLAGS_NONE,
        on_complete, on_destroy, NULL);
}

static
void
test_list_terminated(void)
{
    BinderExtCall* ext = setup();
    const BinderExtCallInfo* const* calls;

    g_assert_cmpuint(count_calls(ext), == ,0);

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_SETUP, "111");
    g_assert_cmpuint(count_calls(ext), == ,1);

    test_radio_call_info(2, CALL_INFO_MSG_TYPE_SETUP, "222");
    g_assert_cmpuint(count_calls(ext), == ,2);

    /* The entry behind the removed one must not stay visible */
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_DISCONNECTED, "222");
    g_assert_cmpuint(count_calls(ext), == ,1);
    calls = binder_ext_call_get_calls(ext);
    g_assert_cmpuint(calls[0]->call_id, == ,1);
    g_assert_cmpstr(calls[0]->number, == ,"111");

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_DISCONNECTED, "111");
    g_assert_cmpuint(count_calls(ext), == ,0);
    teardown(ext);
}

static
void
test_direction(void)
{
    BinderExtCall* ext = setup();
    const BinderExtCallInfo* const* calls;

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_SETUP, "111");
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_ALERT, "222");
    calls = binder_ext_call_get_calls(ext);
    g_assert(calls[0]->flags & BINDER_EXT_CALL_FLAG_INCOMING);
    g_assert(calls[0]->flags & BINDER_EXT_CALL_FLAG_IMS);
    g_assert(!(calls[1]->flags & BINDER_EXT_CALL_FLAG_INCOMING));
    g_assert(calls[1]->flags & BINDER_EXT_CALL_FLAG_IMS);

    /* Later messages don't change the direction */
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_CONNECTED, "222");
    g_assert(!(binder_ext_call_get_calls(ext)[1]->flags &
        BINDER_EXT_CALL_FLAG_INCOMING));
    teardown(ext);
}

static
void
test_states(void)
{
    static const struct {
        CallInfoMsgType type;
        BINDER_EXT_CALL_STATE state;
    } map[] = {
        { CALL_INFO_MSG_TYPE_SETUP, BINDER_EXT_CALL_STATE_INCOMING },
        { CALL_INFO_MSG_TYPE_ALERT, BINDER_EXT_CALL_STATE_ALERTING },
        { CALL_INFO_MSG_TYPE_CONNECTED, BINDER_EXT_CALL_STATE_ACTIVE },
        { CALL_INFO_MSG_TYPE_HELD, BINDER_EXT_CALL_STATE_HOLDING },
        { CALL_INFO_MSG_TYPE_ACTIVE, BINDER_EXT_CALL_STATE_ACTIVE },
        { CALL_INFO_MSG_TYPE_REMOTE_HOLD, BINDER_EXT_CALL_STATE_ACTIVE },
        { CALL_INFO_MSG_TYPE_REMOTE_RESUME, BINDER_EXT_CALL_STATE_ACTIVE }
    };
    BinderExtCall* ext = setup();
    guint i;

    for (i = 0; i < G_N_ELEMENTS(map); i++) {
        test_radio_call_info(1, map[i].type, "111");
        g_assert_cmpint(binder_ext_call_get_calls(ext)[0]->state, == ,
            map[i].state);
    }

    /* Not a state we report */
    changes = 0;
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_MO_CALL_ID_ASSIGN, "111");
    g_assert_cmpint(changes, == ,0);
    teardown(ext);
}

static
void
test_disconnect(void)
{
    BinderExtCall* ext = setup();

    /* A call we never heard of */
    test_radio_call_info(5, CALL_INFO_MSG_TYPE_DISCONNECTED, "");
    g_assert_cmpint(disconnects, == ,0);
    g_assert_cmpint(changes, == ,0);

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_SETUP, "111");
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_DISCONNECTED, "111");
    g_assert_cmpint(disconnects, == ,1);
    g_assert_cmpint(last_reason, == ,BINDER_EXT_CALL_DISCONNECT_UNKNOWN);
    teardown(ext);
}

static
void
test_dial_ok(void)
{
    BinderExtCall* ext = setup();
    const guint id1 = dial(ext);

    g_assert_cmpuint(id1, != ,0);
    g_assert(test_request.submitted);
    g_assert_cmpint(destroyed, == ,0);

    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);
    g_assert_cmpint(completed, == ,1);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_OK);
    g_assert_cmpint(destroyed, == ,1);

    g_assert_cmpuint(dial(ext), != ,id1);
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);
    teardown(ext);
}

static
void
test_dial_errors(void)
{
    BinderExtCall* ext = setup();

    g_assert(dial(ext));
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_GENERIC_FAILURE);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_ERROR);

    /* Failed transactions are reported with no radio error */
    g_assert(dial(ext));
    test_request_complete(RADIO_TX_STATUS_TIMEOUT, RADIO_ERROR_NONE);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_ERROR);
    g_assert_cmpint(completed, == ,2);
    g_assert_cmpint(destroyed, == ,2);
    teardown(ext);
}

static
void
test_dial_submit_failure(void)
{
    BinderExtCall* ext = setup();

    test_request.fail_submit = TRUE;
    g_assert_cmpuint(dial(ext), == ,0);

    /* It's up to the caller to clean up */
    g_assert_cmpint(completed, == ,0);
    g_assert_cmpint(destroyed, == ,0);
    teardown(ext);
}

static
void
test_cancel(void)
{
    BinderExtCall* ext = setup();
    const guint id = dial(ext);

    binder_ext_call_cancel(ext, id + 1);
    g_assert_cmpint(test_request.cancelled, == ,0);

    binder_ext_call_cancel(ext, id);
    g_assert_cmpint(test_request.cancelled, == ,1);
    g_assert_cmpint(completed, == ,0);
    g_assert_cmpint(destroyed, == ,1);

    /* Nothing left to cancel */
    binder_ext_call_cancel(ext, id);
    g_assert_cmpint(test_request.cancelled, == ,1);
    teardown(ext);
}

static
void
test_hangup(void)
{
    BinderExtCall* ext = setup();

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_ACTIVE, "111");
    binder_ext_call_hangup(ext, 1, BINDER_EXT_CALL_HANGUP_TERMINATE,
        BINDER_EXT_CALL_HANGUP_NO_FLAGS, NULL, NULL, NULL);
    g_assert_cmpint(test_radio.hangup_all, == ,1);

    /* Must not take the other call down */
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_HELD, "222");
    binder_ext_call_hangup(ext, 1, BINDER_EXT_CALL_HANGUP_TERMINATE,
        BINDER_EXT_CALL_HANGUP_NO_FLAGS, NULL, NULL, NULL);
    g_assert_cmpint(test_radio.hangup_all, == ,1);
    teardown(ext);
}

static
void
test_aidl_dial(void)
{
    BinderExtCall* ext = setup_with(TRUE);

    g_assert(dial(ext));
    g_assert_cmpuint(test_request.code, == ,RADIO_VOICE_REQ_DIAL);
    g_assert_cmpstr(test_request.last_string, == ,"+31612");
    /* Dial is a parcelable: present, size, address, clir, no uusInfo */
    g_assert_cmpint(test_request.ints, == ,4);
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_OK);
    g_assert_cmpint(destroyed, == ,1);
    teardown(ext);
}


static
void
test_aidl_emergency(void)
{
    BinderExtCall* ext = setup_with(TRUE);

    /* Handed back to the plugin, nothing is sent */
    g_assert_cmpuint(binder_ext_call_dial(ext, "112",
        BINDER_EXT_TOA_UNKNOWN, BINDER_EXT_CALL_CLIR_DEFAULT,
        BINDER_EXT_CALL_DIAL_FLAGS_NONE, on_complete, on_destroy, NULL),
        == ,0);
    g_assert(!test_request.submitted);
    g_assert_cmpint(test_request.live, == ,0);
    g_assert_cmpint(destroyed, == ,0);
    teardown(ext);
}


static
void
test_aidl_calls(void)
{
    BinderExtCall* ext = setup_with(TRUE);

    g_assert(binder_ext_call_answer(ext, BINDER_EXT_CALL_ANSWER_NO_FLAGS,
        on_complete, on_destroy, NULL));
    g_assert_cmpuint(test_request.code, == ,RADIO_VOICE_REQ_ACCEPT_CALL);
    g_assert_cmpint(test_request.ints, == ,0);
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);

    /* Each call by its own id */
    g_assert(binder_ext_call_hangup(ext, 3, BINDER_EXT_CALL_HANGUP_TERMINATE,
        BINDER_EXT_CALL_HANGUP_NO_FLAGS, on_complete, on_destroy, NULL));
    g_assert_cmpuint(test_request.code, == ,RADIO_VOICE_REQ_HANGUP);
    g_assert_cmpint(test_request.last_int, == ,3);
    g_assert_cmpint(test_radio.hangup_all, == ,0);
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);

    g_assert(binder_ext_call_swap(ext, BINDER_EXT_CALL_SWAP_NO_FLAGS,
        BINDER_EXT_CALL_ANSWER_NO_FLAGS, on_complete, on_destroy, NULL));
    g_assert_cmpuint(test_request.code, == ,
        RADIO_VOICE_REQ_SWITCH_WAITING_OR_HOLDING_AND_ACTIVE);
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);

    g_assert(binder_ext_call_swap(ext, BINDER_EXT_CALL_SWAP_FLAG_HANGUP,
        BINDER_EXT_CALL_ANSWER_NO_FLAGS, on_complete, on_destroy, NULL));
    g_assert_cmpuint(test_request.code, == ,
        RADIO_VOICE_REQ_HANGUP_FOREGROUND_RESUME_BACKGROUND);
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);

    g_assert(binder_ext_call_conference(ext,
        BINDER_EXT_CALL_CONFERENCE_FLAGS_NONE, on_complete, on_destroy,
        NULL));
    g_assert_cmpuint(test_request.code, == ,RADIO_VOICE_REQ_CONFERENCE);
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_GENERIC_FAILURE);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_ERROR);

    g_assert(binder_ext_call_send_dtmf(ext, "5", on_complete, on_destroy,
        NULL));
    g_assert_cmpuint(test_request.code, == ,RADIO_VOICE_REQ_SEND_DTMF);
    g_assert_cmpstr(test_request.last_string, == ,"5");
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);
    g_assert(!binder_ext_call_send_dtmf(ext, "", on_complete, on_destroy,
        NULL));

    g_assert_cmpint(completed, == ,6);
    g_assert_cmpint(destroyed, == ,6);
    teardown(ext);
}


static
void
test_hidl_fallbacks(void)
{
    BinderExtCall* ext = setup();

    /* Over HIDL the plugin does these on its own IRadio */
    g_assert(!binder_ext_call_answer(ext, BINDER_EXT_CALL_ANSWER_NO_FLAGS,
        on_complete, on_destroy, NULL));
    g_assert(!binder_ext_call_swap(ext, BINDER_EXT_CALL_SWAP_NO_FLAGS,
        BINDER_EXT_CALL_ANSWER_NO_FLAGS, on_complete, on_destroy, NULL));
    g_assert(!binder_ext_call_conference(ext,
        BINDER_EXT_CALL_CONFERENCE_FLAGS_NONE, on_complete, on_destroy,
        NULL));
    g_assert(!binder_ext_call_send_dtmf(ext, "5", on_complete, on_destroy,
        NULL));
    g_assert(!test_request.submitted);
    g_assert_cmpint(destroyed, == ,0);

    /* The emergency check is for AIDL only, HIDL dials as before */
    g_assert(binder_ext_call_dial(ext, "112", BINDER_EXT_TOA_UNKNOWN,
        BINDER_EXT_CALL_CLIR_DEFAULT, BINDER_EXT_CALL_DIAL_FLAGS_NONE,
        on_complete, on_destroy, NULL));
    g_assert_cmpuint(test_request.code, == ,RADIO_REQ_DIAL);
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);
    teardown(ext);
}


static
void
test_no_radio(void)
{
    g_assert(!mtk_ims_call_new(NULL, client));
}

int
main(
    int argc,
    char* argv[])
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/ims_call/list_terminated", test_list_terminated);
    g_test_add_func("/ims_call/direction", test_direction);
    g_test_add_func("/ims_call/states", test_states);
    g_test_add_func("/ims_call/disconnect", test_disconnect);
    g_test_add_func("/ims_call/dial_ok", test_dial_ok);
    g_test_add_func("/ims_call/dial_errors", test_dial_errors);
    g_test_add_func("/ims_call/dial_submit_failure", test_dial_submit_failure);
    g_test_add_func("/ims_call/cancel", test_cancel);
    g_test_add_func("/ims_call/hangup", test_hangup);
    g_test_add_func("/ims_call/no_radio", test_no_radio);
    g_test_add_func("/ims_call/aidl_dial", test_aidl_dial);
    g_test_add_func("/ims_call/aidl_emergency", test_aidl_emergency);
    g_test_add_func("/ims_call/aidl_calls", test_aidl_calls);
    g_test_add_func("/ims_call/hidl_fallbacks", test_hidl_fallbacks);
    return g_test_run();
}
