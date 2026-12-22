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
#include <binder_ext_call_impl.h>
#include <binder_ext_ims_impl.h>

#include <radio_request.h>
#include <radio_voice_types.h>

static int completed;
static int destroyed;
static int changes;
static int disconnects;
static BINDER_EXT_CALL_RESULT last_result;
static BINDER_EXT_CALL_DISCONNECT_REASON last_reason;
static BinderExtCallInfo seen; /* the first call listed at the last change */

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
    const BinderExtCallInfo* const* calls = binder_ext_call_get_calls(ext);

    changes++;
    if (calls[0]) {
        seen = *calls[0];
        seen.number = NULL;
        seen.name = NULL;
    }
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

/*==========================================================================*
 * remote_hold: +ECPI 135/136 go to the plugin as supplementary service
 * notifications, MT code 2 (held) and 3 (retrieved), for the call
 *==========================================================================*/

typedef struct test_ssn {
    int count;
    BinderExtCallSuppSvcNotify last;
    char number[32];
} TestSsn;

static
void
on_ssn(
    BinderExtCall* ext,
    const BinderExtCallSuppSvcNotify* ssn,
    void* user_data)
{
    TestSsn* t = user_data;

    t->count++;
    t->last = *ssn;
    g_strlcpy(t->number, ssn->number ? ssn->number : "", sizeof(t->number));
    t->last.number = NULL;
    /* The call is listed by the time the plugin hears of it */
    g_assert_cmpuint(count_calls(ext), > ,0);
}

static
void
test_check_ssn(
    const TestSsn* t,
    int count,
    int code,
    guint call_id,
    const char* number)
{
    g_assert_cmpint(t->count, == ,count);
    g_assert(t->last.mt);
    g_assert_cmpint(t->last.code, == ,code);
    g_assert_cmpint(t->last.index, == ,0);
    g_assert_cmpstr(t->number, == ,number);
    g_assert_cmpint(t->last.type, == ,(number[0] == '+') ?
        BINDER_EXT_TOA_INTERNATIONAL : BINDER_EXT_TOA_LOCAL);
#if BINDER_EXT_CALL_INTERFACE_VERSION >= 2
    g_assert_cmpuint(t->last.call_id, == ,call_id);
#endif
}

static
void
test_remote_hold(void)
{
    BinderExtCall* ext = setup();
    TestSsn t;
    gulong id;

    memset(&t, 0, sizeof(t));
    id = binder_ext_call_add_ssn_handler(ext, on_ssn, &t);
    g_assert(id);

    /* Two calls: ours on hold, the other party's resumes and holds */
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_HELD, "111");
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_ACTIVE, "+31612345678");
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_REMOTE_HOLD, "+31612345678");
    test_check_ssn(&t, 1, 2, 2, "+31612345678");

    /* Said again: no change, nothing new */
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_REMOTE_HOLD, "+31612345678");
    g_assert_cmpint(t.count, == ,1);

    /* The other call isn't held by its party, a resume is no change */
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_REMOTE_RESUME, "111");
    g_assert_cmpint(t.count, == ,1);
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_REMOTE_HOLD, "111");
    test_check_ssn(&t, 2, 2, 1, "111");

    test_radio_call_info(2, CALL_INFO_MSG_TYPE_REMOTE_RESUME, "+31612345678");
    test_check_ssn(&t, 3, 3, 2, "+31612345678");
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_REMOTE_RESUME, "+31612345678");
    g_assert_cmpint(t.count, == ,3);

    /* Call 1 ends while held; a new call 1 starts unheld */
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_DISCONNECTED, "111");
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_SETUP, "333");
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_REMOTE_RESUME, "333");
    g_assert_cmpint(t.count, == ,3);
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_REMOTE_HOLD, "333");
    test_check_ssn(&t, 4, 2, 1, "333");

    /* A call that isn't listed: nothing for the plugin to put it on */
    test_radio_call_info(3, CALL_INFO_MSG_TYPE_REMOTE_HOLD, "444");
    g_assert_cmpint(t.count, == ,4);
    g_assert_cmpuint(count_calls(ext), == ,3);

    /* But once it is */
    test_radio_call_info(3, CALL_INFO_MSG_TYPE_REMOTE_HOLD, "444");
    test_check_ssn(&t, 5, 2, 3, "444");

    /* Each call has its own: call 2 was resumed, so this is news */
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_REMOTE_HOLD, "+31612345678");
    test_check_ssn(&t, 6, 2, 2, "+31612345678");

    binder_ext_call_remove_handler(ext, id);
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_REMOTE_RESUME, "+31612345678");
    g_assert_cmpint(t.count, == ,6);
    teardown(ext);
}

static
void
test_remote_hold_big_id(void)
{
    BinderExtCall* ext = setup();
    TestSsn t;
    gulong id;

    /* No bit for it in the masks: every notification goes out */
    memset(&t, 0, sizeof(t));
    id = binder_ext_call_add_ssn_handler(ext, on_ssn, &t);
    test_radio_call_info(40, CALL_INFO_MSG_TYPE_ACTIVE, "555");
    test_radio_call_info(40, CALL_INFO_MSG_TYPE_REMOTE_HOLD, "555");
    test_check_ssn(&t, 1, 2, 40, "555");
    test_radio_call_info(40, CALL_INFO_MSG_TYPE_REMOTE_RESUME, "555");
    test_check_ssn(&t, 2, 3, 40, "555");
    binder_ext_call_remove_handler(ext, id);
    teardown(ext);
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

/* Calls over Wi-Fi say so, and follow IMS from one network to the other */
static
void
test_iwlan(void)
{
#if BINDER_EXT_IMS_INTERFACE_VERSION >= 2
    BinderExtCall* ext = setup();
    const BinderExtCallInfo* const* calls;

    test_radio_ims_bearer(MTK_IMS_BEARER_WIFI);
    g_assert_cmpint(changes, == ,0);
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_SETUP, "111");
    calls = binder_ext_call_get_calls(ext);
    g_assert(calls[0]->flags & BINDER_EXT_CALL_FLAG_IMS);
    g_assert(calls[0]->flags & BINDER_EXT_CALL_FLAG_IWLAN);

    /* Handed over to LTE: the call says it, once */
    changes = 0;
    test_radio_ims_bearer(MTK_IMS_BEARER_CELLULAR);
    g_assert_cmpint(changes, == ,1);
    calls = binder_ext_call_get_calls(ext);
    g_assert(calls[0]->flags & BINDER_EXT_CALL_FLAG_IMS);
    g_assert(!(calls[0]->flags & BINDER_EXT_CALL_FLAG_IWLAN));

    /* Unknown is not Wi-Fi, and no change */
    test_radio_ims_bearer(MTK_IMS_BEARER_UNKNOWN);
    g_assert_cmpint(changes, == ,1);

    /* A new call on LTE stays off Wi-Fi, then both move to Wi-Fi */
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_ALERT, "222");
    calls = binder_ext_call_get_calls(ext);
    g_assert(!(calls[1]->flags & BINDER_EXT_CALL_FLAG_IWLAN));
    changes = 0;
    test_radio_ims_bearer(MTK_IMS_BEARER_WIFI);
    g_assert_cmpint(changes, == ,1);
    calls = binder_ext_call_get_calls(ext);
    g_assert(calls[0]->flags & BINDER_EXT_CALL_FLAG_IWLAN);
    g_assert(calls[1]->flags & BINDER_EXT_CALL_FLAG_IWLAN);
    teardown(ext);
