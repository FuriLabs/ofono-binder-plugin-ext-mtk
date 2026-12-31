/*
 *  oFono - Open Source Telephony - binder based adaptation MTK plugin
 *
 *  Copyright (C) 2022 Jolla Ltd.
 *  Copyright (C) 2024 TheKit <thekit@disroot.org>
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License version 2 as
 *  published by the Free Software Foundation.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 *  GNU General Public License for more details.
 */

#include <glib-object.h>

#include "mtk_ims_call.h"
#include "mtk_radio_ext.h"
#include "mtk_radio_ext_types.h"
#include "mtk_util.h"
#include "binder_util.h"

#include <binder_ext_call_impl.h>
#include <binder_ext_ims_impl.h> /* BINDER_EXT_IMS_INTERFACE_VERSION */

#include <ofono/log.h>

#include <radio_client.h>
#include <radio_request.h>
#include <radio_voice_types.h>

#include <gbinder_reader.h>
#include <gbinder_writer.h>

#include <gutil_idlepool.h>
#include <gutil_macros.h>
#include <gutil_misc.h>

/* BINDER_EXT_CALL_FLAG_IWLAN came with IMS interface version 2 */
#define MTK_IMS_CALL_HAVE_IWLAN (BINDER_EXT_IMS_INTERFACE_VERSION >= 2)

/* BinderExtCallSuppSvcNotify.call_id came with call interface version 2 */
#define MTK_IMS_CALL_HAVE_SSN_CALL_ID (BINDER_EXT_CALL_INTERFACE_VERSION >= 2)

/* TS 27.007 +CSSU codes of a call the other party holds and resumes */
#define SSN_MT_CALL_ON_HOLD 2
#define SSN_MT_CALL_RETRIEVED 3

typedef GObjectClass MtkImsCallClass;
typedef struct mtk_ims_call {
    GObject parent;
    GUtilIdlePool* pool;
    MtkRadioExt* radio_ext;
    RadioClient* ims_aosp_client;
    gboolean aidl; /* ims_aosp_client is IRadioVoice/imsSlotN */
    GPtrArray* calls;
    GHashTable* requests; /* id => MtkImsCallResultRequest */
    gulong call_info_id;
    gulong econf_id;
    gulong conf_info_id;
    gulong bearer_id;
    guint last_id;
    guint conf_id; /* the conference host, hidden as MPTY */
    guint32 joining; /* ids +ECONF added, the RIL drops them next */
    guint32 joined; /* ids kept as the conference's parties */
    guint32 dialing; /* ids of dials not listed yet, +ECPI 130 */
    guint32 leaving; /* ids the RIL dropped mid-merge, +ECONF may follow */
    guint32 remote_held; /* ids the other party holds, +ECPI 135 */
    guint leave_timer;
    gint64 merge_until; /* a merge was asked for, it settles by then */
    struct mtk_ims_call_result_request* held_dial; /* waits for the hold */
    guint held_dial_timer;
} MtkImsCall;

/* Call ids are small, a mask is enough */
#define CALL_BIT(id) ((id) < 32 ? (1u << (id)) : 0)

/* MediaTek's call modes of a voice or video conference host */
#define CALL_MODE_IS_CONF_HOST(mode) ((mode) == 22 || (mode) == 23)

/* How long after a merge request a dropped call may still join */
#define MERGE_WINDOW_US ((gint64)10 * G_USEC_PER_SEC)

/* How long a call dropped mid-merge waits for its +ECONF */
#define JOIN_WAIT_MS 1000

/* How long a dial waits for the active call to be listed as held */
#define HOLD_WAIT_MS 5000

static
void
mtk_ims_call_iface_init(
    BinderExtCallInterface* iface);

GType mtk_ims_call_get_type() G_GNUC_INTERNAL;
G_DEFINE_TYPE_WITH_CODE(MtkImsCall, mtk_ims_call, G_TYPE_OBJECT,
G_IMPLEMENT_INTERFACE(BINDER_EXT_TYPE_CALL, mtk_ims_call_iface_init))

#define THIS_TYPE mtk_ims_call_get_type()
#define THIS(obj) G_TYPE_CHECK_INSTANCE_CAST(obj, THIS_TYPE, MtkImsCall)
#define PARENT_CLASS mtk_ims_call_parent_class

#define ID_KEY(id) GUINT_TO_POINTER(id)

typedef struct mtk_ims_call_result_request {
    int ref_count;
    guint id;
    RadioRequest* req; /* not a reference, it owns this structure */
    guint radio_ext_id; /* or an MtkRadioExt request, which owns it */
    guint party_id; /* the conference party a removal is for */
    BinderExtCall* ext;
    BinderExtCallResultFunc complete;
    GDestroyNotify destroy;
    void* user_data;
    char* number; /* a dial that holds the active call first */
    BINDER_EXT_CALL_CLIR clir;
} MtkImsCallResultRequest;

enum mtk_ims_call_signal {
    SIGNAL_CALL_STATE_CHANGED,
    SIGNAL_CALL_DISCONNECTED,
    SIGNAL_CALL_RING,
    SIGNAL_CALL_SUPP_SVC_NOTIFY,
    SIGNAL_COUNT
};

#define SIGNAL_CALL_STATE_CHANGED_NAME    "mtk-ims-call-state-changed"
#define SIGNAL_CALL_DISCONNECTED_NAME     "mtk-ims-call-disconnected"
#define SIGNAL_CALL_RING_NAME             "mtk-ims-call-ring"
#define SIGNAL_CALL_SUPP_SVC_NOTIFY_NAME  "mtk-ims-call-supp-svc-notify"

static guint mtk_ims_call_signals[SIGNAL_COUNT] = { 0 };

static
MtkImsCallResultRequest*
mtk_ims_call_result_request_new(
    BinderExtCall* ext,
    BinderExtCallResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    MtkImsCall* self = THIS(ext);
    MtkImsCallResultRequest* req =
        g_slice_new0(MtkImsCallResultRequest);

    /* The id must be unique: the host cancels by id */
    while (!req->id || g_hash_table_contains(self->requests, ID_KEY(req->id))) {
        req->id = ++self->last_id;
    }
    g_hash_table_insert(self->requests, ID_KEY(req->id), req);

    req->ref_count = 1;
    req->ext = binder_ext_call_ref(ext);
    req->complete = complete;
    req->destroy = destroy;
    req->user_data = user_data;
    return req;
}

