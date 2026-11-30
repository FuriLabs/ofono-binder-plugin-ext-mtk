/*
 *  oFono - Open Source Telephony - binder based adaptation MTK plugin
 *
 *  Copyright (C) 2022 Jolla Ltd.
 *  Copyright (C) 2024 TheKit <thekit@disroot.org>
 *  Copyright (C) 2024 Furi Labs
 *  Copyright (C) 2024 Bardia Moshiri <bardia@furilabs.com>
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

#include <glib-object.h>

#include "mtk_radio_ext.h"
#include "mtk_radio_ext_types.h"
#include "mtk_radio_ext_aidl_types.h"
#include "mtk_radio_ext_code_map.h"
#include "mtk_radio_ext_priv.h"
#include "binder_util.h"
#include "mtk_util.h"
#include "dbus_ext.h"

#include <ofono/log.h>
#include <ofono/misc.h>

#include <gbinder.h>

#include <gutil_idlepool.h>
#include <gutil_log.h>
#include <gutil_macros.h>

#define MTK_RADIO_REQUEST_TIMEOUT_SEC (60)

/*
 * The modem answers sendImsSmsEx only when the network has taken the
 * message or the modem's IMS stack has given up on it, which takes it
 * about 130 s when no SIP answer reaches it (an MT6789 whose firewall
 * dropped them). The answer carries the message reference that status
 * reports quote, so it is worth waiting for. MediaTek's own ImsService
 * has no limit at all.
 */
#define MTK_RADIO_SMS_REQUEST_TIMEOUT_SEC (300)

typedef GObjectClass MtkRadioExtClass;


GType mtk_radio_ext_get_type() G_GNUC_INTERNAL;
G_DEFINE_TYPE(MtkRadioExt, mtk_radio_ext, G_TYPE_OBJECT)

#define THIS_TYPE mtk_radio_ext_get_type()
#define THIS(obj) G_TYPE_CHECK_INSTANCE_CAST(obj, THIS_TYPE, MtkRadioExt)
#define PARENT_CLASS mtk_radio_ext_parent_class
#define KEY(serial) GUINT_TO_POINTER(serial)

enum mtk_radio_ext_signal {
    SIGNAL_IMS_REG_STATUS_CHANGED,
    SIGNAL_IMS_REGISTRATION_INFO_CHANGED,
    SIGNAL_CALL_INFO,
    SIGNAL_ECONF,
    SIGNAL_CONF_INFO,
    SIGNAL_SMS_STATUS_REPORT,
    SIGNAL_NEW_SMS,
    SIGNAL_LOCATION_REQUEST,
    SIGNAL_RSSI_THRESHOLDS,
    SIGNAL_IMS_BEARER_CHANGED,
    SIGNAL_COUNT
};

#define SIGNAL_IMS_REG_STATUS_CHANGED_NAME        "mtk-radio-ext-ims-reg-status-changed"
#define SIGNAL_IMS_REGISTRATION_INFO_CHANGED_NAME "mtk-radio-ext-ims-registration-info-changed"
#define SIGNAL_CALL_INFO_NAME                     "mtk-radio-ext-call-info"
#define SIGNAL_ECONF_NAME                         "mtk-radio-ext-econf"
#define SIGNAL_CONF_INFO_NAME                     "mtk-radio-ext-conf-info"
#define SIGNAL_SMS_STATUS_REPORT_NAME             "mtk-radio-ext-sms-status-report"
#define SIGNAL_NEW_SMS_NAME                       "mtk-radio-ext-new-sms"
#define SIGNAL_LOCATION_REQUEST_NAME              "mtk-radio-ext-location-request"
#define SIGNAL_RSSI_THRESHOLDS_NAME               "mtk-radio-ext-rssi-thresholds"
#define SIGNAL_IMS_BEARER_CHANGED_NAME            "mtk-radio-ext-ims-bearer-changed"

static guint mtk_radio_ext_signals[SIGNAL_COUNT] = { 0 };

typedef struct mtk_radio_ext_request MtkRadioExtRequest;

typedef void (*MtkRadioExtArgWriteFunc)(
    GBinderWriter* args,
    va_list va);

typedef void (*MtkRadioExtRequestHandlerFunc)(
    MtkRadioExtRequest* req,
    const RadioResponseInfo* info,
    const GBinderReader* args);

struct mtk_radio_ext_request {
    guint id;  /* request id */
    gulong tx; /* binder transaction id */
    guint timeout_id;
    gboolean timed_out; /* sent, but nothing came back */
    MtkRadioExt* radio;
    gint32 response_code;
    MTK_AIDL_INTERFACE aidl_iface;
    MtkRadioExtRequestHandlerFunc handle_response;
    void (*fail)(MtkRadioExtRequest* req);
    void (*free)(MtkRadioExtRequest* req);
    GDestroyNotify destroy;
    void* user_data;
};

typedef struct mtk_radio_ext_result_request {
    MtkRadioExtRequest base;
    MtkRadioExtResultFunc complete;
} MtkRadioExtResultRequest;

typedef struct mtk_radio_ext_sms_result_request {
    MtkRadioExtRequest base;
    MtkRadioExtSmsResultFunc complete;
} MtkRadioExtSmsResultRequest;

static GLogModule mtk_radio_ext_binder_log_module = {
    .max_level = GLOG_LEVEL_VERBOSE,
    .level = GLOG_LEVEL_VERBOSE,
    .flags = GLOG_FLAG_HIDE_NAME
};

static GLogModule mtk_radio_ext_binder_dump_module = {
    .parent = &mtk_radio_ext_binder_log_module,
    .max_level = GLOG_LEVEL_VERBOSE,
    .level = GLOG_LEVEL_INHERIT,
    .flags = GLOG_FLAG_HIDE_NAME
};

static
void
mtk_radio_ext_log_notify(
    struct ofono_debug_desc* desc)
{
    mtk_radio_ext_binder_log_module.level = (desc->flags &
        OFONO_DEBUG_FLAG_PRINT) ? GLOG_LEVEL_VERBOSE : GLOG_LEVEL_INHERIT;
}

static
void
mtk_radio_ext_dump_notify(
    struct ofono_debug_desc* desc)
{
    mtk_radio_ext_binder_dump_module.level = (desc->flags &
        OFONO_DEBUG_FLAG_PRINT) ? GLOG_LEVEL_VERBOSE : GLOG_LEVEL_INHERIT;
}

static struct ofono_debug_desc logger_trace OFONO_DEBUG_ATTR = {
    .name = "mtk_binder_trace",
    .flags = OFONO_DEBUG_FLAG_DEFAULT | OFONO_DEBUG_FLAG_HIDE_NAME,
    .notify = mtk_radio_ext_log_notify
};

static struct ofono_debug_desc logger_dump OFONO_DEBUG_ATTR = {
    .name = "mtk_binder_dump",
    .flags = OFONO_DEBUG_FLAG_DEFAULT | OFONO_DEBUG_FLAG_HIDE_NAME,
    .notify = mtk_radio_ext_dump_notify
};

guint
mtk_radio_ext_new_req_id(void)
{
    static guint last_id = 0;
    // start from 1
    return ++last_id;
}

/* Interfaces to probe for, in the order of preference */
static const MtkRadioExtIface* const mtk_radio_ext_ifaces[] = {
    &mtk_radio_ext_iface_aidl,
    &mtk_radio_ext_iface_hidl_3_0,
    &mtk_radio_ext_iface_hidl_2_0,
    &mtk_radio_ext_iface_hidl_1_0
};

inline
gint32
mtk_radio_ext_req_code_for(
    MtkRadioExt* self,
    MTK_RADIO_REQ req_id)
{
    return (self && self->iface && req_id >= 0 && req_id < MTK_RADIO_REQ_COUNT) ? self->iface->req_codes[req_id] : -1;
}

static
inline
gint32
mtk_radio_ext_resp_code_for(
    MtkRadioExt* self,
    IMS_RADIO_RESP resp_id)
{
    return (self && self->iface && resp_id >= 0 && resp_id < IMS_RADIO_RESP_COUNT) ?
        self->iface->resp_codes[resp_id] : -1;
}

inline
gint32
mtk_radio_ext_voice_req_code_for(
    MtkRadioExt* self,
    MTK_RADIO_VOICE_REQ req_id)
{
    return (self && self->iface && req_id >= 0 && req_id < MTK_RADIO_VOICE_REQ_COUNT) ?
        self->iface->voice_req_codes[req_id] : -1;
}

static
inline
gint32
mtk_radio_ext_voice_resp_code_for(
    MtkRadioExt* self,
    MTK_RADIO_VOICE_RESP resp_id)
{
    return (self && self->iface && resp_id >= 0 && resp_id < MTK_RADIO_VOICE_RESP_COUNT) ?
        self->iface->voice_resp_codes[resp_id] : -1;
}