#else
    g_test_skip("built for IMS extension interface version < 2");
#endif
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

    /* Not states we report */
    changes = 0;
    test_radio_call_info(1, (CallInfoMsgType)134, "111");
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
guint
hangup(
    BinderExtCall* ext,
    guint id)
{
    return binder_ext_call_hangup(ext, id, BINDER_EXT_CALL_HANGUP_TERMINATE,
        BINDER_EXT_CALL_HANGUP_NO_FLAGS, on_complete, on_destroy, NULL);
}

/*
 * Over HIDL the only IMS hangup is hangupAll. Its answer is the hangup's,
 * so the plugin doesn't hang the call up by id as well: that second
 * hangup finds the call gone and failed the request on an MT6877.
 */
static
void
test_hangup(void)
{
    BinderExtCall* ext = setup();

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_ACTIVE, "111");
    g_assert_cmpuint(hangup(ext, 1), != ,0);
    g_assert_cmpint(test_radio.hangup_all, == ,1);
    g_assert(test_radio_pending());
    g_assert_cmpint(completed, == ,0);
    test_radio_complete(0, 0);
    g_assert_cmpint(completed, == ,1);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_OK);
    g_assert_cmpint(destroyed, == ,1);

    /* The modem says no, or never answers */
    g_assert_cmpuint(hangup(ext, 1), != ,0);
    test_radio_complete(2, 0);
    g_assert_cmpint(completed, == ,2);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_ERROR);
    g_assert_cmpuint(hangup(ext, 1), != ,0);
    test_radio_complete(MTK_RADIO_EXT_RESULT_NO_ANSWER, 0);
    g_assert_cmpint(completed, == ,3);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_ERROR);
    g_assert_cmpint(destroyed, == ,3);

    /* Nobody to tell */
    g_assert_cmpuint(binder_ext_call_hangup(ext, 1,
        BINDER_EXT_CALL_HANGUP_TERMINATE, BINDER_EXT_CALL_HANGUP_NO_FLAGS,
        NULL, NULL, NULL), != ,0);
    test_radio_complete(0, 0);
    g_assert_cmpint(test_radio.hangup_all, == ,4);
    g_assert_cmpint(completed, == ,3);

    /* Cancelled: no answer, just the destroy */
    binder_ext_call_cancel(ext, hangup(ext, 1));
    g_assert_cmpint(test_radio.cancelled, == ,1);
    g_assert(!test_radio_pending());
    g_assert_cmpint(completed, == ,3);
    g_assert_cmpint(destroyed, == ,4);

    /* Not sent: the caller hangs up by id, and cleans up itself */
    test_radio.fail_submit = TRUE;
    g_assert_cmpuint(hangup(ext, 1), == ,0);
    test_radio.fail_submit = FALSE;
    g_assert_cmpint(test_radio.hangup_all, == ,6);
    g_assert_cmpint(destroyed, == ,4);

    /* Must not take the other call down */
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_HELD, "222");
    g_assert_cmpuint(hangup(ext, 1), == ,0);
    g_assert_cmpint(test_radio.hangup_all, == ,6);
    g_assert(!test_radio_pending());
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
const BinderExtCallInfo*
find_call(
    BinderExtCall* ext,
    guint id)
{
    const BinderExtCallInfo* const* calls = binder_ext_call_get_calls(ext);

    for (; *calls; calls++) {
        if ((*calls)->call_id == id) {
            return *calls;
        }
    }
    return NULL;
}

/* An MT6877 after a reboot: the dial got its id, then ended unanswered */
static
void
test_dial_ends_before_ringing(void)
{
    BinderExtCall* ext = setup();

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_MO_CALL_ID_ASSIGN,
        "+31621489831");
    g_assert_cmpint(changes, == ,0);
    g_assert_cmpuint(count_calls(ext), == ,0);

    /* Listed for the plugin to match oFono's dialing call, then ended */
    memset(&seen, 0, sizeof(seen));
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_DISCONNECTED, "+31621489831");
    g_assert_cmpint(seen.call_id, == ,1);
    g_assert_cmpint(seen.state, == ,BINDER_EXT_CALL_STATE_DIALING);
    g_assert(!(seen.flags & BINDER_EXT_CALL_FLAG_INCOMING));
    g_assert(seen.flags & BINDER_EXT_CALL_FLAG_IMS);
    g_assert_cmpint(changes, == ,2);
    g_assert_cmpint(disconnects, == ,1);
    g_assert_cmpuint(count_calls(ext), == ,0);

    /* Once only */
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_DISCONNECTED, "+31621489831");
    g_assert_cmpint(disconnects, == ,1);
    g_assert_cmpint(changes, == ,2);
    teardown(ext);
}

/*
 * An MT6877 with IMS over Wi-Fi gone stale: the dial got its id, then
 * the modem redialled it over CS, where IRadio lists it. Nothing here
 * may shadow that call; IMS never reports its end.
 */
static
void
test_dial_moved_to_cs(void)
{
    BinderExtCall* ext = setup();

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_MO_CALL_ID_ASSIGN,
        "+31644753302");
    g_assert_cmpuint(count_calls(ext), == ,0);
    g_assert_cmpint(changes, == ,0);
    teardown(ext);
}

/*
 * A dial not listed yet is the plugin's to hang up all the same: on an
 * MT6877 an IMS dial that never rang couldn't be ended. Over HIDL that's
 * hangupAll, as long as no other call is there to take down with it.
 */