static
void
mtk_ims_call_result_request_free(
    MtkImsCallResultRequest* req)
{
    BinderExtCall* ext = req->ext;

    if (req->destroy) {
        req->destroy(req->user_data);
    }
    g_hash_table_remove(THIS(ext)->requests, ID_KEY(req->id));
    g_free(req->number);
    binder_ext_call_unref(ext);
    gutil_slice_free(req);
}

static
gboolean
mtk_ims_call_result_request_unref(
    MtkImsCallResultRequest* req)
{
    if (!--(req->ref_count)) {
        mtk_ims_call_result_request_free(req);
        return TRUE;
    } else {
        return FALSE;
    }
}

static
void
mtk_ims_call_result_request_destroy(
    gpointer req)
{
    mtk_ims_call_result_request_unref(req);
}

static
void
mtk_ims_call_radio_ext_complete(
    MtkRadioExt* radio,
    int result,
    void* user_data)
{
    MtkImsCallResultRequest* result_req = user_data;

    if (result_req->complete) {
        result_req->complete(result_req->ext, result ?
            BINDER_EXT_CALL_RESULT_ERROR : BINDER_EXT_CALL_RESULT_OK,
            result_req->user_data);
    }
}

static
void
mtk_ims_call_radio_request_complete(
    RadioRequest* req,
    RADIO_TX_STATUS status,
    RADIO_RESP resp,
    RADIO_ERROR error,
    const GBinderReader* args,
    gpointer user_data)
{
    MtkImsCallResultRequest* result_req = user_data;

    if (result_req->complete) {
        BINDER_EXT_CALL_RESULT result;

        /* A failed or timed out transaction comes with RADIO_ERROR_NONE */
        if (status != RADIO_TX_STATUS_OK || error) {
            result = BINDER_EXT_CALL_RESULT_ERROR;
        } else {
            result = BINDER_EXT_CALL_RESULT_OK;
        }
        result_req->complete(result_req->ext, result, result_req->user_data);
    }
}

/* internal use only */
#define BINDER_EXT_CALL_STATE_DISCONNECTED (BINDER_EXT_CALL_STATE_INVALID - 1)

static
BINDER_EXT_CALL_STATE
mtk_ims_call_msg_type_to_state(
    CallInfoMsgType msg_type)
{
    switch (msg_type) {
    case CALL_INFO_MSG_TYPE_SETUP:
        return BINDER_EXT_CALL_STATE_INCOMING;
    case CALL_INFO_MSG_TYPE_ALERT:
        return BINDER_EXT_CALL_STATE_ALERTING;
    case CALL_INFO_MSG_TYPE_CONNECTED:
        return BINDER_EXT_CALL_STATE_ACTIVE;
    case CALL_INFO_MSG_TYPE_HELD:
        return BINDER_EXT_CALL_STATE_HOLDING;
    case CALL_INFO_MSG_TYPE_ACTIVE:
        return BINDER_EXT_CALL_STATE_ACTIVE;
    case CALL_INFO_MSG_TYPE_DISCONNECTED:
        return BINDER_EXT_CALL_STATE_DISCONNECTED;
    case CALL_INFO_MSG_TYPE_REMOTE_HOLD:
        /* Held by the other party, it's still our active call */
        return BINDER_EXT_CALL_STATE_ACTIVE;
    case CALL_INFO_MSG_TYPE_REMOTE_RESUME:
        return BINDER_EXT_CALL_STATE_ACTIVE;
    default:
        return BINDER_EXT_CALL_STATE_INVALID;
    }
}

static
BinderExtCallInfo*
mtk_ims_call_info_new(
    guint call_id,
    guint call_mode,
    gboolean incoming,
    const char* number)
{
    const gsize number_len = strlen(number);
    const gsize total = G_ALIGN8(sizeof(BinderExtCallInfo)) +
        G_ALIGN8(number_len + 1);
    BinderExtCallInfo* dest = g_malloc0(total);
    char* ptr = ((char*)dest) + G_ALIGN8(sizeof(BinderExtCallInfo));

    dest->call_id = call_id;
    dest->name = NULL;
    dest->state = BINDER_EXT_CALL_STATE_INVALID;
    dest->type = BINDER_EXT_CALL_TYPE_VOICE;
    dest->flags = BINDER_EXT_CALL_FLAG_IMS;
    if (incoming) {
        dest->flags |= BINDER_EXT_CALL_FLAG_INCOMING;
    }

    dest->number = ptr;
    memcpy(ptr, number, number_len);

    return dest;
}

static
BinderExtCallInfo*
mtk_ims_call_find(
    MtkImsCall* self,
    guint call_id)
{
    for (guint i = 0; i < self->calls->len; i++) {
        BinderExtCallInfo* info =
            (BinderExtCallInfo*) g_ptr_array_index(self->calls, i);
        if (info->call_id == call_id) {
            return info;
        }
    }
    return NULL;
}

/* Calls go over the network IMS is registered over */
static
BINDER_EXT_CALL_FLAGS
mtk_ims_call_bearer_flags(
    MtkImsCall* self)
{
#if MTK_IMS_CALL_HAVE_IWLAN
    if (mtk_radio_ext_get_ims_bearer(self->radio_ext) == MTK_IMS_BEARER_WIFI) {
        return BINDER_EXT_CALL_FLAG_IWLAN;
    }
#endif
    return BINDER_EXT_CALL_FLAGS_NONE;
}

static
void
mtk_ims_call_bearer_changed(
    MtkRadioExt* radio,
    void* user_data)
{
#if MTK_IMS_CALL_HAVE_IWLAN
    MtkImsCall* self = THIS(user_data);
    const BINDER_EXT_CALL_FLAGS iwlan = mtk_ims_call_bearer_flags(self);
    gboolean changed = FALSE;

    for (guint i = 0; i < self->calls->len; i++) {
        BinderExtCallInfo* call = g_ptr_array_index(self->calls, i);

        if ((call->flags & BINDER_EXT_CALL_FLAG_IWLAN) != iwlan) {
            call->flags = (call->flags & ~BINDER_EXT_CALL_FLAG_IWLAN) | iwlan;
            changed = TRUE;
        }
    }
    if (changed) {
        g_signal_emit(self, mtk_ims_call_signals[SIGNAL_CALL_STATE_CHANGED],
            0);
    }
#endif
}

/* Reports the call as gone and frees it */
static
void
mtk_ims_call_drop(
    MtkImsCall* self,
    BinderExtCallInfo* call)
{
    g_signal_emit(self, mtk_ims_call_signals[SIGNAL_CALL_DISCONNECTED], 0,
        call->call_id, BINDER_EXT_CALL_DISCONNECT_UNKNOWN);
    g_ptr_array_remove(self->calls, call);
}