void
mtk_radio_ext_log_req(
    MtkRadioExt* self,
    MTK_AIDL_INTERFACE aidl_iface,
    guint32 code,
    guint32 serial)
{
    static const GLogModule* log = &mtk_radio_ext_binder_log_module;
    const int level = GLOG_LEVEL_INHERIT;
    const char* name;

    if (!gutil_log_enabled(log, level))
        return;

    name = self->iface ? self->iface->req_name(code, aidl_iface) : NULL;

    gutil_log(log, level, "%s< [%08x] %u %s",
        self->slot, serial, code, name ? name : "???");
}

void
mtk_radio_ext_log_resp(
    MtkRadioExt* self,
    MTK_AIDL_INTERFACE aidl_iface,
    guint32 code,
    guint32 serial)
{
    static const GLogModule* log = &mtk_radio_ext_binder_log_module;
    const int level = GLOG_LEVEL_INHERIT;
    const char* name;

    if (!gutil_log_enabled(log, level))
        return;

    name = self->iface ? self->iface->resp_name(code, aidl_iface) : NULL;

    gutil_log(log, level, "%s> [%08x] %u %s",
        self->slot, serial, code, name ? name : "???");
}

static
void
mtk_radio_ext_log_ind(
    MtkRadioExt* self,
    MTK_AIDL_INTERFACE aidl_iface,
    guint32 code)
{
    static const GLogModule* log = &mtk_radio_ext_binder_log_module;
    const int level = GLOG_LEVEL_INHERIT;
    const char* name;

    if (!gutil_log_enabled(log, level))
        return;

    name = self->iface ? self->iface->ind_name(code, aidl_iface) : NULL;

    gutil_log(log, level, "%s > %u %s", self->slot, code,
        name ? name : "???");
}

static
void
mtk_radio_ext_dump_data(
    const GBinderReader* reader)
{
    static const GLogModule* log = &mtk_radio_ext_binder_dump_module;
    const int level = GLOG_LEVEL_INHERIT;
    gsize size;
    const guint8* data;

    if (!gutil_log_enabled(log, level))
        return;

    data = gbinder_reader_get_data(reader, &size);
    gutil_log_dump(log, level, "  ",  data, size);
}

void
mtk_radio_ext_dump_request(
    GBinderLocalRequest* args)
{
    static const GLogModule* log = &mtk_radio_ext_binder_dump_module;
    const int level = GLOG_LEVEL_INHERIT;
    GBinderWriter writer;
    const guint8* data;
    gsize size;

    if (!gutil_log_enabled(log, level))
        return;

    /* Use writer API to fetch the raw data */
    gbinder_local_request_init_writer(args, &writer);
    data = gbinder_writer_get_data(&writer, &size);
    gutil_log_dump(log, level, "  ", data, size);
}

gulong
mtk_radio_ext_call(
    MtkRadioExt* self,
    gint32 code,
    gint32 serial,
    MTK_AIDL_INTERFACE aidl_iface,
    GBinderLocalRequest* req,
    GBinderClientReplyFunc reply,
    GDestroyNotify destroy,
    void* user_data)
{
    GBinderClient* client = self->client;

    if (self->iface_type == MTK_RADIO_IFACE_AIDL &&
        aidl_iface == MTK_AIDL_VOICE && self->voice_client) {
        client = self->voice_client;
    }

    mtk_radio_ext_log_req(self, aidl_iface, code, serial);
    mtk_radio_ext_dump_request(req);

    return gbinder_client_transact(client, code,
        GBINDER_TX_FLAG_ONEWAY, req, reply, destroy, user_data);
}

#define MAYBE_HIDL_STRING(hstr) ((hstr).data.str ? (hstr).data.str : "")

void
mtk_radio_ext_emit_call_info(
    MtkRadioExt* self,
    guint call_id,
    guint msg_type,
    guint call_mode,
    const char* number)
{
    g_signal_emit(self, mtk_radio_ext_signals[SIGNAL_CALL_INFO],
        0, call_id, msg_type, call_mode, number);
}

void
mtk_radio_ext_emit_econf(
    MtkRadioExt* self,
    const char* conf_call_id,
    const char* op,
    const char* result,
    const char* joined_call_id)
{
    guint conf_id, call_id;
    gboolean added;

    DBG("%s: ECONF: conf %s op %s result %s call %s", self->slot,
        conf_call_id, op, result, joined_call_id);
    if (mtk_util_parse_econf(conf_call_id, op, result, joined_call_id,
        &conf_id, &call_id, &added)) {
        g_signal_emit(self, mtk_radio_ext_signals[SIGNAL_ECONF], 0,
            conf_id, call_id, added);
    }
}

void
mtk_radio_ext_emit_conf_info(
    MtkRadioExt* self,
    const char* const* user_addrs,
    const char* const* statuses,
    guint count)
{
    GPtrArray* parties = g_ptr_array_new();
    GPtrArray* gone = g_ptr_array_new();

    for (guint i = 0; i < count; i++) {
        DBG("%s: conference party %u: %s %s", self->slot, i,
            user_addrs[i] ? user_addrs[i] : "", statuses[i] ? statuses[i] : "");
        if (user_addrs[i]) {
            g_ptr_array_add(mtk_util_conf_party_gone(statuses[i]) ?
                gone : parties, (gpointer)user_addrs[i]);
        }
    }
    g_ptr_array_add(parties, NULL);
    g_ptr_array_add(gone, NULL);
    g_signal_emit(self, mtk_radio_ext_signals[SIGNAL_CONF_INFO], 0,
        parties->pdata, gone->pdata);
    g_ptr_array_free(parties, TRUE);
    g_ptr_array_free(gone, TRUE);
}

void
mtk_radio_ext_emit_ims_reg_status(
    MtkRadioExt* self,
    guint report_type)
{
    g_signal_emit(self, mtk_radio_ext_signals[SIGNAL_IMS_REG_STATUS_CHANGED],
        0, report_type);
}

void
mtk_radio_ext_emit_sms_status_report(
    MtkRadioExt* self,
    const void* pdu,
    guint pdu_len)
{
    g_signal_emit(self, mtk_radio_ext_signals[SIGNAL_SMS_STATUS_REPORT],
        0, pdu, pdu_len);
}

void
mtk_radio_ext_emit_new_sms(
    MtkRadioExt* self,
    const void* pdu,
    guint pdu_len)
{
    g_signal_emit(self, mtk_radio_ext_signals[SIGNAL_NEW_SMS], 0,
        pdu, pdu_len);
}

static
const char*
mtk_radio_ext_ims_bearer_name(
    MTK_IMS_BEARER bearer)
{
    switch (bearer) {
    case MTK_IMS_BEARER_CELLULAR:
        return "cellular";
    case MTK_IMS_BEARER_WIFI:
        return "wifi";
    case MTK_IMS_BEARER_UNKNOWN:
        break;
    }
    return "unknown";
}

static
void
mtk_radio_ext_set_ims_bearer(
    MtkRadioExt* self,
    MTK_IMS_BEARER bearer)
{
    if (self->ims_bearer != bearer) {
        DBG("%s: IMS bearer %s", self->slot,
            mtk_radio_ext_ims_bearer_name(bearer));
        self->ims_bearer = bearer;
        g_signal_emit(self, mtk_radio_ext_signals[SIGNAL_IMS_BEARER_CHANGED],
            0);
    }
}

void
mtk_radio_ext_handle_eireg(
    MtkRadioExt* self,
    const gint32* info,
    gsize count)
{
    mtk_radio_ext_set_ims_bearer(self, mtk_util_ims_bearer_eireg(
        &self->ims_bearer_state, info, count));
}

void
mtk_radio_ext_handle_call_rat(
    MtkRadioExt* self,
    int domain,
    int rat)
{
    mtk_radio_ext_set_ims_bearer(self, mtk_util_ims_bearer_wifi(
        &self->ims_bearer_state, mtk_util_call_rat_wifi(domain, rat)));
}

void
mtk_radio_ext_emit_ims_registration_info(
    MtkRadioExt* self,
    gint register_state,
    gint capability)
{
    mtk_radio_ext_set_ims_bearer(self, mtk_util_ims_bearer_registration(
        &self->ims_bearer_state, register_state, capability));
    g_signal_emit(self, mtk_radio_ext_signals[SIGNAL_IMS_REGISTRATION_INFO_CHANGED],
        0, register_state, capability);
}

void
mtk_radio_ext_submit_call_indication(
    MtkRadioExt* self,
    const IncomingCallNotification* notification)
{
    guint serial = mtk_radio_ext_new_req_id();
    GBinderClient* call_client;
    gint32 code;
    GBinderLocalRequest* req;
    GBinderWriter writer;
    MTK_AIDL_INTERFACE aidl_iface;

    if (self->iface_type == MTK_RADIO_IFACE_AIDL) {
        code = mtk_radio_ext_voice_req_code_for(self,
            MTK_RADIO_VOICE_REQ_SET_CALL_INDICATION);
        call_client = self->voice_client;
        aidl_iface = MTK_AIDL_VOICE;
    } else {
        code = mtk_radio_ext_req_code_for(self,
            MTK_RADIO_REQ_SET_CALL_INDICATION);
        call_client = self->client;
        aidl_iface = MTK_AIDL_NONE;
    }

    req = gbinder_client_new_request2(call_client, code);
    gbinder_local_request_init_writer(req, &writer);
    gbinder_writer_append_int32(&writer, serial);
    gbinder_writer_append_int32(&writer, IMS_ALLOW_INCOMING_CALL_INDICATION);
    gbinder_writer_append_int32(&writer, atoi(MAYBE_HIDL_STRING(notification->callId)));
    gbinder_writer_append_int32(&writer, atoi(MAYBE_HIDL_STRING(notification->seqNo)));
    gbinder_writer_append_int32(&writer, -1);
    if (self->iface_type == MTK_RADIO_IFACE_AIDL) {
        gbinder_writer_append_int32(&writer, MTK_AIDL_CLIENT_IMS);
    }

    mtk_radio_ext_call(self, code, serial, aidl_iface, req, NULL, NULL, NULL);
    gbinder_local_request_unref(req);
}