static
void
test_dial_hangup_before_ringing(void)
{
    BinderExtCall* ext = setup();

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_MO_CALL_ID_ASSIGN, "222");
    g_assert_cmpuint(count_calls(ext), == ,0);
    g_assert_cmpuint(hangup(ext, 1), != ,0);
    g_assert_cmpint(test_radio.hangup_all, == ,1);
    test_radio_complete(0, 0);
    g_assert_cmpint(completed, == ,1);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_OK);

    /* No dial of that id, or another call up: by id, not all */
    g_assert_cmpuint(hangup(ext, 2), == ,0);
    test_radio_call_info(3, CALL_INFO_MSG_TYPE_HELD, "333");
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_MO_CALL_ID_ASSIGN, "444");
    g_assert_cmpuint(hangup(ext, 2), == ,0);
    test_radio_call_info(4, CALL_INFO_MSG_TYPE_ACTIVE, "555");
    g_assert_cmpuint(hangup(ext, 2), == ,0);
    g_assert_cmpint(test_radio.hangup_all, == ,1);
    g_assert(!test_radio_pending());
    teardown(ext);
}

/* A dial that rings is an ordinary call: its end is the usual one */
static
void
test_dial_rings(void)
{
    BinderExtCall* ext = setup();

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_MO_CALL_ID_ASSIGN, "222");
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_ALERT, "222");
    g_assert_cmpint(changes, == ,1);
    g_assert_cmpint(find_call(ext, 1)->state, == ,
        BINDER_EXT_CALL_STATE_ALERTING);
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_DISCONNECTED, "222");
    g_assert_cmpint(disconnects, == ,1);
    g_assert_cmpint(changes, == ,2);
    g_assert_cmpuint(count_calls(ext), == ,0);

    /* Its id taken over by an incoming call, which ends unanswered */
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_SETUP, "333");
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_DISCONNECTED, "333");
    g_assert_cmpint(disconnects, == ,2);
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_DISCONNECTED, "333");
    g_assert_cmpint(disconnects, == ,2);
    teardown(ext);
}

/* A conference host gets its id the same way, and shows once connected */
static
void
test_conference_host_id(void)
{
    BinderExtCall* ext = setup();

    test_radio_call_info_mode(3, CALL_INFO_MSG_TYPE_MO_CALL_ID_ASSIGN, 22, "");
    g_assert(!find_call(ext, 3));
    test_radio_call_info_mode(3, CALL_INFO_MSG_TYPE_CONNECTED, 22, "");
    g_assert(find_call(ext, 3)->flags & BINDER_EXT_CALL_FLAG_MPTY);
    teardown(ext);
}

/* What an MT6835 sends on a merge: a new host, then it takes both calls */
static
void
test_conference(void)
{
    BinderExtCall* ext = setup_with(TRUE);
    const BinderExtCallInfo* call;

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_HELD, "111");
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_ACTIVE, "222");
    test_radio_call_info_mode(3, CALL_INFO_MSG_TYPE_ALERT, 22, "");
    g_assert(find_call(ext, 3)->flags & BINDER_EXT_CALL_FLAG_MPTY);
    g_assert(!(find_call(ext, 1)->flags & BINDER_EXT_CALL_FLAG_MPTY));
    test_radio_call_info_mode(3, CALL_INFO_MSG_TYPE_CONNECTED, 22, "");

    /* +ECONF takes them in, the RIL drops them, they stay */
    test_radio_econf(3, 1, TRUE);
    test_radio_econf(3, 2, TRUE);
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_DISCONNECTED, "111");
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_DISCONNECTED, "222");
    g_assert_cmpint(disconnects, == ,0);
    g_assert_cmpuint(count_calls(ext), == ,3);
    call = find_call(ext, 1);
    g_assert_cmpint(call->state, == ,BINDER_EXT_CALL_STATE_ACTIVE);
    g_assert_cmpstr(call->number, == ,"111");

    /* The parties follow the host */
    test_radio_call_info_mode(3, CALL_INFO_MSG_TYPE_HELD, 22, "");
    g_assert_cmpint(find_call(ext, 2)->state, == ,
        BINDER_EXT_CALL_STATE_HOLDING);

    /* Hanging up a party takes it out, the conference stays */
    g_assert(binder_ext_call_hangup(ext, 1, BINDER_EXT_CALL_HANGUP_TERMINATE,
        BINDER_EXT_CALL_HANGUP_NO_FLAGS, on_complete, on_destroy, NULL));
    g_assert_cmpint(test_radio.conf_removes, == ,1);
    g_assert(!test_request.submitted);
    test_radio_complete(0, 0);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_OK);

    /* One leaves */
    test_radio_econf(3, 2, FALSE);
    g_assert_cmpint(disconnects, == ,1);
    g_assert(!find_call(ext, 2));

    /* The RIL hands a party's id to a new call */
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_SETUP, "444");
    g_assert_cmpint(disconnects, == ,2);
    g_assert_cmpstr(find_call(ext, 1)->number, == ,"444");

    /* The host goes, the new call isn't a party */
    test_radio_call_info_mode(3, CALL_INFO_MSG_TYPE_DISCONNECTED, 22, "");
    g_assert_cmpint(disconnects, == ,3);
    g_assert_cmpuint(count_calls(ext), == ,1);
    g_assert(binder_ext_call_hangup(ext, 1, BINDER_EXT_CALL_HANGUP_TERMINATE,
        BINDER_EXT_CALL_HANGUP_NO_FLAGS, on_complete, on_destroy, NULL));
    g_assert_cmpint(test_request.last_int, == ,1);
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_DISCONNECTED, "444");
    g_assert_cmpint(disconnects, == ,4);
    g_assert_cmpuint(count_calls(ext), == ,0);
    teardown(ext);
}

/* Two calls merged on an MT6835: host 3, parties 1 and 2 */
static
BinderExtCall*
setup_conference(void)
{
    BinderExtCall* ext = setup_with(TRUE);

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_HELD, "+31621489831");
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_ACTIVE, "0644753302");
    test_radio_call_info_mode(3, CALL_INFO_MSG_TYPE_CONNECTED, 22, "");
    test_radio_econf(3, 1, TRUE);
    test_radio_econf(3, 2, TRUE);
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_DISCONNECTED, "+31621489831");
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_DISCONNECTED, "0644753302");
    g_assert_cmpuint(count_calls(ext), == ,3);
    g_assert_cmpint(disconnects, == ,0);
    return ext;
}