/* The calls the RIL dropped didn't join after all, report them gone */
static
void
mtk_ims_call_flush_leaving(
    MtkImsCall* self)
{
    gboolean dropped = FALSE;

    if (self->leave_timer) {
        g_source_remove(self->leave_timer);
        self->leave_timer = 0;
    }
    for (guint i = self->calls->len; i > 0; i--) {
        BinderExtCallInfo* call = g_ptr_array_index(self->calls, i - 1);

        if (self->leaving & CALL_BIT(call->call_id)) {
            mtk_ims_call_drop(self, call);
            dropped = TRUE;
        }
    }
    self->leaving = 0;
    if (dropped) {
        g_signal_emit(self, mtk_ims_call_signals[SIGNAL_CALL_STATE_CHANGED],
            0);
    }
}

static
gboolean
mtk_ims_call_leave_timeout(
    gpointer user_data)
{
    MtkImsCall* self = THIS(user_data);

    self->leave_timer = 0;
    mtk_ims_call_flush_leaving(self);
    return G_SOURCE_REMOVE;
}

/* The conference's parties follow its host, and end with it */
static
void
mtk_ims_call_update_joined(
    MtkImsCall* self,
    BINDER_EXT_CALL_STATE state)
{
    for (guint i = self->calls->len; i > 0; i--) {
        BinderExtCallInfo* call = g_ptr_array_index(self->calls, i - 1);

        if (self->joined & CALL_BIT(call->call_id)) {
            if (state == BINDER_EXT_CALL_STATE_DISCONNECTED) {
                mtk_ims_call_drop(self, call);
            } else {
                call->state = state;
            }
        }
    }
    if (state == BINDER_EXT_CALL_STATE_DISCONNECTED) {
        self->conf_id = 0;
        self->joining = self->joined = 0;
    }
}

static
void
mtk_ims_call_handle_econf(
    MtkRadioExt* radio,
    guint conf_id,
    guint call_id,
    gboolean added,
    void* user_data)
{
    MtkImsCall* self = THIS(user_data);
    const guint32 bit = CALL_BIT(call_id);

    if (added) {
        self->conf_id = conf_id;
        if (self->leaving & bit) {
            /* The RIL dropped it first, it was joining all along */
            BinderExtCallInfo* call = mtk_ims_call_find(self, call_id);
            const BinderExtCallInfo* host = mtk_ims_call_find(self, conf_id);

            self->leaving &= ~bit;
            self->joined |= bit;
            if (call) {
                call->state = host ? host->state :
                    BINDER_EXT_CALL_STATE_ACTIVE;
                g_signal_emit(self,
                    mtk_ims_call_signals[SIGNAL_CALL_STATE_CHANGED], 0);
            }
        } else {
            self->joining |= bit;
        }
    } else {
        self->joining &= ~bit;
        if (self->joined & bit) {
            BinderExtCallInfo* call = mtk_ims_call_find(self, call_id);

            self->joined &= ~bit;
            if (call) {
                mtk_ims_call_drop(self, call);
                g_signal_emit(self,
                    mtk_ims_call_signals[SIGNAL_CALL_STATE_CHANGED], 0);
            }
        }
    }
}

/* Is the call one of the listed parties? */
static
gboolean
mtk_ims_call_conf_listed(
    const BinderExtCallInfo* call,
    const char* const* parties)
{
    for (const char* const* p = parties; p && *p; p++) {
        if (mtk_util_conf_party_is(*p, call->number)) {
            return TRUE;
        }
    }
    return FALSE;
}

/*
 * A party that hangs up gets no +ECONF, the conference server only says
 * who is still in it. Drop the parties it says have left, and those it
 * no longer lists, but only when every party listed is one of ours: a
 * list we can't place says nothing about who's missing. An MT6877's
 * lists name the host itself too, they have to say who left.
 */
static
void
mtk_ims_call_handle_conf_info(
    MtkRadioExt* radio,
    const char* const* parties,
    const char* const* gone,
    void* user_data)
{
    MtkImsCall* self = THIS(user_data);
    guint32 present = 0;
    gboolean dropped = FALSE;

    for (guint i = self->calls->len; i > 0; i--) {
        BinderExtCallInfo* call = g_ptr_array_index(self->calls, i - 1);
        const guint32 bit = CALL_BIT(call->call_id);

        if ((self->joined & bit) && mtk_ims_call_conf_listed(call, gone) &&
            !mtk_ims_call_conf_listed(call, parties)) {
            DBG("conference party %u hung up", call->call_id);
            self->joined &= ~bit;
            mtk_ims_call_drop(self, call);
            dropped = TRUE;
        }
    }
    if (dropped) {
        g_signal_emit(self, mtk_ims_call_signals[SIGNAL_CALL_STATE_CHANGED],
            0);
        dropped = FALSE;
    }

    if (!self->joined || !parties || !parties[0]) {
        /* Nobody listed: the host's own end clears the parties */
        return;
    }
    for (const char* const* p = parties; *p; p++) {
        guint32 found = 0;

        for (guint i = 0; i < self->calls->len && !found; i++) {
            const BinderExtCallInfo* call = g_ptr_array_index(self->calls, i);
            const guint32 bit = CALL_BIT(call->call_id);

            if ((self->joined & bit) &&
                mtk_util_conf_party_is(*p, call->number)) {
                found = bit;
            }
        }
        if (!found) {
            DBG("conference party %s isn't one of ours", *p);
            return;
        }
        present |= found;
    }
    for (guint i = self->calls->len; i > 0; i--) {
        BinderExtCallInfo* call = g_ptr_array_index(self->calls, i - 1);
        const guint32 bit = CALL_BIT(call->call_id);

        if ((self->joined & bit) && !(present & bit) &&
            mtk_util_conf_number_known(call->number)) {
            DBG("conference party %u left", call->call_id);
            self->joined &= ~bit;
            mtk_ims_call_drop(self, call);
            dropped = TRUE;
        }
    }
    if (dropped) {
        g_signal_emit(self, mtk_ims_call_signals[SIGNAL_CALL_STATE_CHANGED],
            0);
    }
}

/*
 * The other party held (+ECPI 135) or resumed (+ECPI 136) a call: tell
 * the plugin, which hands it to oFono as the call's RemoteHeld. Only a
 * change goes out, the RIL may repeat itself.
 */