void
mtk_radio_ext_ims_bearer_state_confirm(
    MtkRadioExt* self,
    gint32 aid,
    gint32 action)
{
    const gint32 code = mtk_radio_ext_req_code_for(self,
        MTK_RADIO_REQ_IMS_BEARER_STATE_CONFIRM);
    const guint serial = mtk_radio_ext_new_req_id();
    GBinderLocalRequest* req;
    GBinderWriter writer;

    if (code < 0) {
        DBG("%s: imsBearerStateConfirm not supported", self->slot);
        return;
    }

    req = gbinder_client_new_request2(self->client, code);
    gbinder_local_request_init_writer(req, &writer);
    gbinder_writer_append_int32(&writer, serial);
    gbinder_writer_append_int32(&writer, aid);
    gbinder_writer_append_int32(&writer, action);
    gbinder_writer_append_int32(&writer, 0); /* success */
    if (self->iface->client_id >= 0) {
        gbinder_writer_append_int32(&writer, self->iface->client_id);
    }

    mtk_radio_ext_call(self, code, serial,
        self->iface->aidl_req_iface[MTK_RADIO_REQ_IMS_BEARER_STATE_CONFIRM],
        req, NULL, NULL, NULL);
    gbinder_local_request_unref(req);
}

static
void
mtk_radio_ext_dispatch_ims_indication_cb(
    void* user_data,
    IMS_RADIO_IND ind_id,
    const GBinderReader* args)
{
    MtkRadioExt* self = user_data;

    if (!self->iface->handle_ims_indication ||
        !self->iface->handle_ims_indication(self, ind_id, args)) {
        DBG("%s: no transport handler for indication %d", self->slot, ind_id);
    }
}

/* Tells the RIL it can drop the wakelock it holds for what it sent us */
static
void
mtk_radio_ext_ack(
    MtkRadioExt* self,
    MTK_AIDL_INTERFACE aidl_iface)
{
    GBinderClient* client = self->client;
    gint32 code;
    GBinderLocalRequest* req;

    if (aidl_iface == MTK_AIDL_VOICE && self->voice_client) {
        client = self->voice_client;
        code = mtk_radio_ext_voice_req_code_for(self,
            MTK_RADIO_VOICE_REQ_RESPONSE_ACKNOWLEDGEMENT_MTK);
    } else {
        code = mtk_radio_ext_req_code_for(self,
            MTK_RADIO_REQ_RESPONSE_ACKNOWLEDGEMENT_MTK);
    }

    if (code < 0) {
        DBG("%s: can't acknowledge, no code for it", self->slot);
        return;
    }

    /* responseAcknowledgementMtk() has no arguments */
    req = gbinder_client_new_request2(client, code);
    mtk_radio_ext_call(self, code, 0, aidl_iface, req, NULL, NULL, NULL);
    gbinder_local_request_unref(req);
}

GBinderLocalReply*
mtk_radio_ext_indication(
    GBinderLocalObject* obj,
    GBinderRemoteRequest* req,
    guint code,
    guint flags,
    int* status,
    void* user_data)
{
    MtkRadioExt* self = THIS(user_data);
    const char* iface = gbinder_remote_request_interface(req);
    MTK_AIDL_INTERFACE aidl_iface = MTK_AIDL_NONE;
    GBinderReader args;
    guint type = RADIO_IND_UNSOLICITED;
    gboolean handled;

    if (self->iface_type == MTK_RADIO_IFACE_AIDL) {
        if (g_str_equal(iface, MTK_RADIO_AIDL_IMS_INDICATION)) {
            aidl_iface = MTK_AIDL_IMS;
        } else if (g_str_equal(iface, MTK_RADIO_AIDL_VOICE_INDICATION)) {
            aidl_iface = MTK_AIDL_VOICE;
        }
    }

    gbinder_remote_request_init_reader(req, &args);
    mtk_radio_ext_log_ind(self, aidl_iface, code);
    mtk_radio_ext_dump_data(&args);

    /* Every indication starts with its RadioIndicationType */
    {
        GBinderReader peek;

        gbinder_reader_copy(&peek, &args);
        gbinder_reader_read_uint32(&peek, &type);
    }

    g_object_ref(self);
    handled = self->iface && self->iface->handle_indication &&
        self->iface->handle_indication(self->iface, iface, code,
            &args, status, self, mtk_radio_ext_dispatch_ims_indication_cb);
    if (!handled) {
        DBG("Unexpected indication %s %u", iface, code);
        *status = GBINDER_STATUS_FAILED;
    }
    if (type == RADIO_IND_ACK_EXP) {
        mtk_radio_ext_ack(self, aidl_iface);
    }
    g_object_unref(self);
    return NULL;
}

/*==========================================================================*
 * Wi-Fi calling (MWI), over HIDL 2.0 and 3.0 and AIDL
 *==========================================================================*/

typedef struct mtk_radio_ext_mwi_ind {
    const char* name;
    gboolean strings;   /* or else ints */
} MtkRadioExtMwiInd;