/* A party hangs up: no +ECONF, the server's list just leaves it out */
static
void
test_conference_party_leaves(void)
{
    static const char* both[] = { "+31621489831", "+31644753302", NULL };
    static const char* one[] = { "sip:+31621489831@ims.example;user=phone",
        NULL };
    BinderExtCall* ext = setup_conference();

    /* Everyone still there: nothing changes */
    changes = 0;
    test_radio_conf_info(both);
    g_assert_cmpint(disconnects, == ,0);
    g_assert_cmpint(changes, == ,0);
    g_assert_cmpuint(count_calls(ext), == ,3);

    test_radio_conf_info(one);
    g_assert_cmpint(disconnects, == ,1);
    g_assert_cmpint(changes, == ,1);
    g_assert(!find_call(ext, 2));
    g_assert(find_call(ext, 1));
    g_assert(find_call(ext, 3));

    /* The RIL may reuse the id for a call of its own, not a party */
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_SETUP, "+31600000002");
    g_assert_cmpint(disconnects, == ,1);

    /* The one left still follows the host and ends with it */
    test_radio_call_info_mode(3, CALL_INFO_MSG_TYPE_DISCONNECTED, 22, "");
    g_assert_cmpint(disconnects, == ,3);
    g_assert_cmpuint(count_calls(ext), == ,1);
    g_assert_cmpstr(find_call(ext, 2)->number, == ,"+31600000002");
    teardown(ext);
}

/* An MT6877's list names the host too and says who left */
static
void
test_conference_party_hung_up(void)
{
    static const char* with_host[] = { "+31652044684", "+31621489831",
        NULL };
    static const char* left[] = { "sip:+31644753302@ims.example", NULL };
    static const char* both[] = { "+31652044684", "+31621489831",
        "+31644753302", NULL };
    static const char* stranger[] = { "+31699999999", NULL };
    static const char* none[] = { NULL };
    BinderExtCall* ext = setup_conference();

    /* Back in under a new endpoint: listed both ways, it stays */
    test_radio_conf_info_gone(both, left);
    g_assert_cmpint(disconnects, == ,0);

    /* Someone else left, or nobody */
    changes = 0;
    test_radio_conf_info_gone(with_host, stranger);
    test_radio_conf_info_gone(with_host, none);
    test_radio_conf_info_gone(NULL, NULL);
    g_assert_cmpint(disconnects, == ,0);
    g_assert_cmpint(changes, == ,0);
    g_assert_cmpuint(count_calls(ext), == ,3);

    /* A call of its own with that number isn't a party */
    test_radio_call_info(5, CALL_INFO_MSG_TYPE_HELD, "+31644753302");
    changes = 0;

    test_radio_conf_info_gone(with_host, left);
    g_assert_cmpint(disconnects, == ,1);
    g_assert_cmpint(changes, == ,1);
    g_assert(!find_call(ext, 2));
    g_assert(find_call(ext, 1));
    g_assert(find_call(ext, 3));
    g_assert(find_call(ext, 5));

    /* Said again, nothing more goes */
    test_radio_conf_info_gone(with_host, left);
    g_assert_cmpint(disconnects, == ,1);

    /* A new call on the id isn't a party, it doesn't follow the host */
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_SETUP, "+31600000002");
    test_radio_call_info_mode(3, CALL_INFO_MSG_TYPE_HELD, 22, "");
    g_assert_cmpint(find_call(ext, 1)->state, == ,
        BINDER_EXT_CALL_STATE_HOLDING);
    g_assert_cmpint(find_call(ext, 2)->state, == ,
        BINDER_EXT_CALL_STATE_INCOMING);
    teardown(ext);
}

/* No list given at all for those still in: a leaver still goes */
static
void
test_conference_party_hung_up_alone(void)
{
    static const char* left[] = { "+31621489831", NULL };
    BinderExtCall* ext = setup_conference();

    test_radio_conf_info_gone(NULL, left);
    g_assert_cmpint(disconnects, == ,1);
    g_assert(!find_call(ext, 1));
    g_assert(find_call(ext, 2));
    teardown(ext);
}

/* All listed are ours and one left: one drop, one change */
static
void
test_conference_party_hung_up_listed(void)
{
    static const char* still[] = { "+31621489831", NULL };
    static const char* left[] = { "+31644753302", NULL };
    BinderExtCall* ext = setup_conference();

    changes = 0;
    test_radio_conf_info_gone(still, left);
    g_assert_cmpint(disconnects, == ,1);
    g_assert_cmpint(changes, == ,1);
    g_assert(!find_call(ext, 2));
    g_assert(find_call(ext, 1));
    teardown(ext);
}

/* Lists that say nothing about our parties leave them alone */
static
void
test_conference_party_unknown(void)
{
    static const char* stranger[] = { "+31621489831", "+31699999999", NULL };
    static const char* name[] = { "sip:alice@ims.example", NULL };
    static const char* none[] = { NULL };
    static const char* other_call[] = { "+31621489831", "+31600000005",
        NULL };
    BinderExtCall* ext = setup_conference();

    /* A call of its own, outside the conference, isn't a party */
    test_radio_call_info(5, CALL_INFO_MSG_TYPE_HELD, "+31600000005");
    test_radio_conf_info(other_call);
    g_assert_cmpint(disconnects, == ,0);
    g_assert(find_call(ext, 2));
    test_radio_call_info(5, CALL_INFO_MSG_TYPE_DISCONNECTED, "+31600000005");
    g_assert_cmpint(disconnects, == ,1);

    test_radio_conf_info(stranger);
    test_radio_conf_info(name);
    test_radio_conf_info(none);
    test_radio_conf_info(NULL);
    g_assert_cmpint(disconnects, == ,1);
    g_assert_cmpuint(count_calls(ext), == ,3);
    teardown(ext);
}

/* A hidden caller can't be found in the list, so it stays */
static
void
test_conference_party_hidden(void)
{
    static const char* one[] = { "+31621489831", NULL };
    BinderExtCall* ext = setup_with(TRUE);

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_HELD, "+31621489831");
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_ACTIVE, "");
    test_radio_call_info_mode(3, CALL_INFO_MSG_TYPE_CONNECTED, 22, "");
    test_radio_econf(3, 1, TRUE);
    test_radio_econf(3, 2, TRUE);
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_DISCONNECTED, "+31621489831");
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_DISCONNECTED, "");

    test_radio_conf_info(one);
    g_assert_cmpint(disconnects, == ,0);
    g_assert(find_call(ext, 2));

    /* Nor when the list says an empty address left */
    {
        static const char* empty[] = { "", NULL };

        test_radio_conf_info_gone(one, empty);
        g_assert_cmpint(disconnects, == ,0);
        g_assert(find_call(ext, 2));
    }
    teardown(ext);
}