static
void
mtk_ims_call_remote_hold(
    MtkImsCall* self,
    const BinderExtCallInfo* call,
    gboolean held)
{
    const guint32 bit = CALL_BIT(call->call_id);
    BinderExtCallSuppSvcNotify ssn;

    if (bit) {
        if (!(self->remote_held & bit) == !held) {
            return;
        }
        if (held) {
            self->remote_held |= bit;
        } else {
            self->remote_held &= ~bit;
        }
    }

    memset(&ssn, 0, sizeof(ssn));
    ssn.mt = TRUE;
    ssn.code = held ? SSN_MT_CALL_ON_HOLD : SSN_MT_CALL_RETRIEVED;
    ssn.index = 0; /* No closed user group */
    /* The list carries no TOA, the number says it */
    ssn.type = (call->number && call->number[0] == '+') ?
        BINDER_EXT_TOA_INTERNATIONAL : BINDER_EXT_TOA_LOCAL;
    ssn.number = call->number;
#if MTK_IMS_CALL_HAVE_SSN_CALL_ID
    /* The +ECPI call id is the call's id in the list */
    ssn.call_id = call->call_id;
#endif
    g_signal_emit(self, mtk_ims_call_signals[SIGNAL_CALL_SUPP_SVC_NOTIFY], 0,
        &ssn);
}

static
void
mtk_ims_call_handle_call_info(
    MtkRadioExt* radio,
    guint call_id,
    CallInfoMsgType msg_type,
    guint call_mode,
    const char* number,
    void* user_data)
{
    MtkImsCall* self = THIS(user_data);
    const guint32 bit = CALL_BIT(call_id);
    BinderExtCallInfo* call;
    BINDER_EXT_CALL_STATE state = mtk_ims_call_msg_type_to_state(msg_type);
    gboolean incoming;
    gboolean listed;

    if (msg_type == CALL_INFO_MSG_TYPE_MO_CALL_ID_ASSIGN) {
        /*
         * A dial got its id. It isn't listed yet: the modem may still
         * move it to CS, where IRadio lists it and this list must not
         * shadow it. Only an end before it's listed is ours to report.
         */
        self->dialing |= bit;
        return;
    }
    if (state == BINDER_EXT_CALL_STATE_INVALID) {
        /* Do not report unhandled call states to ofono */
        DBG("Ignoring message type %d for call %u", msg_type, call_id);
        return;
    }

    call = mtk_ims_call_find(self, call_id);
    if (call && ((self->joined | self->leaving) & bit)) {
        /* The RIL gave the id of a party to a new call */
        self->joined &= ~bit;
        self->leaving &= ~bit;
        mtk_ims_call_drop(self, call);
        call = NULL;
    }
    listed = (call != NULL);
    if (!call && state == BINDER_EXT_CALL_STATE_DISCONNECTED) {
        if (self->dialing & bit) {
            /*
             * A dial that ended unanswered: oFono's core holds it as
             * dialing, show it to the plugin only to end it.
             */
            self->dialing &= ~bit;
            call = mtk_ims_call_info_new(call_id, call_mode, FALSE,
                number);
            call->flags |= mtk_ims_call_bearer_flags(self);
            call->state = BINDER_EXT_CALL_STATE_DIALING;
            g_ptr_array_add(self->calls, call);
            g_signal_emit(self,
                mtk_ims_call_signals[SIGNAL_CALL_STATE_CHANGED], 0);
            mtk_ims_call_drop(self, call);
            g_signal_emit(self,
                mtk_ims_call_signals[SIGNAL_CALL_STATE_CHANGED], 0);
        } else {
            /* Nothing to report for a call nobody has heard of */
            DBG("Ignoring the end of unknown call %u", call_id);
        }
        return;
    }
    if (!call) {
        self->dialing &= ~bit;
        /* A new call with an old id: nobody holds it yet */
        self->remote_held &= ~bit;
        /* Only an incoming call starts with the setup message */
        incoming = msg_type == CALL_INFO_MSG_TYPE_SETUP;
        call = mtk_ims_call_info_new(call_id, call_mode, incoming, number);
        call->flags |= mtk_ims_call_bearer_flags(self);
        g_ptr_array_add(self->calls, call);
    }
    if (CALL_MODE_IS_CONF_HOST(call_mode)) {
        /* The plugin doesn't show it, its parties stand for it */
        call->flags |= BINDER_EXT_CALL_FLAG_MPTY;
    }

    if (state == BINDER_EXT_CALL_STATE_DISCONNECTED &&
        (self->joining & bit)) {
        /* It joined the conference, keep it as a party */
        const BinderExtCallInfo* host = mtk_ims_call_find(self,
            self->conf_id);

        self->joining &= ~bit;
        self->joined |= bit;
        call->state = host ? host->state : BINDER_EXT_CALL_STATE_ACTIVE;
        g_signal_emit(self, mtk_ims_call_signals[SIGNAL_CALL_STATE_CHANGED],
            0);
        return;
    }

    if (state == BINDER_EXT_CALL_STATE_DISCONNECTED && bit &&
        !(call->flags & BINDER_EXT_CALL_FLAG_MPTY) &&
        g_get_monotonic_time() < self->merge_until) {
        /*
         * Mid-merge some RILs (the MT6877's) drop a call before +ECONF
         * says it joined. Hold its end back a moment.
         */
        self->leaving |= bit;
        if (!self->leave_timer) {
            self->leave_timer = g_timeout_add(JOIN_WAIT_MS,
                mtk_ims_call_leave_timeout, self);
        }
        return;
    }

    call->state = state;
    if (call_id == self->conf_id) {
        mtk_ims_call_update_joined(self, state);
    }
    if (state == BINDER_EXT_CALL_STATE_DISCONNECTED &&
        (call->flags & BINDER_EXT_CALL_FLAG_MPTY)) {
        /* A host that ends before any +ECONF takes the waiting calls */
        mtk_ims_call_flush_leaving(self);
    }

    if (msg_type == CALL_INFO_MSG_TYPE_DISCONNECTED) {
        g_signal_emit(THIS(user_data),
                      mtk_ims_call_signals[SIGNAL_CALL_DISCONNECTED], 0, call_id,
                      BINDER_EXT_CALL_DISCONNECT_UNKNOWN);
        g_ptr_array_remove(self->calls, call);
    }

    g_signal_emit(THIS(user_data),
                  mtk_ims_call_signals[SIGNAL_CALL_STATE_CHANGED], 0);

    /* Only for a call the plugin knows, it's listed by now */
    if (listed && (msg_type == CALL_INFO_MSG_TYPE_REMOTE_HOLD ||
        msg_type == CALL_INFO_MSG_TYPE_REMOTE_RESUME)) {
        mtk_ims_call_remote_hold(self, call,
            msg_type == CALL_INFO_MSG_TYPE_REMOTE_HOLD);
    }
}