static const MtkRadioExtMwiInd mtk_radio_ext_mwi_inds[] = {
#define MWI_IND_(name, NAME, strings) \
    [MTK_RADIO_MWI_IND_##NAME] = { #name, strings },
    MTK_RADIO_MWI_INDICATION(MWI_IND_)
#undef MWI_IND_
};

G_STATIC_ASSERT(G_N_ELEMENTS(mtk_radio_ext_mwi_inds) ==
    MTK_RADIO_MWI_IND_COUNT);

static
void
mtk_radio_ext_mwi_strings(
    MtkRadioExt* self,
    MTK_RADIO_MWI_IND id,
    char** strv)
{
    const guint n = strv ? g_strv_length(strv) : 0;
    char* text = strv ? g_strjoinv(", ", strv) : NULL;

    DBG("%s: %s [%s]", self->slot, mtk_radio_ext_mwi_inds[id].name,
        text ? text : "");
    g_free(text);

    /* The account id and broadcast flag come first, the answer repeats them */
    if (id == MTK_RADIO_MWI_IND_ON_LOCATION_REQUEST) {
        g_signal_emit(self, mtk_radio_ext_signals[SIGNAL_LOCATION_REQUEST], 0,
            n > 0 ? strv[0] : "0", n > 1 ? strv[1] : "0");
    }
}

static
void
mtk_radio_ext_mwi_ints(
    MtkRadioExt* self,
    MTK_RADIO_MWI_IND id,
    const gint32* values,
    guint count)
{
    GString* buf = g_string_new(NULL);
    guint i;

    for (i = 0; i < count; i++) {
        g_string_append_printf(buf, i ? ", %d" : "%d", values[i]);
    }
    DBG("%s: %s [%s]", self->slot, mtk_radio_ext_mwi_inds[id].name,
        buf->str);
    g_string_free(buf, TRUE);

    /* Report flag, level count, then the levels. Extra values are ignored. */
    if (id == MTK_RADIO_MWI_IND_ON_WFC_PDN_STATE_CHANGED) {
        mtk_radio_ext_set_ims_bearer(self, mtk_util_ims_bearer_wifi(
            &self->ims_bearer_state, mtk_util_wfc_pdn_wifi(values, count,
            mtk_util_slot_index(self->slot))));
    }

    if (id == MTK_RADIO_MWI_IND_ON_WIFI_MONITORING_THRESHOULD_CHANGED) {
        if (count >= 2 && values[1] >= 0 && (guint)values[1] <= count - 2) {
            g_signal_emit(self, mtk_radio_ext_signals[SIGNAL_RSSI_THRESHOLDS],
                0, values[0] != 0, values + 2, (guint)values[1]);
        } else {
            DBG("%s: thresholds make no sense", self->slot);
        }
    }
}

static
GBinderLocalReply*
mtk_radio_ext_mwi_indication(
    GBinderLocalObject* obj,
    GBinderRemoteRequest* req,
    guint code,
    guint flags,
    int* status,
    void* user_data)
{
    MtkRadioExt* self = THIS(user_data);
    const MTK_AIDL_INTERFACE aidl_iface =
        (self->iface_type == MTK_RADIO_IFACE_AIDL) ? MTK_AIDL_IMS :
        MTK_AIDL_NONE;
    GBinderReader reader;
    guint type = RADIO_IND_UNSOLICITED;
    int id;

    for (id = 0; id < MTK_RADIO_MWI_IND_COUNT &&
        self->iface->mwi_ind_codes[id] != (gint32)code; id++);

    gbinder_remote_request_init_reader(req, &reader);
    mtk_radio_ext_dump_data(&reader);
    if (id == MTK_RADIO_MWI_IND_COUNT ||
        !gbinder_reader_read_uint32(&reader, &type)) {
        DBG("%s: unexpected MWI indication %u", self->slot, code);
        *status = GBINDER_STATUS_FAILED;
        return NULL;
    }

    g_object_ref(self);
    if (mtk_radio_ext_mwi_inds[id].strings) {
        char** strv = self->iface->read_strings(&reader);

        if (strv) {
            mtk_radio_ext_mwi_strings(self, id, strv);
        } else {
            DBG("%s: failed to decode MWI indication %u", self->slot, code);
        }
        g_strfreev(strv);
    } else {
        guint count = 0;
        gint32* values = self->iface->read_ints(&reader, &count);

        if (values) {
            mtk_radio_ext_mwi_ints(self, id, values, count);
        } else {
            DBG("%s: failed to decode MWI indication %u", self->slot, code);
        }
        g_free(values);
    }
    if (type == RADIO_IND_ACK_EXP) {
        mtk_radio_ext_ack(self, aidl_iface);
    }
    g_object_unref(self);
    return NULL;
}

/*
 * setResponseFunctionsMwi: without it the modem can't ask for our
 * location and the RIL has nowhere to send MWI responses.
 */
void
mtk_radio_ext_init_mwi(
    MtkRadioExt* self,
    GBinderServiceManager* sm)
{
    const gint32 code = mtk_radio_ext_req_code_for(self,
        MTK_RADIO_REQ_SET_RESPONSE_FUNCTIONS_MWI);
    const MTK_AIDL_INTERFACE aidl_iface =
        (self->iface_type == MTK_RADIO_IFACE_AIDL) ? MTK_AIDL_IMS :
        MTK_AIDL_NONE;
    GBinderLocalRequest* req;
    GBinderWriter writer;
    int status = 0;

    if (code < 0 || !self->iface->mwi_response_iface ||
        !self->iface->mwi_indication_iface) {
        DBG("%s: no Wi-Fi calling (MWI) interface", self->slot);
        return;
    }

    self->mwi_response = gbinder_servicemanager_new_local_object(sm,
        self->iface->mwi_response_iface, mtk_radio_ext_response, self);
    self->mwi_indication = gbinder_servicemanager_new_local_object(sm,
        self->iface->mwi_indication_iface, mtk_radio_ext_mwi_indication,
        self);
    if (self->iface_type == MTK_RADIO_IFACE_AIDL) {
        gbinder_local_object_set_stability(self->mwi_response,
            GBINDER_STABILITY_VENDOR);
        gbinder_local_object_set_stability(self->mwi_indication,
            GBINDER_STABILITY_VENDOR);
    }

    req = gbinder_client_new_request2(self->client, code);
    gbinder_local_request_init_writer(req, &writer);
    gbinder_writer_append_local_object(&writer, self->mwi_response);
    gbinder_writer_append_local_object(&writer, self->mwi_indication);
    mtk_radio_ext_log_req(self, aidl_iface, code, 0);
    mtk_radio_ext_dump_request(req);
    gbinder_remote_reply_unref(gbinder_client_transact_sync_reply(
        self->client, code, req, &status));
    DBG("%s: setResponseFunctionsMwi status %d", self->slot, status);
    gbinder_local_request_unref(req);
}

GBinderLocalReply*
mtk_radio_ext_response(
    GBinderLocalObject* obj,
    GBinderRemoteRequest* req,
    guint code,
    guint flags,
    int* status,
    void* user_data)
{
    MtkRadioExt* self = THIS(user_data);
    const char* iface = gbinder_remote_request_interface(req);
    MTK_AIDL_INTERFACE aidl_iface;
    GBinderReader reader;
    const RadioResponseInfo* info = NULL;
    RadioResponseInfo parsed_info;

    gbinder_remote_request_init_reader(req, &reader);

    // MTK_AIDL_NONE for HIDL
    aidl_iface = self->iface->response_aidl_iface(iface);

    if (self->iface->read_response_info(&reader, &parsed_info)) {
        info = &parsed_info;
    }

    mtk_radio_ext_log_resp(self, aidl_iface, code, info ? info->serial : 0);
    mtk_radio_ext_dump_data(&reader);

    if (info && info->type == RADIO_RESP_SOLICITED_ACK_EXP) {
        mtk_radio_ext_ack(self, aidl_iface);
    }

    if (info && info->serial) {
        MtkRadioExtRequest* pending = g_hash_table_lookup(self->requests,
            KEY(info->serial));

        /* Match response to pending request by both transaction code AND the
           interface the request was originally sent on. */
        gboolean code_match = FALSE;
        if (pending) {
            if (pending->response_code == code &&
                pending->aidl_iface == aidl_iface) {
                code_match = TRUE;
            }
        }

        if (code_match) {
            g_object_ref(self);
            if (pending->handle_response) {
                pending->handle_response(pending, info, &reader);
            }
            g_hash_table_remove(self->requests, KEY(info->serial));
            g_object_unref(self);
        } else {
            if (pending) {
                /* responses like setImsCfgFeatureValue or setImsCfg don't actually have anything to return (they just return RadioError if available)
                   this will cause a lot of false positives because we assume a request is always available (else its unexpected)
                   but this is not the cause, at least not when response doesn't return anything but a possible error message (which goes for a lot of IMS methods!)
                   so lets only mark the status as failed if a request payload does exist and we really don't have a response for it */
                DBG("Unexpected response %s %u, expected response code is %d", iface, code, pending->response_code);
                *status = GBINDER_STATUS_FAILED;
            }
        }
    } else {
        DBG("Failed to parse RadioResponseInfo %s %u (aidl_iface=%d)",
            iface, code, aidl_iface);
        *status = GBINDER_STATUS_FAILED;
    }

    return NULL;
}

static
void
mtk_radio_ext_result_response(
    MtkRadioExtRequest* req,
    const RadioResponseInfo* info,
    const GBinderReader* args)
{
    MtkRadioExt* self = req->radio;
    MtkRadioExtResultRequest* result_req = (MtkRadioExtResultRequest*)req;

    if (result_req->complete) {
        // responses without RadioResponseInfo get discarded earlier
        result_req->complete(self, info->error, req->user_data);
    }
}

static
void
mtk_radio_ext_sms_result_response(
    MtkRadioExtRequest* req,
    const RadioResponseInfo* info,
    const GBinderReader* args)
{
    MtkRadioExt* self = req->radio;
    MtkRadioExtSmsResultRequest* sms_req = (MtkRadioExtSmsResultRequest*)req;
    guint msg_ref = 0;
    gint err = 0;

    /*
     * The modem assigns the message reference, the network quotes it
     * in the status report, and nothing else knows it.
     */
    if (args && self->iface->read_send_sms_result &&
        self->iface->read_send_sms_result(args, &msg_ref, &err)) {
        DBG("ims sms msg ref: %u, err: %d", msg_ref, err);
    } else {
        ofono_warn("Could not read the message reference of the sent SMS");
    }

    if (sms_req->complete) {
        sms_req->complete(self, info->error, msg_ref, req->user_data);
    }
}

static
void
mtk_radio_ext_result_fail(
    MtkRadioExtRequest* req)
{
    MtkRadioExtResultRequest* result_req = (MtkRadioExtResultRequest*)req;

    if (result_req->complete) {
        result_req->complete(req->radio, RADIO_ERROR_GENERIC_FAILURE,
            req->user_data);
    }
}

static
void
mtk_radio_ext_sms_result_fail(
    MtkRadioExtRequest* req)
{
    MtkRadioExtSmsResultRequest* sms_req = (MtkRadioExtSmsResultRequest*)req;

    if (sms_req->complete) {
        /* A timeout is no failure: oFono would send it again */
        sms_req->complete(req->radio, req->timed_out ?
            MTK_RADIO_EXT_RESULT_NO_ANSWER : RADIO_ERROR_GENERIC_FAILURE, 0,
            req->user_data);
    }
}

/* Completes the request with an error, this frees it */
static
void
mtk_radio_ext_request_abort(
    MtkRadioExtRequest* req)
{
    MtkRadioExt* self = g_object_ref(req->radio);
    const guint id = req->id;

    req->fail(req);
    g_hash_table_remove(self->requests, KEY(id));
    g_object_unref(self);
}

static
gboolean
mtk_radio_ext_request_timeout(
    gpointer user_data)
{
    MtkRadioExtRequest* req = user_data;

    ofono_warn("%s: no response to request %u", req->radio->slot, req->id);
    req->timeout_id = 0;
    req->timed_out = TRUE;
    mtk_radio_ext_request_abort(req);
    return G_SOURCE_REMOVE;
}

static
void
mtk_radio_ext_request_set_timeout(
    MtkRadioExtRequest* req,
    guint sec)
{
    if (req->timeout_id) {
        g_source_remove(req->timeout_id);
    }
    req->timeout_id = g_timeout_add_seconds(sec,
        mtk_radio_ext_request_timeout, req);
}

static
void
mtk_radio_ext_request_default_free(
    MtkRadioExtRequest* req)
{
    if (req->destroy) {
        req->destroy(req->user_data);
    }
    g_free(req);
}

static
void
mtk_radio_ext_request_destroy(
    gpointer user_data)
{
    MtkRadioExtRequest* req = user_data;

    if (req->timeout_id) {
        g_source_remove(req->timeout_id);
    }
    gbinder_client_cancel(req->radio->client, req->tx);
    if (req->radio->voice_client) {
        gbinder_client_cancel(req->radio->voice_client, req->tx);
    }
    req->free(req);
}

static
gpointer
mtk_radio_ext_request_alloc(
    MtkRadioExt* self,
    gint32 resp,
    MtkRadioExtRequestHandlerFunc handler,
    void (*fail)(MtkRadioExtRequest* req),
    GDestroyNotify destroy,
    void* user_data,
    gsize size)
{
    MtkRadioExtRequest* req = g_malloc0(size);

    req->radio = self;
    req->response_code = resp;
    req->handle_response = handler;
    req->fail = fail;
    req->id = mtk_radio_ext_new_req_id();
    req->free = mtk_radio_ext_request_default_free;
    req->destroy = destroy;
    req->user_data = user_data;
    req->timeout_id = g_timeout_add_seconds(MTK_RADIO_REQUEST_TIMEOUT_SEC,
        mtk_radio_ext_request_timeout, req);
    g_hash_table_insert(self->requests, KEY(req->id), req);
    return req;
}

static
MtkRadioExtResultRequest*
mtk_radio_ext_result_request_new(
    MtkRadioExt* self,
    gint32 resp,
    MtkRadioExtResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    MtkRadioExtResultRequest* req =
        (MtkRadioExtResultRequest*)mtk_radio_ext_request_alloc(self, resp,
            mtk_radio_ext_result_response, mtk_radio_ext_result_fail,
            destroy, user_data,
            sizeof(MtkRadioExtResultRequest));

    req->complete = complete;
    return req;
}

static
MtkRadioExtSmsResultRequest*
mtk_radio_ext_sms_result_request_new(
    MtkRadioExt* self,
    gint32 resp,
    MtkRadioExtSmsResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    MtkRadioExtSmsResultRequest* req =
        (MtkRadioExtSmsResultRequest*)mtk_radio_ext_request_alloc(self, resp,
            mtk_radio_ext_sms_result_response, mtk_radio_ext_sms_result_fail,
            destroy, user_data,
            sizeof(MtkRadioExtSmsResultRequest));

    req->complete = complete;
    return req;
}

static
void
mtk_radio_ext_request_sent(
    GBinderClient* client,
    GBinderRemoteReply* reply,
    int status,
    void* user_data)
{
    MtkRadioExtRequest* req = user_data;

    req->tx = 0;
    if (status != GBINDER_STATUS_OK) {
        DBG("%s: request %u failed to send: %d", req->radio->slot, req->id,
            status);
        mtk_radio_ext_request_abort(req);
    }
}

static
gulong
mtk_radio_ext_submit_request(
    MtkRadioExtRequest* request,
    gint32 code,
    gint32 serial,
    MTK_AIDL_INTERFACE aidl_iface,
    GBinderLocalRequest* args)
{
    MtkRadioExt* self = request->radio;

    request->aidl_iface = aidl_iface;
    return (request->tx = mtk_radio_ext_call(self,
        code, serial, aidl_iface,
        args, mtk_radio_ext_request_sent, NULL, request));
}

static
MTK_AIDL_INTERFACE
mtk_radio_ext_aidl_iface_for_req(
    MtkRadioExt* self,
    MTK_RADIO_REQ req_id,
    gint32 req_code)
{
    (void)req_code;
    if (!self || self->iface_type != MTK_RADIO_IFACE_AIDL || !self->iface) {
        return MTK_AIDL_NONE;
    }

    if (req_id >= 0 && req_id < MTK_RADIO_REQ_COUNT) {
        return self->iface->aidl_req_iface[req_id];
    }

    return MTK_AIDL_IMS;
}

static
guint
mtk_radio_ext_result_request_submit(
    MtkRadioExt* self,
    MTK_RADIO_REQ req_id,
    gint32 req_code,
    gint32 resp_code,
    MtkRadioExtArgWriteFunc write_args,
    MtkRadioExtResultFunc complete,
    GDestroyNotify destroy,
    void* user_data,
    ...)
{
    if (G_LIKELY(self)) {
        GBinderLocalRequest* args;
        GBinderWriter writer;
        GBinderClient* client;
        MTK_AIDL_INTERFACE aidl_iface =
            mtk_radio_ext_aidl_iface_for_req(self, req_id, req_code);
        MtkRadioExtResultRequest* req =
            mtk_radio_ext_result_request_new(self, resp_code,
                complete, destroy, user_data);
        const guint serial = req->base.id;

        if (self->iface_type == MTK_RADIO_IFACE_AIDL) {
            client = (aidl_iface == MTK_AIDL_VOICE && self->voice_client) ?
                self->voice_client : self->client;
        } else {
            client = self->client;
        }

        args = gbinder_client_new_request2(client, req_code);
        gbinder_local_request_init_writer(args, &writer);
        gbinder_writer_append_int32(&writer, serial);
        if (write_args) {
            va_list va;

            va_start(va, user_data);
            write_args(&writer, va);
            va_end(va);
        }

        /* AIDL: append clientId as the last parameter */
        if (self->iface_type == MTK_RADIO_IFACE_AIDL &&
            self->iface && self->iface->client_id >= 0) {
            gbinder_writer_append_int32(&writer, self->iface->client_id);
        }

        /* Submit the request */
        mtk_radio_ext_submit_request(&req->base, req_code, serial,
            aidl_iface, args);
        gbinder_local_request_unref(args);
        if (req->base.tx) {
            /* Success */
            return serial;
        }

        /* The caller cleans up after a failure, don't do it twice */
        req->base.destroy = NULL;
        g_hash_table_remove(self->requests, KEY(serial));
    }
    return 0;
}

/* For requests whose response goes to an interface we don't listen on */
static
void
mtk_radio_ext_send_untracked(
    MtkRadioExt* self,
    MTK_RADIO_REQ req_id,
    MtkRadioExtArgWriteFunc write_args,
    ...)
{
    if (G_LIKELY(self)) {
        const gint32 req_code = mtk_radio_ext_req_code_for(self, req_id);
        const MTK_AIDL_INTERFACE aidl_iface =
            mtk_radio_ext_aidl_iface_for_req(self, req_id, req_code);
        const guint serial = mtk_radio_ext_new_req_id();
        GBinderClient* client = self->client;
        GBinderLocalRequest* args;
        GBinderWriter writer;
        va_list va;

        if (req_code < 0) {
            DBG("%s: request %d isn't supported here", self->slot, req_id);
            return;
        }
        if (self->iface_type == MTK_RADIO_IFACE_AIDL &&
            aidl_iface == MTK_AIDL_VOICE && self->voice_client) {
            client = self->voice_client;
        }
        args = gbinder_client_new_request2(client, req_code);
        gbinder_local_request_init_writer(args, &writer);
        gbinder_writer_append_int32(&writer, serial);
        va_start(va, write_args);
        write_args(&writer, va);
        va_end(va);
        if (self->iface_type == MTK_RADIO_IFACE_AIDL &&
            self->iface && self->iface->client_id >= 0) {
            gbinder_writer_append_int32(&writer, self->iface->client_id);
        }
        mtk_radio_ext_call(self, req_code, serial, aidl_iface, args,
            NULL, NULL, NULL);
        gbinder_local_request_unref(args);
    }
}

static
MtkRadioExt*
mtk_radio_ext_create(
    GBinderServiceManager* sm,
    GBinderRemoteObject* remote,
    const char* slot,
    const MtkRadioExtIface* iface)
{
    MtkRadioExt* self = g_object_new(THIS_TYPE, NULL);

    self->slot = g_strdup(slot);
    self->iface_type = iface->type;
    self->iface_version = iface->version;
    self->iface = iface;
    self->remote = gbinder_remote_object_ref(remote);

    if (self->iface->initialize &&
        self->iface->initialize(self, sm, remote)) {
        return self;
    }

    mtk_radio_ext_unref(self);
    return NULL;
}

/*==========================================================================*
 * API
 *==========================================================================*/

MtkRadioExt*
mtk_radio_ext_new(
    const char* dev,
    const char* slot)
{
    MtkRadioExt* self = NULL;
    GBinderServiceManager* sm = gbinder_servicemanager_new(dev);

    if (sm) {
        gboolean found = FALSE;
        guint i;

        for (i = 0; i < G_N_ELEMENTS(mtk_radio_ext_ifaces) && !found; i++) {
            const MtkRadioExtIface* iface = mtk_radio_ext_ifaces[i];
            char* fqname = g_strconcat(iface->radio_iface, "/", slot, NULL);
            GBinderRemoteObject* obj = /* autoreleased */
                gbinder_servicemanager_get_service_sync(sm, fqname, NULL);

            g_free(fqname);
            if (obj) {
                DBG("Connected to %s for %s via %s", iface->radio_iface, slot,
                    gbinder_servicemanager_device(sm));
                self = mtk_radio_ext_create(sm, obj, slot, iface);
                found = TRUE;
            }
        }

        if (!found) {
            DBG("No supported MTK radio extension is available for %s on %s",
                slot, dev);
        }
        gbinder_servicemanager_unref(sm);
    }

    return self;
}

MtkRadioExt*
mtk_radio_ext_ref(
    MtkRadioExt* self)
{
    if (G_LIKELY(self)) {
        g_object_ref(self);
    }
    return self;
}

void
mtk_radio_ext_unref(
    MtkRadioExt* self)
{
    if (G_LIKELY(self)) {
        g_object_unref(self);
    }
}

void
mtk_radio_ext_cancel(
    MtkRadioExt* self,
    guint id)
{
    if (G_LIKELY(self) && G_LIKELY(id)) {
        g_hash_table_remove(self->requests, KEY(id));
    }
}

static
void
mtk_radio_ext_set_enabled_args(
    GBinderWriter* args,
    va_list va)
{
    gbinder_writer_append_bool(args, va_arg(va, gboolean));
}

guint
mtk_radio_ext_set_enabled(
    MtkRadioExt* self,
    gboolean enabled,
    MtkRadioExtResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    if (self->iface_type == MTK_RADIO_IFACE_AIDL) {
        guint id = mtk_radio_ext_new_req_id();

        /*
         * setImsEnabled (AT+EIMS) does not exist in the MTK AIDL HAL.
         * By the time this is called, setImsCfgFeatureValue has already
         * been sent, which triggers AT+EIMSCFG containing the derived
         * eims flag (OR of all enabled features).
         * Report success immediately and fire the completion/destroy callbacks.
         */
        if (complete) {
            complete(self, RADIO_ERROR_NONE, user_data);
        }
        if (destroy) {
            destroy(user_data);
        }
        return id;
    }
    return mtk_radio_ext_result_request_submit(self,
        MTK_RADIO_REQ_SET_IMS_ENABLED,
        mtk_radio_ext_req_code_for(self, MTK_RADIO_REQ_SET_IMS_ENABLED),
        mtk_radio_ext_resp_code_for(self, IMS_RADIO_RESP_SET_IMS_ENABLED),
        mtk_radio_ext_set_enabled_args,
        complete, destroy, user_data,
        enabled);
}

static
void
mtk_radio_ext_set_ims_cfg_feature_value_args(
    GBinderWriter* args,
    va_list va)
{
    // featureId
    gbinder_writer_append_int32(args, va_arg(va, guint32));
    // network
    gbinder_writer_append_int32(args, va_arg(va, guint32));
    // value
    gbinder_writer_append_int32(args, va_arg(va, guint32));
    // isLast
    gbinder_writer_append_int32(args, va_arg(va, guint32));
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
    return mtk_radio_ext_result_request_submit(self,
        MTK_RADIO_REQ_SET_IMS_CFG_FEATURE_VALUE,
        mtk_radio_ext_req_code_for(self, MTK_RADIO_REQ_SET_IMS_CFG_FEATURE_VALUE),
        mtk_radio_ext_resp_code_for(self, IMS_RADIO_RESP_SET_IMS_CFG_FEATURE_VALUE),
        mtk_radio_ext_set_ims_cfg_feature_value_args,
        complete, destroy, user_data,
        feature_id, network, value, is_last);
}

static
void
mtk_radio_ext_set_ims_cfg_args(
    GBinderWriter* args,
    va_list va)
{
    // volteEnable
    gbinder_writer_append_bool(args, va_arg(va, gboolean));
    // vilteEnable
    gbinder_writer_append_bool(args, va_arg(va, gboolean));
    // vowifiEnable
    gbinder_writer_append_bool(args, va_arg(va, gboolean));
    // viwifiEnable
    gbinder_writer_append_bool(args, va_arg(va, gboolean));
    // smsEnable
    gbinder_writer_append_bool(args, va_arg(va, gboolean));
    // eimsEnable
    gbinder_writer_append_bool(args, va_arg(va, gboolean));
}

/*
    Note: currently unused in favor of setImsCfgFeatureValue request,
    but keept in case it's needed again.

    From analyzing MtkImsService, it is used only during emergency calls
    and sends the AT+EIMS command to modem directly, temporary overriding
    the IMS settings.

    In normal mode, MTK RIL would eventually send another AT+EIMS command
    with the settings stored in properties, effectively overwriting
    the values set using setImsCfg.
 */
guint
mtk_radio_ext_set_ims_cfg(
    MtkRadioExt* self,
    gboolean volte_enable,
    gboolean vilte_enable,
    gboolean vowifi_enable,
    gboolean viwifi_enable,
    gboolean sms_enable,
    gboolean eims_enable,
    MtkRadioExtResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    return mtk_radio_ext_result_request_submit(self,
        MTK_RADIO_REQ_SET_IMS_CFG,
        mtk_radio_ext_req_code_for(self, MTK_RADIO_REQ_SET_IMS_CFG),
        mtk_radio_ext_resp_code_for(self, IMS_RADIO_RESP_SET_IMS_CFG),
        mtk_radio_ext_set_ims_cfg_args,
        complete, destroy, user_data,
        volte_enable, vilte_enable, vowifi_enable,
        viwifi_enable, sms_enable, eims_enable);
}

static
void
mtk_radio_ext_no_args(
    GBinderWriter* args,
    va_list va)
{
}

/* AT+CIREG=2: the modem answers with imsRegistrationInfo. AIDL only. */
void
mtk_radio_ext_query_ims_registration(
    MtkRadioExt* self)
{
    /* The response tells nothing that the indication doesn't */
    mtk_radio_ext_send_untracked(self,
        MTK_RADIO_REQ_SET_IMS_REGISTRATION_REPORT, mtk_radio_ext_no_args);
}

void
mtk_radio_ext_set_wifi_enabled(
    MtkRadioExt* self,
    const char* ifname,
    gboolean wifi_on,
    gboolean wfc_in_apm)
{
    /*
     * Without WIFI_ENABLE_CAUSE_SEND_WIFI the RIL never tells the modem
     * Wi-Fi is up. SEND_APM goes along each time, as when MediaTek's
     * WifiPdnHandler syncs airplane mode with the modem, so that APM_ON
     * and WFC_IN_APM keep IMS up over Wi-Fi with the radio off.
     */
    const guint32 cause = mtk_util_wifi_enable_cause(wifi_on, wfc_in_apm);
    const guint32 enabled = wifi_on ? 1 : 0;

    /* setWifiEnabledResponse is in IMtkRadioExResponse, which we don't need */
    mtk_radio_ext_send_untracked(self, MTK_RADIO_REQ_SET_WIFI_ENABLED,
        self->iface->set_wifi_enabled_args, ifname, enabled, cause);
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
    char ipv4_prefix_len_str[16];
    char dns_count_str[16];
    /*
     * Each DNS server quoted, as MediaTek's client does: the RIL strips
     * the first and last character of every entry.
     */
    char* dns = mtk_util_quote_dns_servers(dns_servers);

    snprintf(ipv4_prefix_len_str, sizeof(ipv4_prefix_len_str), "%u", ipv4_prefix_len);
    snprintf(dns_count_str, sizeof(dns_count_str), "%u", dns_count);

    /* sendWifiIpAddressResponse is in IMtkRadioExResponse, likewise */
    /* NetworkManager may not have an address or a gateway (yet) */
    mtk_radio_ext_send_untracked(self, MTK_RADIO_REQ_SET_WIFI_IP_ADDRESS,
        self->iface->set_wifi_ip_address_args,
        iface, ipv4_addr ? ipv4_addr : "", ipv4_prefix_len_str,
        ipv4_gateway ? ipv4_gateway : "", dns_count_str, dns);
    g_free(dns);
}

/* What the RIL takes for "the SNR is not known" (MtkRadioExImpl) */
#define MTK_WIFI_SNR_UNKNOWN 60

/* (guint count, gint32 values...), the same over HIDL and AIDL */
static
void
mtk_radio_ext_ints_args(
    GBinderWriter* args,
    va_list va)
{
    const guint count = va_arg(va, guint);
    guint i;

    for (i = 0; i < count; i++) {
        gbinder_writer_append_int32(args, va_arg(va, gint32));
    }
}

void
mtk_radio_ext_set_wifi_associated(
    MtkRadioExt* self,
    const char* ifname,
    gboolean associated,
    const char* ssid,
    const char* bssid,
    guint mtu,
    const char* mac)
{
    char* hex = NULL;
    char* ap = NULL;
    char* ue;
    char mtu_text[16];
    const char* data[7];

    if (G_UNLIKELY(!self)) {
        return;
    }

    /*
     * As MediaTek's client fills it: ifname, associated, hex SSID, BSSID,
     * MTU, our MAC, connection state (1: connected). MACs in lower case.
     */
    ue = mac ? g_ascii_strdown(mac, -1) : NULL;
    if (associated) {
        GString* buf = g_string_new(NULL);
        const char* p;

        for (p = ssid ? ssid : ""; *p; p++) {
            g_string_append_printf(buf, "%02x", (guint8)*p);
        }
        hex = g_string_free(buf, FALSE);
        ap = bssid ? g_ascii_strdown(bssid, -1) : NULL;
        snprintf(mtu_text, sizeof(mtu_text), "%u", mtu);
    } else {
        snprintf(mtu_text, sizeof(mtu_text), "0");
    }

    data[0] = ifname ? ifname : "";
    data[1] = associated ? "1" : "0";
    data[2] = hex ? hex : "";
    data[3] = ap ? ap : "";
    data[4] = mtu_text;
    data[5] = ue ? ue : "";
    data[6] = associated ? "1" : "0";

    DBG("%s %s ssid %s ap %s mtu %s mac %s", data[0], associated ?
        "associated" : "not associated", data[2], data[3], data[4], data[5]);
    mtk_radio_ext_send_untracked(self, MTK_RADIO_REQ_SET_WIFI_ASSOCIATED,
        self->iface->wifi_associated_args ? self->iface->wifi_associated_args :
        self->iface->strings_args, data, (guint)G_N_ELEMENTS(data));
    g_free(hex);
    g_free(ap);
    g_free(ue);
}

void
mtk_radio_ext_set_wifi_signal_level(
    MtkRadioExt* self,
    gint32 rssi)
{
    /*
     * The RSSI and an unknown SNR: the RIL sends 60 as "unknow", while 0
     * would be a real, hopeless SNR.
     */
    mtk_radio_ext_send_untracked(self, MTK_RADIO_REQ_SET_WIFI_SIGNAL_LEVEL,
        mtk_radio_ext_ints_args, 2u, rssi, (gint32)MTK_WIFI_SNR_UNKNOWN);
}

void
mtk_radio_ext_set_wfc_profile(
    MtkRadioExt* self,
    guint preference)
{
    mtk_radio_ext_send_untracked(self, MTK_RADIO_REQ_SET_WFC_PROFILE,
        mtk_radio_ext_ints_args, 1u, (gint32)preference);
}

void
mtk_radio_ext_set_location_info(
    MtkRadioExt* self,
    const char* account_id,
    const char* broadcast_flag,
    const char* country)
{
    /*
     * accountId, broadcastFlag, latitude, longitude, accuracy, method,
     * city, state, zip, countryCode, ueWlanMac, confidence, altitude, and
     * the major, minor and vertical axis accuracies
     */
    const char* info[MTK_LOCATION_INFO_COUNT] = {
        account_id ? account_id : "0", broadcast_flag ? broadcast_flag : "0",
        "0.0", "0.0", "0.0", "", "", "", "", country ? country : "", "", "0",
        "0.0", "0.0", "0.0", "0.0"
    };

    if (G_LIKELY(self)) {
        DBG("%s: country %s", self->slot, info[9]);
        mtk_radio_ext_send_untracked(self, MTK_RADIO_REQ_SET_LOCATION_INFO,
            self->iface->location_info_args ?
            self->iface->location_info_args : self->iface->strings_args,
            info, (guint)G_N_ELEMENTS(info));
    }
}

static
void
mtk_radio_ext_hangup_all_args(
    GBinderWriter* args,
    va_list va)
{
}

guint
mtk_radio_ext_hangup_all(
    MtkRadioExt* self,
    MtkRadioExtResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    gint32 req_code, resp_code;

    if (self->iface_type == MTK_RADIO_IFACE_AIDL) {
        req_code = mtk_radio_ext_voice_req_code_for(self,
            MTK_RADIO_VOICE_REQ_HANGUP_ALL);
        resp_code = mtk_radio_ext_voice_resp_code_for(self,
            MTK_RADIO_VOICE_RESP_HANGUP_ALL);
    } else {
        req_code = mtk_radio_ext_req_code_for(self, MTK_RADIO_REQ_HANGUP_ALL);
        resp_code = mtk_radio_ext_resp_code_for(self, IMS_RADIO_RESP_HANGUP_ALL);
    }

    return mtk_radio_ext_result_request_submit(self,
        MTK_RADIO_REQ_HANGUP_ALL,
        req_code, resp_code,
        mtk_radio_ext_hangup_all_args,
        complete, destroy, user_data);
}

/* controlImsConferenceCallMember's controlType, ImsRILAdapter's values */
#define MTK_CONF_MEMBER_REMOVE 0

guint
mtk_radio_ext_remove_conference_member(
    MtkRadioExt* self,
    guint conf_id,
    const char* address,
    guint call_id,
    MtkRadioExtResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    const gint32 req_code = mtk_radio_ext_req_code_for(self,
        MTK_RADIO_REQ_CONTROL_IMS_CONFERENCE_CALL_MEMBER);
    const gint32 resp_code = mtk_radio_ext_resp_code_for(self,
        IMS_RADIO_RESP_CONTROL_IMS_CONFERENCE_CALL_MEMBER);

    if (req_code < 0 || resp_code < 0 || !address) {
        DBG("controlImsConferenceCallMember not supported");
        return 0;
    }
    DBG("%s: removing party %u from conference %u", self->slot, call_id,
        conf_id);
    return mtk_radio_ext_result_request_submit(self,
        MTK_RADIO_REQ_CONTROL_IMS_CONFERENCE_CALL_MEMBER,
        req_code, resp_code, self->iface->conf_member_args,
        complete, destroy, user_data,
        (gint32)MTK_CONF_MEMBER_REMOVE, conf_id, address, call_id);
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
    if (G_LIKELY(self)) {
        const guint code =
            mtk_radio_ext_req_code_for(self, MTK_RADIO_REQ_SEND_IMS_SMS_EX);
        const guint resp_code =
            mtk_radio_ext_resp_code_for(self, IMS_RADIO_RESP_SEND_IMS_SMS_EX);
        GBinderClient* client = self->client;
        GBinderLocalRequest* args = gbinder_client_new_request2(client, code);
        GBinderWriter writer;
        MtkRadioExtSmsResultRequest* req =
            mtk_radio_ext_sms_result_request_new(self, resp_code,
                complete, destroy, user_data);
        const guint req_id = req->base.id;

        mtk_radio_ext_request_set_timeout(&req->base,
            MTK_RADIO_SMS_REQUEST_TIMEOUT_SEC);
        DBG("%s: sendImsSmsEx request id=%u code=%u expected_resp=%u pdu_len=%u",
            self->slot, req_id, code, resp_code, (unsigned int)pdu_len);

        gbinder_local_request_init_writer(args, &writer);
        gbinder_writer_append_int32(&writer, req_id);

        /* The PDU is the TPDU alone, the SMSC isn't part of it */
        self->iface->sms_ims_message(&writer, pdu, (int)pdu_len);

        if (self->iface->client_id >= 0) {
            gbinder_writer_append_int32(&writer, self->iface->client_id);
        }

        /* Submit the request */
        mtk_radio_ext_submit_request(&req->base, code, req_id,
            mtk_radio_ext_aidl_iface_for_req(self,
                MTK_RADIO_REQ_SEND_IMS_SMS_EX, code), args);
        gbinder_local_request_unref(args);
        if (req->base.tx) {
            /* Success */
            return req_id;
        }

        /* The caller cleans up after a failure, don't do it twice */
        req->base.destroy = NULL;
        g_hash_table_remove(self->requests, KEY(req_id));
    }
    return 0;
}

void
mtk_radio_ext_remove_handler(
    MtkRadioExt* self,
    gulong id)
{
    if (G_LIKELY(self) && G_LIKELY(id)) {
        g_signal_handler_disconnect(self, id);
    }
}

static
void
mtk_radio_ext_ack_sms_args(
    GBinderWriter* args,
    va_list va)
{
    gbinder_writer_append_bool(args, va_arg(va, gboolean));
    gbinder_writer_append_int32(args, va_arg(va, gint32));
}

void
mtk_radio_ext_ack_sms_status_report(
    MtkRadioExt* self,
    gboolean ok)
{
    /* acknowledgeLastIncomingGsmSmsEx(serial, success, cause) */
    mtk_radio_ext_send_untracked(self,
        MTK_RADIO_REQ_ACKNOWLEDGE_LAST_INCOMING_GSM_SMS_EX,
        mtk_radio_ext_ack_sms_args, ok, ok ? RADIO_SMS_ACK_FAIL_NONE :
        RADIO_SMS_ACK_FAIL_UNSPECIFIED_ERROR);
}

void
mtk_radio_ext_ack_incoming_sms(
    MtkRadioExt* self,
    gboolean ok)
{
    /* The same acknowledgeLastIncomingGsmSmsEx takes either kind */
    mtk_radio_ext_ack_sms_status_report(self, ok);
}

gulong
mtk_radio_ext_add_new_sms_handler(
    MtkRadioExt* self,
    MtkRadioExtSmsIncomingFunc handler,
    void* user_data)
{
    return (G_LIKELY(self) && G_LIKELY(handler)) ? g_signal_connect(self,
        SIGNAL_NEW_SMS_NAME, G_CALLBACK(handler), user_data) : 0;
}

gulong
mtk_radio_ext_add_sms_status_report_handler(
    MtkRadioExt* self,
    MtkRadioExtSmsReportFunc handler,
    void* user_data)
{
    return (G_LIKELY(self) && G_LIKELY(handler)) ? g_signal_connect(self,
        SIGNAL_SMS_STATUS_REPORT_NAME, G_CALLBACK(handler), user_data) : 0;
}

gulong
mtk_radio_ext_add_ims_reg_status_handler(
    MtkRadioExt* self,
    MtkRadioExtImsRegStatusFunc handler,
    void* user_data)
{
    return (G_LIKELY(self) && G_LIKELY(handler)) ? g_signal_connect(self,
        SIGNAL_IMS_REG_STATUS_CHANGED_NAME, G_CALLBACK(handler), user_data) : 0;
}

gulong
mtk_radio_ext_add_ims_registration_info_handler(
    MtkRadioExt* self,
    MtkRadioExtImsRegistrationInfoFunc handler,
    void* user_data)
{
    return (G_LIKELY(self) && G_LIKELY(handler)) ? g_signal_connect(self,
        SIGNAL_IMS_REGISTRATION_INFO_CHANGED_NAME, G_CALLBACK(handler), user_data) : 0;
}

gulong
mtk_radio_ext_add_econf_handler(
    MtkRadioExt* self,
    MtkRadioExtEconfFunc handler,
    void* user_data)
{
    return (G_LIKELY(self) && G_LIKELY(handler)) ? g_signal_connect(self,
        SIGNAL_ECONF_NAME, G_CALLBACK(handler), user_data) : 0;
}

gulong
mtk_radio_ext_add_conf_info_handler(
    MtkRadioExt* self,
    MtkRadioExtConfInfoFunc handler,
    void* user_data)
{
    return (G_LIKELY(self) && G_LIKELY(handler)) ? g_signal_connect(self,
        SIGNAL_CONF_INFO_NAME, G_CALLBACK(handler), user_data) : 0;
}

gulong
mtk_radio_ext_add_call_info_handler(
    MtkRadioExt* self,
    MtkRadioExtCallInfoFunc handler,
    void* user_data)
{
    return (G_LIKELY(self) && G_LIKELY(handler)) ? g_signal_connect(self,
        SIGNAL_CALL_INFO_NAME, G_CALLBACK(handler), user_data) : 0;
}

gulong
mtk_radio_ext_add_location_request_handler(
    MtkRadioExt* self,
    MtkRadioExtLocationRequestFunc handler,
    void* user_data)
{
    return (G_LIKELY(self) && G_LIKELY(handler)) ? g_signal_connect(self,
        SIGNAL_LOCATION_REQUEST_NAME, G_CALLBACK(handler), user_data) : 0;
}

gulong
mtk_radio_ext_add_rssi_thresholds_handler(
    MtkRadioExt* self,
    MtkRadioExtRssiThresholdsFunc handler,
    void* user_data)
{
    return (G_LIKELY(self) && G_LIKELY(handler)) ? g_signal_connect(self,
        SIGNAL_RSSI_THRESHOLDS_NAME, G_CALLBACK(handler), user_data) : 0;
}

MTK_IMS_BEARER
mtk_radio_ext_get_ims_bearer(
    MtkRadioExt* self)
{
    return G_LIKELY(self) ? self->ims_bearer : MTK_IMS_BEARER_UNKNOWN;
}

gulong
mtk_radio_ext_add_ims_bearer_handler(
    MtkRadioExt* self,
    MtkRadioExtImsBearerFunc handler,
    void* user_data)
{
    return (G_LIKELY(self) && G_LIKELY(handler)) ? g_signal_connect(self,
        SIGNAL_IMS_BEARER_CHANGED_NAME, G_CALLBACK(handler), user_data) : 0;
}

/*==========================================================================*
 * Internals
 *==========================================================================*/

static
void
mtk_radio_ext_finalize(
    GObject* object)
{
    MtkRadioExt* self = THIS(object);

    dbus_ext_free(self->dbus);

    /* Pending requests need the clients to cancel their transactions */
    g_hash_table_destroy(self->requests);

    /*
     * The RIL may call our callback objects after we're gone: dropping
     * them takes their handler away.
     */
    gbinder_local_object_drop(self->ims_response);
    gbinder_local_object_drop(self->ims_indication);
    gbinder_local_object_drop(self->mtk_response);
    gbinder_local_object_drop(self->mtk_indication);
    gbinder_local_object_drop(self->atci_response);
    gbinder_local_object_drop(self->atci_indication);
    gbinder_local_object_drop(self->mwi_response);
    gbinder_local_object_drop(self->mwi_indication);
    gbinder_local_object_drop(self->voice_response);
    gbinder_local_object_drop(self->voice_indication);
    gbinder_client_unref(self->client);
    gbinder_client_unref(self->voice_client);
    gbinder_client_unref(self->modem_client);
    gbinder_remote_object_unref(self->remote);
    gbinder_remote_object_unref(self->voice_remote);
    gutil_idle_pool_unref(self->pool);
    g_free(self->slot);
    G_OBJECT_CLASS(PARENT_CLASS)->finalize(object);
}

static
void
mtk_radio_ext_init(
    MtkRadioExt* self)
{
    self->pool = gutil_idle_pool_new();
    self->requests = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL,
        mtk_radio_ext_request_destroy);
    mtk_util_ims_bearer_state_init(&self->ims_bearer_state);
}