/* Before anyone has joined, a list drops nothing */
static
void
test_conference_party_joining(void)
{
    static const char* one[] = { "+31621489831", NULL };
    BinderExtCall* ext = setup_with(TRUE);

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_HELD, "+31621489831");
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_ACTIVE, "+31644753302");
    test_radio_call_info_mode(3, CALL_INFO_MSG_TYPE_CONNECTED, 22, "");
    test_radio_econf(3, 1, TRUE);
    test_radio_econf(3, 2, TRUE);
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_DISCONNECTED, "+31621489831");

    /* 2 is still joining, 1 has joined and is listed */
    test_radio_conf_info(one);
    g_assert_cmpint(disconnects, == ,0);
    g_assert(find_call(ext, 2));

    /* Said to have left while still joining, it isn't a party yet */
    {
        static const char* two[] = { "+31644753302", NULL };

        test_radio_conf_info_gone(one, two);
        g_assert_cmpint(disconnects, == ,0);
        g_assert(find_call(ext, 2));
    }
    teardown(ext);
}

static
gboolean
on_wait_done(
    gpointer loop)
{
    g_main_loop_quit(loop);
    return G_SOURCE_REMOVE;
}

/* Runs the main loop for longer than a dropped call waits to join */
static
void
wait_join(void)
{
    GMainLoop* loop = g_main_loop_new(NULL, FALSE);

    g_timeout_add(1500, on_wait_done, loop);
    g_main_loop_run(loop);
    g_main_loop_unref(loop);
}

/* An MT6877 (HIDL): asked to merge, the RIL drops each call, then +ECONF */
static
BinderExtCall*
setup_hidl_merge(void)
{
    BinderExtCall* ext = setup();

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_HELD, "+31621489831");
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_ACTIVE, "+31644753302");
    /* HIDL leaves the request to the plugin */
    g_assert_cmpuint(binder_ext_call_conference(ext,
        BINDER_EXT_CALL_CONFERENCE_FLAGS_NONE, on_complete, on_destroy,
        NULL), == ,0);
    test_radio_call_info_mode(3, CALL_INFO_MSG_TYPE_CONNECTED, 22, "");
    return ext;
}

static
void
test_hidl_merge_race(void)
{
    BinderExtCall* ext = setup_hidl_merge();
    const BinderExtCallInfo* call;

    changes = 0;
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_DISCONNECTED, "+31621489831");
    g_assert_cmpint(disconnects, == ,0);
    g_assert_cmpint(changes, == ,0);
    g_assert_cmpuint(count_calls(ext), == ,3);
    test_radio_econf(3, 1, TRUE);
    g_assert_cmpint(changes, == ,1);
    call = find_call(ext, 1);
    g_assert(call);
    g_assert_cmpint(call->state, == ,BINDER_EXT_CALL_STATE_ACTIVE);
    g_assert_cmpstr(call->number, == ,"+31621489831");

    test_radio_call_info(2, CALL_INFO_MSG_TYPE_DISCONNECTED, "+31644753302");
    test_radio_econf(3, 2, TRUE);
    wait_join();
    g_assert_cmpint(disconnects, == ,0);
    g_assert_cmpuint(count_calls(ext), == ,3);

    /* They are parties now: they follow the host */
    test_radio_call_info_mode(3, CALL_INFO_MSG_TYPE_HELD, 22, "");
    g_assert_cmpint(find_call(ext, 2)->state, == ,
        BINDER_EXT_CALL_STATE_HOLDING);

    /* The server's list drops the one who hung up */
    {
        static const char* one[] = { "+31621489831", NULL };

        test_radio_conf_info(one);
        g_assert_cmpint(disconnects, == ,1);
        g_assert(!find_call(ext, 2));
    }
    test_radio_call_info_mode(3, CALL_INFO_MSG_TYPE_DISCONNECTED, 22, "");
    g_assert_cmpint(disconnects, == ,3);
    g_assert_cmpuint(count_calls(ext), == ,0);
    teardown(ext);
}

/* A call that ends mid-merge and never joins is reported, just later */
static
void
test_hidl_merge_not_joined(void)
{
    BinderExtCall* ext = setup_hidl_merge();

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_DISCONNECTED, "+31621489831");
    test_radio_econf(3, 1, TRUE);
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_DISCONNECTED, "+31644753302");
    g_assert_cmpint(disconnects, == ,0);
    changes = 0;
    wait_join();
    g_assert_cmpint(disconnects, == ,1);
    g_assert_cmpint(changes, == ,1);
    g_assert(!find_call(ext, 2));
    g_assert(find_call(ext, 1));

    /* A new call on that id joins the usual way, +ECONF first */
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_ACTIVE, "+31600000002");
    changes = 0;
    test_radio_econf(3, 2, TRUE);
    g_assert_cmpint(changes, == ,0);
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_DISCONNECTED, "+31600000002");
    g_assert_cmpint(disconnects, == ,1);
    g_assert_cmpstr(find_call(ext, 2)->number, == ,"+31600000002");
    teardown(ext);
}

/* The host ends while a dropped call waits: both go at once */
static
void
test_hidl_merge_host_ends(void)
{
    BinderExtCall* ext = setup_hidl_merge();

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_DISCONNECTED, "+31621489831");
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_DISCONNECTED, "+31644753302");
    g_assert_cmpint(disconnects, == ,0);
    test_radio_call_info_mode(3, CALL_INFO_MSG_TYPE_DISCONNECTED, 22, "");
    g_assert_cmpint(disconnects, == ,3);
    g_assert_cmpuint(count_calls(ext), == ,0);
    wait_join();
    g_assert_cmpint(disconnects, == ,3);
    teardown(ext);
}