/*==========================================================================*
 * BinderExtCallInterface
 *==========================================================================*/

static
const BinderExtCallInfo* const*
mtk_ims_call_get_calls(
    BinderExtCall* ext)
{
    static const BinderExtCallInfo* none = NULL;
    MtkImsCall* self = THIS(ext);

    return self->calls->len ? (const BinderExtCallInfo**)self->calls->pdata : &none;
}

/*
 * Submits req, which carries result_req as its user data. Returns the id
 * the host knows it by, or 0 after a failure, when the caller cleans up.
 */
static
guint
mtk_ims_call_submit(
    RadioRequest* req,
    MtkImsCallResultRequest* result_req)
{
    result_req->req = req;
    if (radio_request_submit(req)) {
        const guint id = result_req->id;

        /* The client holds the request until it has completed */
        radio_request_unref(req);
        return id;
    } else {
        /* The caller cleans up after a failure, don't do it twice */
        result_req->destroy = NULL;

        /* This also drops the reference to result_req */
        radio_request_unref(req);
        return 0;
    }
}

/* A request on the AOSP client, the serial is written, arguments follow */
static
RadioRequest*
mtk_ims_call_request_new(
    BinderExtCall* ext,
    guint32 code,
    GBinderWriter* writer,
    MtkImsCallResultRequest** result_req,
    BinderExtCallResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    MtkImsCall* self = THIS(ext);

    *result_req = mtk_ims_call_result_request_new(ext, complete, destroy,
        user_data);
    return radio_request_new(self->ims_aosp_client, code, writer,
        mtk_ims_call_radio_request_complete,
        mtk_ims_call_result_request_destroy, *result_req);
}

/* Over AIDL, a request that has nothing but the serial */
static
guint
mtk_ims_call_simple(
    BinderExtCall* ext,
    guint32 code,
    BinderExtCallResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    MtkImsCallResultRequest* result_req;
    GBinderWriter writer;
    RadioRequest* req = mtk_ims_call_request_new(ext, code, &writer,
        &result_req, complete, destroy, user_data);

    return mtk_ims_call_submit(req, result_req);
}

/* The dial request, result_req's reference goes to it */
static
RadioRequest*
mtk_ims_call_dial_request_new(
    MtkImsCall* self,
    const char* number,
    BINDER_EXT_CALL_CLIR clir,
    MtkImsCallResultRequest* result_req)
{
    const RADIO_AIDL_INTERFACE iface_aidl =
        radio_client_aidl_interface(self->ims_aosp_client);
    const guint32 code = (iface_aidl == RADIO_VOICE_INTERFACE) ?
        RADIO_VOICE_REQ_DIAL : RADIO_REQ_DIAL;

    /* Mostly duplicated from ofono-binder-plugin's binder_voicecall_dial */
    // TODO: can we call back into ofono-binder-plugin with imsAospSlot instead?
    GBinderParent parent;
    RadioDial* dialInfo;
    gsize initial_size;
    GBinderWriter writer;
    RadioRequest* req;

    /* dial(int32 serial, Dial dialInfo) */
    req = radio_request_new(self->ims_aosp_client, code, &writer,
        mtk_ims_call_radio_request_complete,
        mtk_ims_call_result_request_destroy, result_req);

    if (iface_aidl == RADIO_AIDL_INTERFACE_NONE) {
        /* HIDL: write RadioDial struct with hidl strings */
        dialInfo = gbinder_writer_new0(&writer, RadioDial);
        dialInfo->clir = (RADIO_CLIR)clir;
        binder_copy_hidl_string(&writer, &dialInfo->address, number);

        /* Write the parent structure */
        parent.index = gbinder_writer_append_buffer_object(&writer, dialInfo,
            sizeof(*dialInfo));

        /* Write the string data */
        binder_append_hidl_string_data(&writer, dialInfo, address,
            parent.index);

        /* UUS information is empty but we still need to write a buffer */
        parent.offset = G_STRUCT_OFFSET(RadioDial, uusInfo.data.ptr);
        gbinder_writer_append_buffer_object_with_parent(&writer, NULL, 0, &parent);
    } else {
        /* AIDL: write Dial parcelable, from binder_voicecall.c */
        gbinder_writer_append_int32(&writer, 1); /* non-null parcelable */
        initial_size = gbinder_writer_bytes_written(&writer);
        gbinder_writer_append_int32(&writer, -1); /* size placeholder */
        gbinder_writer_append_string16(&writer, number);
        gbinder_writer_append_int32(&writer, (gint32)clir);
        gbinder_writer_append_int32(&writer, 0); /* UUS info array size */
        gbinder_writer_overwrite_int32(&writer, initial_size,
            (gint32)(gbinder_writer_bytes_written(&writer) - initial_size));
    }
    return req;
}

static
gboolean
mtk_ims_call_have_state(
    MtkImsCall* self,
    BINDER_EXT_CALL_STATE state)
{
    for (guint i = 0; i < self->calls->len; i++) {
        const BinderExtCallInfo* call = g_ptr_array_index(self->calls, i);

        if (call->state == state) {
            return TRUE;
        }
    }
    return FALSE;
}

static
gboolean
mtk_ims_call_have_active(
    MtkImsCall* self)
{
    return mtk_ims_call_have_state(self, BINDER_EXT_CALL_STATE_ACTIVE);
}

/* Ends the dial that waited for the hold, without dialing */
static
void
mtk_ims_call_held_dial_fail(
    MtkImsCall* self)
{
    MtkImsCallResultRequest* result_req = self->held_dial;

    self->held_dial = NULL;
    if (self->held_dial_timer) {
        g_source_remove(self->held_dial_timer);
        self->held_dial_timer = 0;
    }
    if (result_req->complete) {
        result_req->complete(result_req->ext, BINDER_EXT_CALL_RESULT_ERROR,
            result_req->user_data);
    }
    mtk_ims_call_result_request_unref(result_req);
}

