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

#include <ofono/log.h>

#include <radio_client.h>
#include <radio_request.h>
#include <radio_voice_types.h>

#include <gbinder_reader.h>
#include <gbinder_writer.h>

#include <gutil_idlepool.h>
#include <gutil_macros.h>
#include <gutil_misc.h>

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
    guint last_id;
} MtkImsCall;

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
    BinderExtCall* ext;
    BinderExtCallResultFunc complete;
    GDestroyNotify destroy;
    void* user_data;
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
    BinderExtCallInfo* call = NULL;
    BINDER_EXT_CALL_STATE state = mtk_ims_call_msg_type_to_state(msg_type);
    gboolean incoming;

    for (guint i = 0; i < self->calls->len; i++) {
        BinderExtCallInfo* info =
            (BinderExtCallInfo*) g_ptr_array_index(self->calls, i);
        if (info->call_id == call_id) {
            call = info;
            break;
        }
    }
    if (state == BINDER_EXT_CALL_STATE_INVALID) {
        /* Do not report unhandled call states to ofono */
        DBG("Ignoring message type %d for call %u", msg_type, call_id);
        return;
    } else if (state == BINDER_EXT_CALL_STATE_DISCONNECTED && !call) {
        /* Nothing to report for a call nobody has heard of */
        DBG("Ignoring the end of unknown call %u", call_id);
        return;
    }

    if (!call) {
        /* Only an incoming call starts with the setup message */
        incoming = msg_type == CALL_INFO_MSG_TYPE_SETUP;
        call = mtk_ims_call_info_new(call_id, call_mode, incoming, number);
        g_ptr_array_add(self->calls, call);
    }
    call->state = state;

    if (msg_type == CALL_INFO_MSG_TYPE_DISCONNECTED) {
        g_signal_emit(THIS(user_data),
                      mtk_ims_call_signals[SIGNAL_CALL_DISCONNECTED], 0, call_id,
                      BINDER_EXT_CALL_DISCONNECT_UNKNOWN);
        g_ptr_array_remove(self->calls, call);
    }

    g_signal_emit(THIS(user_data),
                  mtk_ims_call_signals[SIGNAL_CALL_STATE_CHANGED], 0);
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
    MtkImsCallResultRequest* result_req = NULL;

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

    /* dial(int32 serial, Dial dialInfo) */
    req = mtk_ims_call_request_new(ext, code, &writer, &result_req,
        complete, destroy, user_data);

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

    if (self->aidl) {
        MtkImsCallResultRequest* result_req;
        GBinderWriter writer;
        RadioRequest* req;

        /* void hangup(in int serial, in int gsmIndex); */
        req = mtk_ims_call_request_new(ext, RADIO_VOICE_REQ_HANGUP, &writer,
            &result_req, complete, destroy, user_data);
        gbinder_writer_append_int32(&writer, (gint32)call_id);
        return mtk_ims_call_submit(req, result_req);
    }

    /*
     * No per-call IMS hangup, and hanging up all is only right for a
     * single call. Zero makes the caller hang up this call by id.
     */
    if (self->calls->len == 1) {
        mtk_radio_ext_hangup_all(self->radio_ext, NULL, NULL, NULL);
    }
    return 0;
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
        radio_request_cancel(req->req);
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

    mtk_radio_ext_remove_handler(self->radio_ext, self->call_info_id);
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