/* The RIL reuses a held-back id for a call of its own */
static
void
test_hidl_merge_id_reused(void)
{
    BinderExtCall* ext = setup_hidl_merge();

    /* An id too big to track is reported at once */
    test_radio_call_info(40, CALL_INFO_MSG_TYPE_ACTIVE, "+31600000040");
    test_radio_call_info(40, CALL_INFO_MSG_TYPE_DISCONNECTED, "+31600000040");
    g_assert_cmpint(disconnects, == ,1);
    g_assert(!find_call(ext, 40));
    disconnects = 0;

    test_radio_call_info(2, CALL_INFO_MSG_TYPE_DISCONNECTED, "+31644753302");
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_SETUP, "+31600000002");
    g_assert_cmpint(disconnects, == ,1);
    g_assert_cmpstr(find_call(ext, 2)->number, == ,"+31600000002");
    g_assert(find_call(ext, 2)->flags & BINDER_EXT_CALL_FLAG_INCOMING);
    wait_join();
    g_assert_cmpint(disconnects, == ,1);
    g_assert(find_call(ext, 2));
    teardown(ext);
}

/* Without a merge asked for, a call that ends is gone at once */
static
void
test_hidl_no_merge(void)
{
    BinderExtCall* ext = setup();

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_ACTIVE, "+31621489831");
    test_radio_call_info_mode(3, CALL_INFO_MSG_TYPE_CONNECTED, 22, "");
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_DISCONNECTED, "+31621489831");
    g_assert_cmpint(disconnects, == ,1);
    g_assert(!find_call(ext, 1));

    /* Nor does the host itself wait, mid-merge or not */
    g_assert_cmpuint(binder_ext_call_conference(ext,
        BINDER_EXT_CALL_CONFERENCE_FLAGS_NONE, NULL, NULL, NULL), == ,0);
    test_radio_call_info_mode(3, CALL_INFO_MSG_TYPE_DISCONNECTED, 22, "");
    g_assert_cmpint(disconnects, == ,2);
    g_assert_cmpuint(count_calls(ext), == ,0);
    teardown(ext);
}

/* Hanging up a party takes it out, as ImsService's removeParticipants */
static
void
test_conference_remove_party(void)
{
    BinderExtCall* ext = setup_conference();
    guint id;

    id = hangup(ext, 2);
    g_assert_cmpuint(id, != ,0);
    g_assert_cmpint(test_radio.conf_removes, == ,1);
    g_assert_cmpuint(test_radio.last_conf_id, == ,3);
    g_assert_cmpuint(test_radio.last_conf_call_id, == ,2);
    g_assert_cmpstr(test_radio.last_conf_address, == ,"0644753302");
    g_assert(!test_request.submitted);

    /* The answer says it's done, +ECONF takes the party away */
    test_radio_complete(0, 0);
    g_assert_cmpint(completed, == ,1);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_OK);
    g_assert_cmpint(destroyed, == ,1);
    g_assert(!test_request.submitted);
    g_assert_cmpuint(count_calls(ext), == ,3);
    test_radio_econf(3, 2, FALSE);
    g_assert_cmpint(disconnects, == ,1);
    g_assert(!find_call(ext, 2));

    /* The last party ends the conference */
    g_assert_cmpuint(hangup(ext, 1), != ,0);
    g_assert_cmpint(test_radio.conf_removes, == ,1);
    g_assert_cmpuint(test_request.code, == ,RADIO_VOICE_REQ_HANGUP);
    g_assert_cmpint(test_request.last_int, == ,3);
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);
    g_assert_cmpint(completed, == ,2);
    teardown(ext);
}

/* The server keeps the party: the conference ends, as it did before */
static
void
test_conference_remove_party_fails(void)
{
    BinderExtCall* ext = setup_conference();
    guint id;

    id = hangup(ext, 1);
    g_assert_cmpuint(id, != ,0);
    test_radio_complete(2, 0);
    g_assert_cmpint(completed, == ,0);
    g_assert_cmpint(destroyed, == ,0);
    g_assert(test_request.submitted);
    g_assert_cmpuint(test_request.code, == ,RADIO_VOICE_REQ_HANGUP);
    g_assert_cmpint(test_request.last_int, == ,3);
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);
    g_assert_cmpint(completed, == ,1);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_OK);
    g_assert_cmpint(destroyed, == ,1);

    /* Cancelled while the conference ends: no answer, just the destroy */
    id = hangup(ext, 1);
    test_radio_complete(MTK_RADIO_EXT_RESULT_NO_ANSWER, 0);
    binder_ext_call_cancel(ext, id);
    g_assert_cmpint(test_request.cancelled, == ,1);
    g_assert_cmpint(completed, == ,1);
    g_assert_cmpint(destroyed, == ,2);

    /* Cancelled before the answer */
    binder_ext_call_cancel(ext, hangup(ext, 1));
    g_assert_cmpint(test_radio.cancelled, == ,1);
    g_assert(!test_radio_pending());
    g_assert_cmpint(destroyed, == ,3);

    /* Nor can the conference be ended: the error is the answer */
    g_assert_cmpuint(hangup(ext, 1), != ,0);
    test_request.fail_submit = TRUE;
    test_radio_complete(2, 0);
    test_request.fail_submit = FALSE;
    g_assert_cmpint(completed, == ,2);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_ERROR);
    g_assert_cmpint(destroyed, == ,4);

    /* The party left anyway: nothing to end, the error is the answer */
    test_request.submitted = FALSE;
    g_assert_cmpuint(hangup(ext, 1), != ,0);
    test_radio_econf(3, 1, FALSE);
    test_radio_complete(2, 0);
    g_assert(!test_request.submitted);
    g_assert_cmpint(completed, == ,3);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_ERROR);
    g_assert_cmpint(destroyed, == ,5);

    /* The last party ends the conference */
    g_assert_cmpuint(hangup(ext, 2), != ,0);
    g_assert_cmpint(test_radio.conf_removes, == ,5);
    g_assert_cmpuint(test_request.code, == ,RADIO_VOICE_REQ_HANGUP);
    g_assert_cmpint(test_request.last_int, == ,3);
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);
    g_assert_cmpint(completed, == ,4);
    teardown(ext);
}

/* Without the request, or a number to name, the conference ends */
static
void
test_conference_remove_party_unsent(void)
{
    BinderExtCall* ext = setup_conference();

    test_radio.no_conf_remove = TRUE;
    g_assert_cmpuint(hangup(ext, 1), != ,0);
    g_assert_cmpuint(test_request.code, == ,RADIO_VOICE_REQ_HANGUP);
    g_assert_cmpint(test_request.last_int, == ,3);
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);
    g_assert_cmpint(completed, == ,1);
    g_assert_cmpint(destroyed, == ,1);
    teardown(ext);

    ext = setup_with(TRUE);
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_HELD, "");
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_ACTIVE, "0644753302");
    test_radio_call_info_mode(3, CALL_INFO_MSG_TYPE_CONNECTED, 22, "");
    test_radio_econf(3, 1, TRUE);
    test_radio_econf(3, 2, TRUE);
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_DISCONNECTED, "");
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_DISCONNECTED, "0644753302");
    g_assert_cmpuint(hangup(ext, 1), != ,0);
    g_assert_cmpint(test_radio.conf_removes, == ,0);
    g_assert_cmpint(test_request.last_int, == ,3);
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);
    teardown(ext);
}