/* Dials once the hold is answered and no call is listed active */
static
void
mtk_ims_call_held_dial_check(
    MtkImsCall* self)
{
    MtkImsCallResultRequest* result_req = self->held_dial;

    if (result_req && !mtk_ims_call_have_active(self)) {
        RadioRequest* req;

        self->held_dial = NULL;
        if (self->held_dial_timer) {
            g_source_remove(self->held_dial_timer);
            self->held_dial_timer = 0;
        }
        DBG("The active call is held, dialing");
        req = mtk_ims_call_dial_request_new(self, result_req->number,
            result_req->clir, result_req);
        result_req->req = req;
        if (radio_request_submit(req)) {
            /* The client holds the request until it has completed */
            radio_request_unref(req);
        } else {
            BinderExtCallResultFunc complete = result_req->complete;

            result_req->req = NULL;
            result_req->complete = NULL;
            if (complete) {
                complete(result_req->ext, BINDER_EXT_CALL_RESULT_ERROR,
                    result_req->user_data);
            }
            /* This drops the reference to result_req */
            radio_request_unref(req);
        }
    }
}

static
gboolean
mtk_ims_call_held_dial_timeout(
    gpointer user_data)
{
    MtkImsCall* self = THIS(user_data);

    ofono_warn("The active call wasn't held, not dialing");
    self->held_dial_timer = 0;
    mtk_ims_call_held_dial_fail(self);
    return G_SOURCE_REMOVE;
}

static
void
mtk_ims_call_held_dial_changed(
    MtkImsCall* self,
    void* user_data)
{
    mtk_ims_call_held_dial_check(self);
}

static
void
mtk_ims_call_hold_complete(
    RadioRequest* req,
    RADIO_TX_STATUS status,
    RADIO_RESP resp,
    RADIO_ERROR error,
    const GBinderReader* args,
    gpointer user_data)
{
    MtkImsCallResultRequest* result_req = user_data;
    MtkImsCall* self = THIS(result_req->ext);

    /* This request goes away, cancel finds the dial as held_dial */
    result_req->req = NULL;
    if (status != RADIO_TX_STATUS_OK || error) {
        ofono_warn("Couldn't hold the active call, not dialing");
        if (result_req->complete) {
            result_req->complete(result_req->ext,
                BINDER_EXT_CALL_RESULT_ERROR, result_req->user_data);
        }
    } else {
        /* Android dials once the call is listed held (+ECPI 131) */
        result_req->ref_count++;
        self->held_dial = result_req;
        self->held_dial_timer = g_timeout_add(HOLD_WAIT_MS,
            mtk_ims_call_held_dial_timeout, self);
        mtk_ims_call_held_dial_check(self);
    }
}

static
guint
mtk_ims_call_dial(
    BinderExtCall* ext,
    const char* number,
    BINDER_EXT_TOA toa,
    BINDER_EXT_CALL_CLIR clir,
    BINDER_EXT_CALL_DIAL_FLAGS flags,
    BinderExtCallResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    MtkImsCall* self = THIS(ext);
    MtkImsCallResultRequest* result_req;
    RadioRequest* req;

    if (!self->ims_aosp_client) {
        /* Zero tells the caller it failed, and the caller cleans up */
        DBG("No AOSP IRadio imsSlot client available, can't place dial request");
        return 0;
    }

    /*
     * No emergencyDial here: zero hands it back to the plugin, which
     * dials it without the extension.
     */
    if (self->aidl && mtk_util_is_emergency_number(number)) {
        DBG("%s is an emergency number, not dialing it over IMS", number);
        return 0;
    }

    result_req = mtk_ims_call_result_request_new(ext, complete, destroy,
        user_data);
    if (mtk_ims_call_have_active(self) &&
        !mtk_ims_call_have_state(self, BINDER_EXT_CALL_STATE_INCOMING)) {
        /*
         * The modem doesn't hold the active call for a dial, oFono's
         * core expects it to. Hold it first, as Android does. Not with
         * a call ringing: the switch would answer it.
         */
        const guint32 code = self->aidl ?
            RADIO_VOICE_REQ_SWITCH_WAITING_OR_HOLDING_AND_ACTIVE :
            RADIO_REQ_SWITCH_WAITING_OR_HOLDING_AND_ACTIVE;

        DBG("Holding the active call before dialing");
        result_req->number = g_strdup(number);
        result_req->clir = clir;
        req = radio_request_new(self->ims_aosp_client, code, NULL,
            mtk_ims_call_hold_complete, mtk_ims_call_result_request_destroy,
            result_req);
    } else {
        req = mtk_ims_call_dial_request_new(self, number, clir, result_req);
    }
    return mtk_ims_call_submit(req, result_req);
}

static
guint
mtk_ims_call_answer(
    BinderExtCall* ext,
    BINDER_EXT_CALL_ANSWER_FLAGS flags,
    BinderExtCallResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    if (THIS(ext)->aidl) {
        /* void acceptCall(in int serial); */
        return mtk_ims_call_simple(ext, RADIO_VOICE_REQ_ACCEPT_CALL,
            complete, destroy, user_data);
    }
    /* Zero, and the plugin answers on its own IRadio */
    return 0;
}

static
guint
mtk_ims_call_swap(
    BinderExtCall* ext,
    BINDER_EXT_CALL_SWAP_FLAGS swap_flags,
    BINDER_EXT_CALL_ANSWER_FLAGS answer_flags,
    BinderExtCallResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    if (THIS(ext)->aidl) {
        /*
         * 3GPP TS 22.030 CHLD: 2 holds the active call and takes the other,
         * 1 hangs up the active call and takes the other.
         */
        return mtk_ims_call_simple(ext,
            (swap_flags & BINDER_EXT_CALL_SWAP_FLAG_HANGUP) ?
            RADIO_VOICE_REQ_HANGUP_FOREGROUND_RESUME_BACKGROUND :
            RADIO_VOICE_REQ_SWITCH_WAITING_OR_HOLDING_AND_ACTIVE,
            complete, destroy, user_data);
    }
    return 0;
}

/*
 * Hangs call_id up with result_req, which gets a reference for it.
 * FALSE if that can't be done here, and the caller hangs it up by id.
 */