static
void
mtk_radio_ext_class_init(
    MtkRadioExtClass* klass)
{
    G_OBJECT_CLASS(klass)->finalize = mtk_radio_ext_finalize;
    mtk_radio_ext_signals[SIGNAL_IMS_REG_STATUS_CHANGED] =
        g_signal_new(SIGNAL_IMS_REG_STATUS_CHANGED_NAME, G_OBJECT_CLASS_TYPE(klass),
            G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL, G_TYPE_NONE,
            1, G_TYPE_UINT);
    mtk_radio_ext_signals[SIGNAL_IMS_BEARER_CHANGED] =
        g_signal_new(SIGNAL_IMS_BEARER_CHANGED_NAME, G_OBJECT_CLASS_TYPE(klass),
            G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
    mtk_radio_ext_signals[SIGNAL_IMS_REGISTRATION_INFO_CHANGED] =
        g_signal_new(SIGNAL_IMS_REGISTRATION_INFO_CHANGED_NAME, G_OBJECT_CLASS_TYPE(klass),
            G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL, G_TYPE_NONE,
            2, G_TYPE_INT, G_TYPE_INT);
    mtk_radio_ext_signals[SIGNAL_ECONF] =
        g_signal_new(SIGNAL_ECONF_NAME, G_OBJECT_CLASS_TYPE(klass),
            G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL, G_TYPE_NONE,
            3, G_TYPE_UINT, G_TYPE_UINT, G_TYPE_BOOLEAN);
    mtk_radio_ext_signals[SIGNAL_CONF_INFO] =
        g_signal_new(SIGNAL_CONF_INFO_NAME, G_OBJECT_CLASS_TYPE(klass),
            G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL, G_TYPE_NONE,
            2, G_TYPE_POINTER, G_TYPE_POINTER);
    mtk_radio_ext_signals[SIGNAL_CALL_INFO] =
        g_signal_new(SIGNAL_CALL_INFO_NAME, G_OBJECT_CLASS_TYPE(klass),
            G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL, G_TYPE_NONE,
            4, G_TYPE_UINT, G_TYPE_UINT, G_TYPE_UINT, G_TYPE_STRING);
    mtk_radio_ext_signals[SIGNAL_SMS_STATUS_REPORT] =
        g_signal_new(SIGNAL_SMS_STATUS_REPORT_NAME, G_OBJECT_CLASS_TYPE(klass),
            G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL, G_TYPE_NONE,
            2, G_TYPE_POINTER, G_TYPE_UINT);
    mtk_radio_ext_signals[SIGNAL_NEW_SMS] =
        g_signal_new(SIGNAL_NEW_SMS_NAME, G_OBJECT_CLASS_TYPE(klass),
            G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL, G_TYPE_NONE,
            2, G_TYPE_POINTER, G_TYPE_UINT);
    mtk_radio_ext_signals[SIGNAL_LOCATION_REQUEST] =
        g_signal_new(SIGNAL_LOCATION_REQUEST_NAME, G_OBJECT_CLASS_TYPE(klass),
            G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL, G_TYPE_NONE,
            2, G_TYPE_STRING, G_TYPE_STRING);
    mtk_radio_ext_signals[SIGNAL_RSSI_THRESHOLDS] =
        g_signal_new(SIGNAL_RSSI_THRESHOLDS_NAME, G_OBJECT_CLASS_TYPE(klass),
            G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL, G_TYPE_NONE,
            3, G_TYPE_BOOLEAN, G_TYPE_POINTER, G_TYPE_UINT);
}

/*
 * Local Variables:
 * mode: C
 * c-basic-offset: 4
 * indent-tabs-mode: nil
 * End:
 */