/* No per-call hangup over HIDL, a party takes the whole conference down */
static
void
test_hidl_conference(void)
{
    BinderExtCall* ext = setup();

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_ACTIVE, "111");
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_HELD, "222");
    test_radio_call_info_mode(3, CALL_INFO_MSG_TYPE_CONNECTED, 23, "");
    test_radio_econf(3, 1, TRUE);
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_DISCONNECTED, "111");
    binder_ext_call_hangup(ext, 1, BINDER_EXT_CALL_HANGUP_TERMINATE,
        BINDER_EXT_CALL_HANGUP_NO_FLAGS, NULL, NULL, NULL);
    g_assert_cmpint(test_radio.hangup_all, == ,0);

    test_radio_econf(3, 2, TRUE);
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_DISCONNECTED, "222");

    /* With two parties, one goes on its own */
    g_assert_cmpuint(hangup(ext, 1), != ,0);
    g_assert_cmpint(test_radio.conf_removes, == ,1);
    g_assert_cmpstr(test_radio.last_conf_address, == ,"111");
    g_assert_cmpint(test_radio.hangup_all, == ,0);
    test_radio_complete(0, 0);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_OK);

    /* Kept, the conference ends with hangupAll and its answer */
    g_assert_cmpuint(hangup(ext, 1), != ,0);
    test_radio_complete(2, 0);
    g_assert_cmpint(test_radio.hangup_all, == ,1);
    g_assert_cmpint(completed, == ,1);
    test_radio_complete(0, 0);
    g_assert_cmpint(completed, == ,2);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_OK);

    /* Not with another call around, the error is the answer */
    test_radio_call_info(4, CALL_INFO_MSG_TYPE_HELD, "444");
    g_assert_cmpuint(hangup(ext, 1), != ,0);
    test_radio_complete(2, 0);
    g_assert_cmpint(test_radio.hangup_all, == ,1);
    g_assert(!test_radio_pending());
    g_assert_cmpint(completed, == ,3);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_ERROR);
    g_assert_cmpint(destroyed, == ,3);

    /* Nor if hangupAll can't be sent */
    test_radio_call_info(4, CALL_INFO_MSG_TYPE_DISCONNECTED, "444");
    g_assert_cmpuint(hangup(ext, 1), != ,0);
    test_radio.fail_submit = TRUE;
    test_radio_complete(2, 0);
    test_radio.fail_submit = FALSE;
    g_assert_cmpint(completed, == ,4);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_ERROR);
    g_assert_cmpint(destroyed, == ,4);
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


/*
 * An MT6877 doesn't hold the active call for a second dial: both end up
 * active and the merge fails. Hold it first, dial once it's listed held.
 */
static
void
test_dial_holds_active(void)
{
    BinderExtCall* ext = setup();

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_ACTIVE, "111");
    g_assert(dial(ext));
    g_assert_cmpuint(test_request.code, == ,
        RADIO_REQ_SWITCH_WAITING_OR_HOLDING_AND_ACTIVE);
    g_assert_cmpint(test_request.ints, == ,0);

    /* Answered, but not listed held yet: no dial */
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);
    g_assert_cmpint(test_request.live, == ,0);
    g_assert_cmpint(completed, == ,0);
    g_assert_cmpint(destroyed, == ,0);

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_HELD, "111");
    g_assert_cmpuint(test_request.code, == ,RADIO_REQ_DIAL);
    g_assert_cmpint(test_request.live, == ,1);
    g_assert_cmpint(completed, == ,0);
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);
    g_assert_cmpint(completed, == ,1);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_OK);
    g_assert_cmpint(destroyed, == ,1);

    /* With a call ringing the switch would answer it: dial as is */
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_ACTIVE, "111");
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_SETUP, "222");
    g_assert(dial(ext));
    g_assert_cmpuint(test_request.code, == ,RADIO_REQ_DIAL);
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);
    g_assert_cmpint(destroyed, == ,2);
    test_radio_call_info(2, CALL_INFO_MSG_TYPE_DISCONNECTED, "222");
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_HELD, "111");

    /* Nothing active, nothing to hold */
    memset(&test_request, 0, sizeof(test_request));
    g_assert(dial(ext));
    g_assert_cmpuint(test_request.code, == ,RADIO_REQ_DIAL);
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);
    g_assert_cmpint(destroyed, == ,3);
    teardown(ext);
}

/* Listed held before the answer comes: the answer dials */
static
void
test_dial_held_first(void)
{
    BinderExtCall* ext = setup_with(TRUE);

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_CONNECTED, "111");
    g_assert(dial(ext));
    g_assert_cmpuint(test_request.code, == ,
        RADIO_VOICE_REQ_SWITCH_WAITING_OR_HOLDING_AND_ACTIVE);
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_HELD, "111");
    g_assert_cmpuint(test_request.code, == ,
        RADIO_VOICE_REQ_SWITCH_WAITING_OR_HOLDING_AND_ACTIVE);
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);
    g_assert_cmpuint(test_request.code, == ,RADIO_VOICE_REQ_DIAL);
    g_assert_cmpstr(test_request.last_string, == ,"+31612");
    g_assert_cmpint(test_request.live, == ,1);
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);
    g_assert_cmpint(completed, == ,1);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_OK);
    g_assert_cmpint(destroyed, == ,1);
    teardown(ext);
}