static
gboolean
mtk_ims_call_hangup_submit(
    MtkImsCall* self,
    MtkImsCallResultRequest* result_req,
    guint call_id)
{
    if (self->aidl) {
        const guint32 code = RADIO_VOICE_REQ_HANGUP;
        GBinderWriter writer;
        RadioRequest* req;

        /* void hangup(in int serial, in int gsmIndex); */
        req = radio_request_new(self->ims_aosp_client, code, &writer,
            mtk_ims_call_radio_request_complete,
            mtk_ims_call_result_request_destroy, result_req);
        gbinder_writer_append_int32(&writer, (gint32)call_id);
        result_req->ref_count++;
        result_req->req = req;
        if (radio_request_submit(req)) {
            /* The client holds the request until it has completed */
            radio_request_unref(req);
            return TRUE;
        }
        /* This drops the reference it had */
        result_req->req = NULL;
        radio_request_unref(req);
        return FALSE;
    }

    /*
     * No per-call IMS hangup, and hanging up all is only right for a
     * single call or the conference, or a dial not listed yet when
     * there's nothing else. Zero makes the caller hang up this call by
     * id; not after hanging up all, as that second hangup finds the
     * call gone and fails the whole request.
     */
    if ((self->calls->len == 1 && mtk_ims_call_find(self, call_id)) ||
        (self->conf_id && self->calls->len ==
        1 + (guint)__builtin_popcount(self->joined)) ||
        (!self->calls->len && (self->dialing & CALL_BIT(call_id)))) {
        result_req->ref_count++;
        result_req->radio_ext_id = mtk_radio_ext_hangup_all(self->radio_ext,
            mtk_ims_call_radio_ext_complete,
            mtk_ims_call_result_request_destroy, result_req);
        if (result_req->radio_ext_id) {
            return TRUE;
        }
        /* Not sent, and nothing was destroyed */
        result_req->ref_count--;
    }
    return FALSE;
}

/* A party the server kept still has to go: end the conference, as before */
static
void
mtk_ims_call_remove_party_complete(
    MtkRadioExt* radio,
    int result,
    void* user_data)
{
    MtkImsCallResultRequest* result_req = user_data;
    MtkImsCall* self = THIS(result_req->ext);

    result_req->radio_ext_id = 0;
    if (result && self->conf_id &&
        (self->joined & CALL_BIT(result_req->party_id))) {
        DBG("conference %u kept party %u, ending it", self->conf_id,
            result_req->party_id);
        if (mtk_ims_call_hangup_submit(self, result_req, self->conf_id)) {
            /* That hangup's answer is this request's */
            return;
        }
    }
    mtk_ims_call_radio_ext_complete(radio, result, user_data);
}

/*
 * Takes one party out of a conference that keeps others, as ImsService
 * does, by the number the party has. Zero if the request can't be sent.
 */
static
guint
mtk_ims_call_remove_party(
    BinderExtCall* ext,
    guint call_id,
    BinderExtCallResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    MtkImsCall* self = THIS(ext);
    const BinderExtCallInfo* call = mtk_ims_call_find(self, call_id);
    MtkImsCallResultRequest* result_req;

    if (!call || !mtk_util_conf_number_known(call->number) ||
        __builtin_popcount(self->joined) < 2) {
        /* Nobody to name, or the last party: the conference ends */
        return 0;
    }
    result_req = mtk_ims_call_result_request_new(ext, complete, destroy,
        user_data);
    result_req->party_id = call_id;
    result_req->radio_ext_id =
        mtk_radio_ext_remove_conference_member(self->radio_ext,
            self->conf_id, call->number, call_id,
            mtk_ims_call_remove_party_complete,
            mtk_ims_call_result_request_destroy, result_req);
    if (result_req->radio_ext_id) {
        return result_req->id;
    }
    /* The caller cleans up after a failure, don't do it twice */
    result_req->destroy = NULL;
    mtk_ims_call_result_request_unref(result_req);
    return 0;
}

static
guint
mtk_ims_call_hangup(
    BinderExtCall* ext,
    guint call_id,
    BINDER_EXT_CALL_HANGUP_REASON reason,
    BINDER_EXT_CALL_HANGUP_FLAGS flags,
    BinderExtCallResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    MtkImsCall* self = THIS(ext);
    MtkImsCallResultRequest* result_req;
    guint id;

    if (self->conf_id && (self->joined & CALL_BIT(call_id))) {
        id = mtk_ims_call_remove_party(ext, call_id, complete, destroy,
            user_data);
        if (id) {
            return id;
        }
        /* A party has no call of its own, end the conference */
        call_id = self->conf_id;
    }

    result_req = mtk_ims_call_result_request_new(ext, complete, destroy,
        user_data);
    id = result_req->id;
    if (!mtk_ims_call_hangup_submit(self, result_req, call_id)) {
        /* The caller cleans up after a failure, don't do it twice */
        result_req->destroy = NULL;
        id = 0;
    }
    mtk_ims_call_result_request_unref(result_req);
    return id;
}

static
guint
mtk_ims_call_conference(
    BinderExtCall* ext,
    BINDER_EXT_CALL_CONFERENCE_FLAGS flags,
    BinderExtCallResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    /* Over HIDL the plugin sends it, the RIL still drops calls on it */
    THIS(ext)->merge_until = g_get_monotonic_time() + MERGE_WINDOW_US;
    if (THIS(ext)->aidl) {
        /* void conference(in int serial); */
        return mtk_ims_call_simple(ext, RADIO_VOICE_REQ_CONFERENCE,
            complete, destroy, user_data);
    }
    return 0;
}

static
guint
mtk_ims_call_send_dtmf(
    BinderExtCall* ext,
    const char* tones,
    BinderExtCallResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    if (THIS(ext)->aidl && tones && tones[0]) {
        MtkImsCallResultRequest* result_req;
        GBinderWriter writer;
        RadioRequest* req;

        /* void sendDtmf(in int serial, in String s); */
        req = mtk_ims_call_request_new(ext, RADIO_VOICE_REQ_SEND_DTMF,
            &writer, &result_req, complete, destroy, user_data);
        gbinder_writer_append_string16(&writer, tones);
        return mtk_ims_call_submit(req, result_req);
    }
    return 0;
}

static
void
mtk_ims_call_cancel(
    BinderExtCall* ext,
    guint id)
{
    MtkImsCall* self = THIS(ext);
    MtkImsCallResultRequest* req = g_hash_table_lookup(self->requests,
        ID_KEY(id));

    if (req) {
        /* This may free req */
        req->complete = NULL;
        if (req == self->held_dial) {
            mtk_ims_call_held_dial_fail(self);
        } else if (req->req) {
            radio_request_cancel(req->req);
        } else {
            mtk_radio_ext_cancel(self->radio_ext, req->radio_ext_id);
        }
    }
}

static
gulong
mtk_ims_call_add_calls_changed_handler(
    BinderExtCall* ext,
    BinderExtCallFunc cb,
    void* user_data)
{
    return G_LIKELY(cb) ? g_signal_connect(THIS(ext),
        SIGNAL_CALL_STATE_CHANGED_NAME, G_CALLBACK(cb), user_data) : 0;
}