/* No hold, no dial: the failure is the dial's */
static
void
test_dial_hold_fails(void)
{
    BinderExtCall* ext = setup();

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_ACTIVE, "111");
    g_assert(dial(ext));
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_GENERIC_FAILURE);
    g_assert_cmpint(completed, == ,1);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_ERROR);
    g_assert_cmpint(destroyed, == ,1);
    g_assert_cmpint(test_request.live, == ,0);

    /* A late +ECPI 131 dials nothing */
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_HELD, "111");
    g_assert_cmpuint(test_request.code, == ,
        RADIO_REQ_SWITCH_WAITING_OR_HOLDING_AND_ACTIVE);
    g_assert_cmpint(test_request.live, == ,0);

    /* Not sent: the caller cleans up */
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_ACTIVE, "111");
    test_request.fail_submit = TRUE;
    g_assert_cmpuint(dial(ext), == ,0);
    g_assert_cmpint(destroyed, == ,1);
    g_assert_cmpint(test_request.live, == ,0);

    /* The dial can't be sent once held */
    test_request.fail_submit = FALSE;
    g_assert(dial(ext));
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);
    test_request.fail_submit = TRUE;
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_HELD, "111");
    g_assert_cmpuint(test_request.code, == ,RADIO_REQ_DIAL);
    g_assert_cmpint(completed, == ,2);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_ERROR);
    g_assert_cmpint(destroyed, == ,2);
    g_assert_cmpint(test_request.live, == ,0);
    teardown(ext);
}

static
void
test_dial_hold_cancel(void)
{
    BinderExtCall* ext = setup();
    guint id;

    /* While the hold is sent */
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_ACTIVE, "111");
    id = dial(ext);
    binder_ext_call_cancel(ext, id);
    g_assert_cmpint(test_request.cancelled, == ,1);
    g_assert_cmpint(completed, == ,0);
    g_assert_cmpint(destroyed, == ,1);
    g_assert_cmpint(test_request.live, == ,0);

    /* While it waits for the call to be listed held */
    id = dial(ext);
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);
    binder_ext_call_cancel(ext, id);
    g_assert_cmpint(completed, == ,0);
    g_assert_cmpint(destroyed, == ,2);
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_HELD, "111");
    g_assert_cmpuint(test_request.code, == ,
        RADIO_REQ_SWITCH_WAITING_OR_HOLDING_AND_ACTIVE);
    g_assert_cmpint(test_request.live, == ,0);

    /* And once it dials */
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_ACTIVE, "111");
    id = dial(ext);
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_HELD, "111");
    g_assert_cmpuint(test_request.code, == ,RADIO_REQ_DIAL);
    binder_ext_call_cancel(ext, id);
    g_assert_cmpint(test_request.cancelled, == ,2);
    g_assert_cmpint(completed, == ,0);
    g_assert_cmpint(destroyed, == ,3);
    g_assert_cmpint(test_request.live, == ,0);
    teardown(ext);
}

/* A call that stays active fails the dial, rather than dialing beside it */
static
void
test_dial_hold_timeout(void)
{
    BinderExtCall* ext = setup();
    GMainLoop* loop = g_main_loop_new(NULL, FALSE);

    test_radio_call_info(1, CALL_INFO_MSG_TYPE_ACTIVE, "111");
    g_assert(dial(ext));
    test_request_complete(RADIO_TX_STATUS_OK, RADIO_ERROR_NONE);
    g_timeout_add(5500, on_wait_done, loop);
    g_main_loop_run(loop);
    g_main_loop_unref(loop);
    g_assert_cmpint(completed, == ,1);
    g_assert_cmpint(last_result, == ,BINDER_EXT_CALL_RESULT_ERROR);
    g_assert_cmpint(destroyed, == ,1);
    g_assert_cmpint(test_request.live, == ,0);

    /* Too late */
    test_radio_call_info(1, CALL_INFO_MSG_TYPE_HELD, "111");
    g_assert_cmpuint(test_request.code, == ,
        RADIO_REQ_SWITCH_WAITING_OR_HOLDING_AND_ACTIVE);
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
    g_test_add_func("/ims_call/remote_hold", test_remote_hold);
    g_test_add_func("/ims_call/remote_hold_big_id", test_remote_hold_big_id);
    g_test_add_func("/ims_call/direction", test_direction);
    g_test_add_func("/ims_call/iwlan", test_iwlan);
    g_test_add_func("/ims_call/states", test_states);
    g_test_add_func("/ims_call/disconnect", test_disconnect);
    g_test_add_func("/ims_call/dial_ends_before_ringing",
        test_dial_ends_before_ringing);
    g_test_add_func("/ims_call/conference_host_id", test_conference_host_id);
    g_test_add_func("/ims_call/dial_moved_to_cs", test_dial_moved_to_cs);
    g_test_add_func("/ims_call/dial_rings", test_dial_rings);
    g_test_add_func("/ims_call/dial_hangup_before_ringing",
        test_dial_hangup_before_ringing);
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
    g_test_add_func("/ims_call/dial_holds_active", test_dial_holds_active);
    g_test_add_func("/ims_call/dial_held_first", test_dial_held_first);
    g_test_add_func("/ims_call/dial_hold_fails", test_dial_hold_fails);
    g_test_add_func("/ims_call/dial_hold_cancel", test_dial_hold_cancel);
    g_test_add_func("/ims_call/dial_hold_timeout", test_dial_hold_timeout);
    g_test_add_func("/ims_call/conference", test_conference);
    g_test_add_func("/ims_call/hidl_conference", test_hidl_conference);
    g_test_add_func("/ims_call/conference_remove_party",
        test_conference_remove_party);
    g_test_add_func("/ims_call/conference_remove_party_fails",
        test_conference_remove_party_fails);
    g_test_add_func("/ims_call/conference_remove_party_unsent",
        test_conference_remove_party_unsent);
    g_test_add_func("/ims_call/conference_party_leaves",
        test_conference_party_leaves);
    g_test_add_func("/ims_call/conference_party_unknown",
        test_conference_party_unknown);
    g_test_add_func("/ims_call/conference_party_joining",
        test_conference_party_joining);
    g_test_add_func("/ims_call/conference_party_hidden",
        test_conference_party_hidden);
    g_test_add_func("/ims_call/conference_party_hung_up",
        test_conference_party_hung_up);
    g_test_add_func("/ims_call/conference_party_hung_up_alone",
        test_conference_party_hung_up_alone);
    g_test_add_func("/ims_call/conference_party_hung_up_listed",
        test_conference_party_hung_up_listed);
    g_test_add_func("/ims_call/hidl_merge_race", test_hidl_merge_race);
    g_test_add_func("/ims_call/hidl_merge_not_joined",
        test_hidl_merge_not_joined);
    g_test_add_func("/ims_call/hidl_merge_host_ends",
        test_hidl_merge_host_ends);
    g_test_add_func("/ims_call/hidl_merge_id_reused",
        test_hidl_merge_id_reused);
    g_test_add_func("/ims_call/hidl_no_merge", test_hidl_no_merge);
    return g_test_run();
}