static
gulong
mtk_ims_call_add_disconnect_handler(
    BinderExtCall* ext,
    BinderExtCallDisconnectFunc cb,
    void* user_data)
{
    return G_LIKELY(cb) ? g_signal_connect(THIS(ext),
        SIGNAL_CALL_DISCONNECTED_NAME, G_CALLBACK(cb), user_data) : 0;
}

static
gulong
mtk_ims_call_add_ring_handler(
    BinderExtCall* ext,
    BinderExtCallFunc cb,
    void* user_data)
{
    return G_LIKELY(cb) ? g_signal_connect(THIS(ext),
        SIGNAL_CALL_RING_NAME, G_CALLBACK(cb), user_data) : 0;
}

static
gulong
mtk_ims_call_add_ssn_handler(
    BinderExtCall* ext,
    BinderExtCallSuppSvcNotifyFunc cb,
    void* user_data)
{
    return G_LIKELY(cb) ? g_signal_connect(THIS(ext),
        SIGNAL_CALL_SUPP_SVC_NOTIFY_NAME, G_CALLBACK(cb), user_data) : 0;
}

void
mtk_ims_call_iface_init(
    BinderExtCallInterface* iface)
{
    iface->flags |= BINDER_EXT_CALL_INTERFACE_FLAG_IMS_SUPPORT |
        BINDER_EXT_CALL_INTERFACE_FLAG_IMS_REQUIRED;
    iface->version = BINDER_EXT_CALL_INTERFACE_VERSION;
    iface->get_calls = mtk_ims_call_get_calls;
    iface->dial = mtk_ims_call_dial;
    iface->answer = mtk_ims_call_answer;
    iface->swap = mtk_ims_call_swap;
    iface->conference = mtk_ims_call_conference;
    iface->send_dtmf = mtk_ims_call_send_dtmf;
    iface->hangup = mtk_ims_call_hangup;
    iface->cancel = mtk_ims_call_cancel;
    iface->add_calls_changed_handler =
        mtk_ims_call_add_calls_changed_handler;
    iface->add_disconnect_handler = mtk_ims_call_add_disconnect_handler;
    iface->add_ring_handler = mtk_ims_call_add_ring_handler;
    iface->add_ssn_handler = mtk_ims_call_add_ssn_handler;
}

/*==========================================================================*
 * API
 *==========================================================================*/

BinderExtCall*
mtk_ims_call_new(
    MtkRadioExt* radio_ext,
    RadioClient* ims_aosp_client)
{
    if (G_LIKELY(radio_ext)) {
        MtkImsCall* self = g_object_new(THIS_TYPE, NULL);

        self->radio_ext = mtk_radio_ext_ref(radio_ext);
        self->ims_aosp_client = radio_client_ref(ims_aosp_client);
        self->aidl = radio_client_aidl_interface(ims_aosp_client) ==
            RADIO_VOICE_INTERFACE;
        /* get_calls() hands out pdata, which has to be NULL terminated */
        self->calls = g_ptr_array_new_null_terminated(0, g_free, TRUE);

        self->call_info_id = mtk_radio_ext_add_call_info_handler(radio_ext,
                mtk_ims_call_handle_call_info, self);
        self->econf_id = mtk_radio_ext_add_econf_handler(radio_ext,
                mtk_ims_call_handle_econf, self);
        self->conf_info_id = mtk_radio_ext_add_conf_info_handler(radio_ext,
                mtk_ims_call_handle_conf_info, self);
        self->bearer_id = mtk_radio_ext_add_ims_bearer_handler(radio_ext,
                mtk_ims_call_bearer_changed, self);
        /* A dial that held the active call waits for it to be listed */
        g_signal_connect(self, SIGNAL_CALL_STATE_CHANGED_NAME,
            G_CALLBACK(mtk_ims_call_held_dial_changed), NULL);

        return BINDER_EXT_CALL(self);
    }
    return NULL;
}

/*==========================================================================*
 * Internals
 *==========================================================================*/

static
void
mtk_ims_call_finalize(
    GObject* object)
{
    MtkImsCall* self = THIS(object);

    if (self->leave_timer) {
        g_source_remove(self->leave_timer);
    }
    mtk_radio_ext_remove_handler(self->radio_ext, self->call_info_id);
    mtk_radio_ext_remove_handler(self->radio_ext, self->econf_id);
    mtk_radio_ext_remove_handler(self->radio_ext, self->conf_info_id);
    mtk_radio_ext_remove_handler(self->radio_ext, self->bearer_id);
    mtk_radio_ext_unref(self->radio_ext);
    radio_client_unref(self->ims_aosp_client);
    gutil_idle_pool_destroy(self->pool);
    g_ptr_array_unref(self->calls);
    g_hash_table_unref(self->requests);
    G_OBJECT_CLASS(PARENT_CLASS)->finalize(object);
}

static
void
mtk_ims_call_init(
    MtkImsCall* self)
{
    self->pool = gutil_idle_pool_new();
    self->requests = g_hash_table_new(g_direct_hash, g_direct_equal);
}

static
void
mtk_ims_call_class_init(
    MtkImsCallClass* klass)
{
    GType type = G_OBJECT_CLASS_TYPE(klass);

    G_OBJECT_CLASS(klass)->finalize = mtk_ims_call_finalize;
    mtk_ims_call_signals[SIGNAL_CALL_STATE_CHANGED] =
        g_signal_new(SIGNAL_CALL_STATE_CHANGED_NAME, type,
            G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
    mtk_ims_call_signals[SIGNAL_CALL_DISCONNECTED] =
        g_signal_new(SIGNAL_CALL_DISCONNECTED_NAME, type,
            G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL, G_TYPE_NONE,
            2, G_TYPE_INT, G_TYPE_INT);
    mtk_ims_call_signals[SIGNAL_CALL_RING] =
        g_signal_new(SIGNAL_CALL_RING_NAME, type, G_SIGNAL_RUN_FIRST, 0,
            NULL, NULL, NULL, G_TYPE_NONE, 0);
    mtk_ims_call_signals[SIGNAL_CALL_SUPP_SVC_NOTIFY] =
        g_signal_new(SIGNAL_CALL_SUPP_SVC_NOTIFY_NAME, type,
            G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL, G_TYPE_NONE,
            1, G_TYPE_POINTER);
}

/*
 * Local Variables:
 * mode: C
 * c-basic-offset: 4
 * indent-tabs-mode: nil
 * End:
 */
