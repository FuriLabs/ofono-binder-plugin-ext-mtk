/*
 *  oFono - Open Source Telephony - binder based adaptation MTK plugin
 *
 *  Copyright (C) 2026 TheKit <thekit@disroot.org>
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

#include "mtk_radio_ext_priv.h"
#include "mtk_radio_ext_iface.h"
#include "mtk_util.h"

#include <string.h>

#include <ofono/log.h>
#include <ofono/misc.h>

static const char*
mtk_radio_ext_aidl_req_name(
    guint32 req,
    MTK_AIDL_INTERFACE aidl_iface)
{
    if (aidl_iface == MTK_AIDL_IMS) {
        switch (req) {
#define MTK_RADIO_REQ_AIDL_IMS_(offset, name, NAME) \
            case AIDL_FC(offset): return #name;
        MTK_RADIO_AIDL_IMS_CALL(MTK_RADIO_REQ_AIDL_IMS_)
#undef MTK_RADIO_REQ_AIDL_IMS_
        default:
            return NULL;
        }
    } else if (aidl_iface == MTK_AIDL_VOICE) {
        switch (req) {
#define MTK_RADIO_REQ_AIDL_VOICE_(offset, name, NAME) \
            case AIDL_FC(offset): return #name;
        MTK_RADIO_AIDL_VOICE_CALL(MTK_RADIO_REQ_AIDL_VOICE_)
#undef MTK_RADIO_REQ_AIDL_VOICE_
        default:
            return NULL;
        }
    }
    return NULL;
}

static const char*
mtk_radio_ext_aidl_resp_name(
    guint32 resp,
    MTK_AIDL_INTERFACE aidl_iface)
{
    if (aidl_iface == MTK_AIDL_IMS) {
        switch (resp) {
#define IMS_RADIO_RESP_AIDL_IMS_(offset, name, NAME) \
            case AIDL_FC(offset): return #name;
        MTK_RADIO_AIDL_IMS_RESP(IMS_RADIO_RESP_AIDL_IMS_)
#undef IMS_RADIO_RESP_AIDL_IMS_
        default:
            return NULL;
        }
    } else if (aidl_iface == MTK_AIDL_VOICE) {
        switch (resp) {
#define IMS_RADIO_RESP_AIDL_VOICE_(offset, name, NAME) \
            case AIDL_FC(offset): return #name;
        MTK_RADIO_AIDL_VOICE_RESP(IMS_RADIO_RESP_AIDL_VOICE_)
#undef IMS_RADIO_RESP_AIDL_VOICE_
        default:
            return NULL;
        }
    }
    return NULL;
}

static const char*
mtk_radio_ext_aidl_ind_name(
    guint32 ind,
    MTK_AIDL_INTERFACE aidl_iface)
{
    if (aidl_iface == MTK_AIDL_IMS) {
        switch (ind) {
#define IMS_RADIO_IND_AIDL_IMS_(offset, name, NAME) \
            case AIDL_FC(offset): return #name;
        MTK_RADIO_AIDL_IMS_IND(IMS_RADIO_IND_AIDL_IMS_)
#undef IMS_RADIO_IND_AIDL_IMS_
        default:
            return NULL;
        }
    } else if (aidl_iface == MTK_AIDL_VOICE) {
        switch (ind) {
#define IMS_RADIO_IND_AIDL_VOICE_(offset, name, NAME) \
            case AIDL_FC(offset): return #name;
        MTK_RADIO_AIDL_VOICE_IND(IMS_RADIO_IND_AIDL_VOICE_)
#undef IMS_RADIO_IND_AIDL_VOICE_
        default:
            return NULL;
        }
    }
    return NULL;
}

static void
mtk_radio_ext_aidl_set_wifi_enabled_args(
    GBinderWriter* args,
    va_list va)
{
    const char* ifname = va_arg(va, const char*);
    guint32 is_wifi_enabled = va_arg(va, guint32);
    /* WIFI_ENABLE_CAUSE, named isFlightModeOn in the interface */
    guint32 cause = va_arg(va, guint32);

    gbinder_writer_append_string16(args, ifname);
    gbinder_writer_append_int32(args, is_wifi_enabled);
    gbinder_writer_append_int32(args, cause);
}

static void
mtk_radio_ext_aidl_set_wifi_ip_address_args(
    GBinderWriter* args,
    va_list va)
{
    const char* ifname = va_arg(va, const char*);
    const char* ipv4_addr = va_arg(va, const char*);
    const char* ipv6_addr = va_arg(va, const char*);
    const char* ipv4_prefix_len = va_arg(va, const char*);
    const char* ipv6_prefix_len = va_arg(va, const char*);
    const char* ipv4_gateway = va_arg(va, const char*);
    const char* ipv6_gateway = va_arg(va, const char*);
    const char* dns_count = va_arg(va, const char*);
    const char* dns_servers = va_arg(va, const char*);
    const gboolean ipv6 = ipv6_addr[0] != 0;
    const char* data[] = {
        ifname,
        ipv4_addr,
        ipv6 ? ipv6_addr : "",
        ipv4_prefix_len,
        ipv6 ? ipv6_prefix_len : "",
        ipv4_gateway,
        ipv6 ? ipv6_gateway : "",
        dns_count,
        dns_servers
    };
    guint i;

    DBG("%s: %s/%s gateway %s, %s/%s gateway %s, %s DNS servers %s", ifname,
        ipv4_addr, ipv4_prefix_len, ipv4_gateway, ipv6 ? ipv6_addr : "-",
        ipv6 ? ipv6_prefix_len : "-", ipv6 ? ipv6_gateway : "-", dns_count,
        dns_servers);
    gbinder_writer_append_int32(args, G_N_ELEMENTS(data));
    for (i = 0; i < G_N_ELEMENTS(data); i++) {
        gbinder_writer_append_string16(args, data[i]);
    }
}

/* setWfcConfig(serial, setting, ifName, value, clientId) */
static void
mtk_radio_ext_aidl_wfc_config_args(
    GBinderWriter* args,
    va_list va)
{
    const gint32 setting = va_arg(va, gint32);
    const char* ifname = va_arg(va, const char*);
    const char* value = va_arg(va, const char*);

    gbinder_writer_append_int32(args, setting);
    gbinder_writer_append_string16(args, ifname);
    gbinder_writer_append_string16(args, value);
}

/* controlImsConferenceCallMember's arguments, clientId follows */
static void
mtk_radio_ext_aidl_conf_member_args(
    GBinderWriter* args,
    va_list va)
{
    const gint32 control = va_arg(va, gint32);
    const guint conf_id = va_arg(va, guint);
    const char* address = va_arg(va, const char*);
    const guint call_id = va_arg(va, guint);

    gbinder_writer_append_int32(args, control);
    gbinder_writer_append_int32(args, (gint32)conf_id);
    gbinder_writer_append_string16(args, address);
    gbinder_writer_append_int32(args, (gint32)call_id);
}

/* A String[], the way android.os.Parcel writes it */
static void
mtk_radio_ext_aidl_strings_args(
    GBinderWriter* args,
    va_list va)
{
    const char* const* data = va_arg(va, const char* const*);
    const guint count = va_arg(va, guint);
    guint i;

    gbinder_writer_append_int32(args, count);
    for (i = 0; i < count; i++) {
        gbinder_writer_append_string16(args, data[i] ? data[i] : "");
    }
}

static void
mtk_radio_ext_aidl_sms_ims_message(
    GBinderWriter* writer,
    const unsigned char* pdu,
    int tpdu_len)
{
    char* tpdu;
    gsize ims_initial_size;
    gsize gsm_initial_size;
    const gint32 tech = RADIO_TECH_FAMILY_3GPP;
    const gboolean retry = FALSE;
    const gint32 message_ref = 0;

    gbinder_writer_append_int32(writer, 1);
    ims_initial_size = gbinder_writer_bytes_written(writer);
    gbinder_writer_append_int32(writer, -1);

    gbinder_writer_append_int32(writer, tech);
    gbinder_writer_append_bool(writer, retry);
    gbinder_writer_append_int32(writer, message_ref);

    gbinder_writer_append_int32(writer, 0);
    gbinder_writer_append_int32(writer, 1);

    gbinder_writer_append_int32(writer, 1);
    gsm_initial_size = gbinder_writer_bytes_written(writer);
    gbinder_writer_append_int32(writer, -1);

    /* smscPdu: empty, as the HIDL message has it */
    gbinder_writer_append_string16(writer, "");

    tpdu = g_malloc(tpdu_len * 2 + 1);
    ofono_encode_hex(pdu, tpdu_len, tpdu);
    DBG("AIDL SMS PDU: %s", tpdu);
    gbinder_writer_append_string16(writer, tpdu);
    g_free(tpdu);

    gbinder_writer_overwrite_int32(writer, gsm_initial_size,
        (gint32)(gbinder_writer_bytes_written(writer) - gsm_initial_size));
    gbinder_writer_overwrite_int32(writer, ims_initial_size,
        (gint32)(gbinder_writer_bytes_written(writer) - ims_initial_size));
}

static gboolean
mtk_radio_ext_aidl_read_response_info(
    GBinderReader* reader,
    RadioResponseInfo* out)
{
    gint32 non_null = 0;
    guint32 psize = 0;

    if (gbinder_reader_read_int32(reader, &non_null) &&
        non_null &&
        gbinder_reader_read_uint32(reader, &psize) &&
        gbinder_reader_read_int32(reader, (gint32*)&out->type) &&
        gbinder_reader_read_int32(reader, (gint32*)&out->serial) &&
        gbinder_reader_read_int32(reader, (gint32*)&out->error)) {
        return TRUE;
    }
    return FALSE;
}

static gboolean
mtk_radio_ext_aidl_read_send_sms_result(
    const GBinderReader* args,
    guint* msg_ref,
    gint* error_code)
{
    GBinderReader reader;
    gint32 non_null = 0;
    guint32 psize = 0;
    gint32 ref = 0;
    gint32 err = 0;
    char* ack_pdu;

    gbinder_reader_copy(&reader, args);
    if (!gbinder_reader_read_int32(&reader, &non_null) || !non_null ||
        !gbinder_reader_read_uint32(&reader, &psize) ||
        !gbinder_reader_read_int32(&reader, &ref)) {
        return FALSE;
    }
    ack_pdu = gbinder_reader_read_string16(&reader);
    g_free(ack_pdu);
    if (!gbinder_reader_read_int32(&reader, &err)) {
        return FALSE;
    }
    *msg_ref = ref;
    *error_code = err;
    return TRUE;
}

static MTK_AIDL_INTERFACE
mtk_radio_ext_aidl_response_aidl_iface(
    const char* iface_name)
{
    if (g_str_equal(iface_name, MTK_RADIO_AIDL_VOICE_RESPONSE)) {
        return MTK_AIDL_VOICE;
    }
    if (g_str_equal(iface_name, MTK_RADIO_AIDL_IMS_RESPONSE) ||
        g_str_equal(iface_name, MTK_RADIO_AIDL_MWI_RESPONSE)) {
        /* MWI is a part of IMtkRadioExIms, and acknowledged there */
        return MTK_AIDL_IMS;
    }
    // Should not be reached
    return MTK_AIDL_NONE;
}

static gboolean
mtk_radio_ext_aidl_handle_indication(
    const MtkRadioExtIface* iface,
    const char* iface_name,
    guint code,
    GBinderReader* args,
    int* status,
    void* user_data,
    MtkRadioExtDispatchImsIndFunc dispatch)
{
    if (g_str_equal(iface_name, iface->ims_indication_iface)) {
        guint type;
        if (gbinder_reader_read_uint32(args, &type)) {
            IMS_RADIO_IND ind_id = -1;
            for (int i = 0; i < IMS_RADIO_IND_COUNT; i++) {
                if (iface->ind_codes[i] == (gint32)code) { ind_id = i; break; }
            }
            if ((gint32)ind_id >= 0) {
                dispatch(user_data, ind_id, args);
            } else {
                DBG("Unhandled IMtkRadioExIms indication, code: %u", code);
            }
        } else {
            DBG("Failed to decode IMtkRadioExIms indication %s %u", iface_name, code);
            *status = GBINDER_STATUS_FAILED;
        }
        return TRUE;
    }

    if (g_str_equal(iface_name, iface->voice_indication_iface)) {
        guint type;
        if (gbinder_reader_read_uint32(args, &type)) {
            MTK_RADIO_VOICE_IND voice_ind_id = -1;
            for (int i = 0; i < MTK_RADIO_VOICE_IND_COUNT; i++) {
                if (iface->voice_ind_codes[i] == (gint32)code) { voice_ind_id = i; break; }
            }
            if ((gint32)voice_ind_id >= 0) {
                IMS_RADIO_IND ind_id = -1;

                switch (voice_ind_id) {
                case MTK_RADIO_VOICE_IND_INCOMING_CALL_INDICATION:
                    ind_id = IMS_RADIO_IND_INCOMING_CALL_INDICATION;
                    break;
                default:
                    break;
                }

                if ((gint32)ind_id >= 0) {
                    dispatch(user_data, ind_id, args);
                }
            } else {
                DBG("Unhandled IMtkRadioExVoice indication, code: %u", code);
            }
        } else {
            DBG("Failed to decode IMtkRadioExVoice indication %s %u", iface_name, code);
            *status = GBINDER_STATUS_FAILED;
        }
        return TRUE;
    }

    DBG("Unexpected AIDL indication %s %u", iface_name, code);
    *status = GBINDER_STATUS_FAILED;
    return TRUE;
}


/* An array count, at most one element per 4 bytes left */
static
gboolean
mtk_radio_ext_aidl_read_count(
    GBinderReader* reader,
    gint32* count)
{
    return gbinder_reader_read_int32(reader, count) && *count > 0 &&
        (gsize)*count <= gbinder_reader_bytes_remaining(reader) / 4;
}

/* A String[] or an int[], whose count may be 0 (or -1, null) */
static
gboolean
mtk_radio_ext_aidl_read_array_count(
    GBinderReader* reader,
    guint* count)
{
    gint32 n;

    if (gbinder_reader_read_int32(reader, &n) && n >= 0 &&
        (gsize)n <= gbinder_reader_bytes_remaining(reader) / 4) {
        *count = (guint)n;
        return TRUE;
    }
    return FALSE;
}

static char**
mtk_radio_ext_aidl_read_strings(
    GBinderReader* reader)
{
    guint count, i;
    char** strv;

    if (!mtk_radio_ext_aidl_read_array_count(reader, &count)) {
        return NULL;
    }
    strv = g_new0(char*, count + 1);
    for (i = 0; i < count; i++) {
        strv[i] = gbinder_reader_read_string16(reader);
        if (!strv[i]) {
            strv[i] = g_strdup("");
        }
    }
    return strv;
}

static gint32*
mtk_radio_ext_aidl_read_ints(
    GBinderReader* reader,
    guint* count)
{
    guint n, i;
    gint32* values;

    *count = 0;
    if (!mtk_radio_ext_aidl_read_array_count(reader, &n)) {
        return NULL;
    }
    values = g_new(gint32, n + 1);
    for (i = 0; i < n; i++) {
        if (!gbinder_reader_read_int32(reader, values + i)) {
            g_free(values);
            return NULL;
        }
    }
    *count = n;
    return values;
}

static const IncomingCallNotification*
mtk_radio_ext_aidl_read_incoming_call_notification(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    gint32 non_null = 0;
    guint32 psize = 0;
    char* callId;
    char* number;
    char* type;
    char* callMode;
    char* seqNo;
    char* redirectNumber;
    char* toNumber;
    IncomingCallNotification* n;

    gbinder_reader_copy(&reader, args);
    if (!gbinder_reader_read_int32(&reader, &non_null) ||
        !non_null ||
        !gbinder_reader_read_uint32(&reader, &psize)) {
        DBG("%s: failed to read AIDL IncomingCallNotification header", self->slot);
        return NULL;
    }

    callId = gbinder_reader_read_string16(&reader);
    number = gbinder_reader_read_string16(&reader);
    type = gbinder_reader_read_string16(&reader);
    callMode = gbinder_reader_read_string16(&reader);
    seqNo = gbinder_reader_read_string16(&reader);
    redirectNumber = gbinder_reader_read_string16(&reader);
    toNumber = gbinder_reader_read_string16(&reader);
    if (!callId) {
        DBG("%s: failed to parse AIDL IncomingCallNotification fields", self->slot);
        g_free(number);
        g_free(type);
        g_free(callMode);
        g_free(seqNo);
        g_free(redirectNumber);
        g_free(toNumber);
        return NULL;
    }

    DBG("%s: IncomingCallNotification callId:%s number:%s type:%s\n"
        "callMode:%s seqNo:%s redirectNumber:%s toNumber:%s",
        self->slot,
        callId ? callId : "",
        number ? number : "",
        type ? type : "",
        callMode ? callMode : "",
        seqNo ? seqNo : "",
        redirectNumber ? redirectNumber : "",
        toNumber ? toNumber : "");

    n = g_new0(IncomingCallNotification, 1);
    n->callId.data.str = callId;
    n->callId.len = strlen(callId);
    n->number.data.str = number;
    n->number.len = number ? strlen(number) : 0;
    n->type.data.str = type;
    n->type.len = type ? strlen(type) : 0;
    n->callMode.data.str = callMode;
    n->callMode.len = callMode ? strlen(callMode) : 0;
    n->seqNo.data.str = seqNo;
    n->seqNo.len = seqNo ? strlen(seqNo) : 0;
    n->redirectNumber.data.str = redirectNumber;
    n->redirectNumber.len = redirectNumber ? strlen(redirectNumber) : 0;
    n->toNumber.data.str = toNumber;
    n->toNumber.len = toNumber ? strlen(toNumber) : 0;

    gutil_idle_pool_add(self->pool, n, g_free);
    gutil_idle_pool_add(self->pool, callId, g_free);
    gutil_idle_pool_add(self->pool, number, g_free);
    gutil_idle_pool_add(self->pool, type, g_free);
    gutil_idle_pool_add(self->pool, callMode, g_free);
    gutil_idle_pool_add(self->pool, seqNo, g_free);
    gutil_idle_pool_add(self->pool, redirectNumber, g_free);
    gutil_idle_pool_add(self->pool, toNumber, g_free);
    return n;
}

static char**
mtk_radio_ext_aidl_read_string_array(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    gint32 count = 0;
    char** data = NULL;

    gbinder_reader_copy(&reader, args);
    if (mtk_radio_ext_aidl_read_count(&reader, &count)) {
        data = g_new0(char*, count + 1);
        for (int i = 0; i < count; i++) {
            data[i] = gbinder_reader_read_string16(&reader);
            if (!data[i]) {
                data[i] = g_strdup("");
            }
        }
    }
    return data;
}

static char**
mtk_radio_ext_aidl_read_string_list(
    MtkRadioExt* self,
    const GBinderReader* args,
    guint count)
{
    GBinderReader reader;
    char** data = g_new0(char*, count + 1);

    gbinder_reader_copy(&reader, args);
    for (guint i = 0; i < count; i++) {
        data[i] = gbinder_reader_read_string16(&reader);
        if (!data[i]) {
            data[i] = g_strdup("");
        }
    }
    return data;
}

static gint32*
mtk_radio_ext_aidl_read_int_array(
    MtkRadioExt* self,
    const GBinderReader* args,
    gsize* count)
{
    GBinderReader reader;
    gint32 acount = 0;
    gint32* data = NULL;

    gbinder_reader_copy(&reader, args);
    *count = 0;
    if (mtk_radio_ext_aidl_read_count(&reader, &acount)) {
        data = g_new0(gint32, acount);
        for (gint32 i = 0; i < acount; i++) {
            if (!gbinder_reader_read_int32(&reader, &data[i])) {
                g_free(data);
                return NULL;
            }
        }
        *count = acount;
    }
    return data;
}

static const ImsRegStatusInfo*
mtk_radio_ext_aidl_read_ims_reg_status_info(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    ImsRegStatusInfo* info;
    gint32 non_null = 0;
    guint32 psize = 0;
    char* uri;
    char* error_msg;

    gbinder_reader_copy(&reader, args);
    if (!gbinder_reader_read_int32(&reader, &non_null) ||
        !non_null ||
        !gbinder_reader_read_uint32(&reader, &psize)) {
        DBG("%s: failed to parse AIDL ImsRegStatusInfo header", self->slot);
        return NULL;
    }

    info = g_new0(ImsRegStatusInfo, 1);
    gbinder_reader_read_int32(&reader, (gint32*)&info->report_type);
    gbinder_reader_read_int32(&reader, (gint32*)&info->account_id);
    gbinder_reader_read_int32(&reader, (gint32*)&info->expire_time);
    gbinder_reader_read_int32(&reader, (gint32*)&info->error_code);
    uri = gbinder_reader_read_string16(&reader);
    error_msg = gbinder_reader_read_string16(&reader);

    info->uri.data.str = uri ? uri : "";
    info->uri.len = uri ? strlen(uri) : 0;
    info->error_msg.data.str = error_msg ? error_msg : "";
    info->error_msg.len = error_msg ? strlen(error_msg) : 0;

    DBG("%s: ImsRegStatusInfo report_type:%d account_id:%d"
        " expire_time:%d error_code:%d uri:%s error_msg:%s",
        self->slot,
        info->report_type,
        info->account_id,
        info->expire_time,
        info->error_code,
        info->uri.data.str,
        info->error_msg.data.str);

    gutil_idle_pool_add(self->pool, info, g_free);
    if (uri) gutil_idle_pool_add(self->pool, uri, g_free);
    if (error_msg) gutil_idle_pool_add(self->pool, error_msg, g_free);
    return info;
}

static gboolean
mtk_radio_ext_aidl_handle_incoming_call_indication(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    const IncomingCallNotification* notification =
        mtk_radio_ext_aidl_read_incoming_call_notification(self, args);

    if (notification) {
        mtk_radio_ext_submit_call_indication(self, notification);
    }
    return TRUE;
}

static gboolean
mtk_radio_ext_aidl_handle_call_info_indication(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    char** data = mtk_radio_ext_aidl_read_string_array(self, args);

    MtkUtilCallInfo info;

    if (mtk_util_parse_call_info(data, &info)) {
        mtk_radio_ext_emit_call_info(self, info.call_id, info.msg_type,
            info.call_mode, info.number);
    } else {
        DBG("%s: failed to parse callInfoIndication data", self->slot);
    }
    g_strfreev(data);
    return TRUE;
}

static gboolean
mtk_radio_ext_aidl_handle_ims_reg_status_report(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    const ImsRegStatusInfo* info =
        mtk_radio_ext_aidl_read_ims_reg_status_info(self, args);

    if (info) {
        mtk_radio_ext_emit_ims_reg_status(self, info->report_type);
    } else {
        DBG("%s: failed to parse imsRegStatusReport", self->slot);
    }
    return TRUE;
}

static gboolean
mtk_radio_ext_aidl_handle_ims_cfg_config_changed(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    int phone_id = 0;
    char* config_id;
    char* value;

    gbinder_reader_copy(&reader, args);
    gbinder_reader_read_int32(&reader, &phone_id);
    config_id = gbinder_reader_read_string16(&reader);
    value = gbinder_reader_read_string16(&reader);
    DBG("%s: IMS Config changed (imsCfgConfigChanged): phone id: %d, config id: %s, value: %s",
        self->slot, phone_id, config_id ? config_id : "", value ? value : "");
    g_free(config_id);
    g_free(value);
    return TRUE;
}

static gboolean
mtk_radio_ext_aidl_handle_ims_reg_info_ind(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    gsize count = 0;
    gint32* vals = mtk_radio_ext_aidl_read_int_array(self, args, &count);

    if (vals && count >= 7) {
        DBG("%s: IMS registration info indication (imsRegInfoInd):"
            " reg state: %d, reg type: %d, ext info: %d, dereg cause: %d,"
            " ims retry: %d, rat: %d, sip uri type: %d",
            self->slot, vals[0], vals[1], vals[2], vals[3], vals[4], vals[5], vals[6]);
        mtk_radio_ext_handle_eireg(self, vals, count);
        g_free(vals);
    } else {
        DBG("%s: failed to parse imsRegInfoInd AIDL data", self->slot);
        g_free(vals);
    }
    return TRUE;
}

static gboolean
mtk_radio_ext_aidl_handle_sip_call_progress_indicator(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    char** data = mtk_radio_ext_aidl_read_string_list(self, args, 6);

    DBG("%s: SIP Call progress indicator (sipCallProgressIndicator): call id: %s, dir: %s,"
        " SIP message type: %s, method: %s, response code: %s, reason text: %s",
        self->slot, data[0], data[1], data[2], data[3], data[4], data[5]);
    g_strfreev(data);
    return TRUE;
}

static gboolean
mtk_radio_ext_aidl_handle_video_capability_indicator(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    char** data = mtk_radio_ext_aidl_read_string_list(self, args, 3);

    DBG("%s: Video capability indicator (videoCapabilityIndicator): call id: %s,"
        " local video capability: %s, remote video capability: %s",
        self->slot, data[0], data[1], data[2]);
    g_strfreev(data);
    return TRUE;
}

static gboolean
mtk_radio_ext_aidl_handle_on_xui(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    char** data = mtk_radio_ext_aidl_read_string_list(self, args, 3);

    DBG("%s: XUI (onXui): account id: %s, broadcast flag: %s, xui info: %s",
        self->slot, data[0], data[1], data[2]);
    g_strfreev(data);
    return TRUE;
}

static gboolean
mtk_radio_ext_aidl_handle_sip_reg_info_ind(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    int account_id = 0;
    int response_code = 0;
    gint32 count = 0;
    char** data = NULL;

    gbinder_reader_copy(&reader, args);
    gbinder_reader_read_int32(&reader, &account_id);
    gbinder_reader_read_int32(&reader, &response_code);
    if (mtk_radio_ext_aidl_read_count(&reader, &count)) {
        data = g_new0(char*, count + 1);
        for (int i = 0; i < count; i++) {
            data[i] = gbinder_reader_read_string16(&reader);
            if (!data[i]) {
                data[i] = g_strdup("");
            }
        }
    }

    if (data && g_strv_length(data) >= 5) {
        DBG("%s: SIP Registration info indication (sipRegInfoInd):"
            " account id: %d, response code: %d, direction: %s, msg type: %s, method: %s, reason phrase: %s, warn text: %s",
            self->slot, account_id, response_code,
            data[0], data[1], data[2], data[3], data[4]);
    } else {
        DBG("%s: failed to parse sipRegInfoInd data", self->slot);
    }
    g_strfreev(data);
    return TRUE;
}

static gboolean
mtk_radio_ext_aidl_handle_rtt_capability_indication(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    int call_id = 0, local_cap = 0, remote_cap = 0, local_status = 0, remote_status = 0;

    gbinder_reader_copy(&reader, args);
    gbinder_reader_read_int32(&reader, &call_id);
    gbinder_reader_read_int32(&reader, &local_cap);
    gbinder_reader_read_int32(&reader, &remote_cap);
    gbinder_reader_read_int32(&reader, &local_status);
    gbinder_reader_read_int32(&reader, &remote_status);

    DBG("%s: RTT Capability (rttCapabilityIndication): call id: %d, local capability: %d,"
        " remote capability: %d, local status: %d, remote status: %d",
        self->slot, call_id, local_cap, remote_cap, local_status, remote_status);
    return TRUE;
}

static gboolean
mtk_radio_ext_aidl_handle_send_vops_indication(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    int vops = 0;

    gbinder_reader_copy(&reader, args);
    gbinder_reader_read_int32(&reader, &vops);
    DBG("%s: VoPS Indication (sendVopsIndication): VoPS: %d", self->slot, vops);
    return TRUE;
}

static gboolean
mtk_radio_ext_aidl_handle_on_volte_subscription(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    int status = 0;

    gbinder_reader_copy(&reader, args);
    gbinder_reader_read_int32(&reader, &status);
    DBG("%s: VoLTE Subscription (onVolteSubscription): status: %d (%s)", self->slot, status,
        status == 1 ? "VoLTE card" : (status == 2 ? "non VoLTE card" : "Unknown"));
    return TRUE;
}

static gboolean
mtk_radio_ext_aidl_handle_call_rat_indication(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    int domain = 0;
    int rat = 0;

    gbinder_reader_copy(&reader, args);
    gbinder_reader_read_int32(&reader, &domain);
    gbinder_reader_read_int32(&reader, &rat);
    DBG("%s: Call RAT (callRatIndication): domain: %d (%s), rat: %d (%s)", self->slot,
        domain, domain == 0 ? "CS" : (domain == 1 ? "IMS" : "Unknown"),
        rat, rat == 1 ? "LTE" : (rat == 2 ? "Wifi" : "Unknown"));
    mtk_radio_ext_handle_call_rat(self, domain, rat);
    return TRUE;
}

static gboolean
mtk_radio_ext_aidl_handle_econf_result(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    /* confCallId, op, num, result, cause, joinedCallId */
    char** data = mtk_radio_ext_aidl_read_string_list(self, args, 6);

    mtk_radio_ext_emit_econf(self, data[0], data[1], data[3], data[5]);
    g_strfreev(data);
    return TRUE;
}

/*
 * imsConferenceInfoIndication(int, ImsConfParticipant[]): each party is a
 * non-null marker and a parcelable, its size in front, holding user_addr,
 * end_point, entity, display_text and status. A list that doesn't parse to
 * the end is dropped: a partial one would end calls that are still up.
 */
static gboolean
mtk_radio_ext_aidl_handle_conf_info(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    guint count = 0, n = 0, i;
    char** addrs;
    char** statuses;

    gbinder_reader_copy(&reader, args);
    if (!mtk_radio_ext_aidl_read_array_count(&reader, &count)) {
        DBG("%s: failed to parse imsConferenceInfoIndication", self->slot);
        return TRUE;
    }
    addrs = g_new0(char*, count + 1);
    statuses = g_new0(char*, count + 1);
    for (i = 0; i < count; i++) {
        gint32 non_null = 0, size = 0;
        gsize start, used;
        char* field[5];

        if (!gbinder_reader_read_int32(&reader, &non_null)) {
            break;
        }
        if (!non_null) {
            continue;
        }
        start = gbinder_reader_bytes_read(&reader);
        if (!gbinder_reader_read_int32(&reader, &size) || size < 4) {
            break;
        }
        for (guint k = 0; k < G_N_ELEMENTS(field); k++) {
            field[k] = gbinder_reader_read_string16(&reader);
        }
        addrs[n] = field[0];
        statuses[n] = field[4];
        n++;
        g_free(field[1]);
        g_free(field[2]);
        g_free(field[3]);

        /* Fields a later version may have added */
        used = gbinder_reader_bytes_read(&reader) - start;
        if (used > (gsize)size) {
            break;
        }
        for (; used + 4 <= (gsize)size; used += 4) {
            gint32 skip;

            if (!gbinder_reader_read_int32(&reader, &skip)) {
                break;
            }
        }
        if (used != (gsize)size) {
            break;
        }
    }
    if (i == count) {
        mtk_radio_ext_emit_conf_info(self, (const char* const*)addrs,
            (const char* const*)statuses, n);
    } else {
        DBG("%s: malformed imsConferenceInfoIndication", self->slot);
    }
    for (i = 0; i <= count; i++) {
        g_free(addrs[i]);
        g_free(statuses[i]);
    }
    g_free(addrs);
    g_free(statuses);
    return TRUE;
}

static gboolean
mtk_radio_ext_aidl_handle_ims_registration_info(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    int register_state = 0;
    int capability = 0;

    gbinder_reader_copy(&reader, args);
    gbinder_reader_read_int32(&reader, &register_state);
    gbinder_reader_read_int32(&reader, &capability);
    DBG("%s: IMS Registration info (imsRegistrationInfo): register state: %d, capability: %d",
        self->slot, register_state, capability);
    mtk_radio_ext_emit_ims_registration_info(self, register_state, capability);
    return TRUE;
}

static gboolean
mtk_radio_ext_aidl_handle_speech_codec_info_indication(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    int info = 0;

    gbinder_reader_copy(&reader, args);
    gbinder_reader_read_int32(&reader, &info);
    DBG("%s: Speech codec info (speechCodecInfoIndication): %d", self->slot, info);
    return TRUE;
}

static gboolean
mtk_radio_ext_aidl_handle_ims_cfg_feature_changed(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    int phone_id = 0;
    int feature_id = 0;
    int value = 0;

    gbinder_reader_copy(&reader, args);
    gbinder_reader_read_int32(&reader, &phone_id);
    gbinder_reader_read_int32(&reader, &feature_id);
    gbinder_reader_read_int32(&reader, &value);
    DBG("%s: IMS Feature changed (imsCfgFeatureChanged): phone id: %d, feature id: %d, value: %d",
        self->slot, phone_id, feature_id, value);
    return TRUE;
}

static gboolean
mtk_radio_ext_aidl_handle_ims_bearer_state_notify(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    gint32 aid = 0;
    gint32 action = 0;
    char* capability;

    gbinder_reader_copy(&reader, args);
    if (!gbinder_reader_read_int32(&reader, &aid) ||
        !gbinder_reader_read_int32(&reader, &action)) {
        return FALSE;
    }
    capability = gbinder_reader_read_string16(&reader);
    DBG("%s: IMS bearer (imsBearerStateNotify): aid: %d, action: %d (%s), type: %s",
        self->slot, aid, action, action ? "activate" : "deactivate",
        capability ? capability : "");
    g_free(capability);

    mtk_radio_ext_ims_bearer_state_confirm(self, aid, action);
    return TRUE;
}

static gboolean
mtk_radio_ext_aidl_handle_sms_status_report(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    /* newSmsStatusReportEx(int type, byte[] pdu) */
    GBinderReader reader;
    const void* pdu;
    gsize count = 0;

    gbinder_reader_copy(&reader, args);
    pdu = gbinder_reader_read_byte_array(&reader, &count);
    if (pdu && count) {
        mtk_radio_ext_emit_sms_status_report(self, pdu, (guint)count);
    } else {
        DBG("%s: failed to parse newSmsStatusReportEx", self->slot);
    }
    return TRUE;
}

static gboolean
mtk_radio_ext_aidl_handle_new_sms(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    /* newSmsEx(int type, byte[] pdu), the SMSC address and the TPDU */
    GBinderReader reader;
    const void* pdu;
    gsize count = 0;

    gbinder_reader_copy(&reader, args);
    pdu = gbinder_reader_read_byte_array(&reader, &count);
    if (pdu && count) {
        DBG("%s: newSmsEx, %u bytes", self->slot, (guint)count);
        mtk_radio_ext_emit_new_sms(self, pdu, (guint)count);
    } else {
        /* Nobody can take it, so don't leave the modem waiting for us */
        ofono_warn("%s: failed to parse newSmsEx", self->slot);
        mtk_radio_ext_ack_incoming_sms(self, FALSE);
    }
    return TRUE;
}

static gboolean
mtk_radio_ext_aidl_handle_ims_indication(
    MtkRadioExt* self,
    IMS_RADIO_IND ind_id,
    const GBinderReader* args)
{
    switch (ind_id) {
    case IMS_RADIO_IND_INCOMING_CALL_INDICATION:
        return mtk_radio_ext_aidl_handle_incoming_call_indication(self, args);
    case IMS_RADIO_IND_CALL_INFO_INDICATION:
        return mtk_radio_ext_aidl_handle_call_info_indication(self, args);
    case IMS_RADIO_IND_NEW_SMS_STATUS_REPORT_EX:
        return mtk_radio_ext_aidl_handle_sms_status_report(self, args);
    case IMS_RADIO_IND_NEW_SMS_EX:
        return mtk_radio_ext_aidl_handle_new_sms(self, args);
    case IMS_RADIO_IND_IMS_REG_STATUS_REPORT:
        return mtk_radio_ext_aidl_handle_ims_reg_status_report(self, args);
    case IMS_RADIO_IND_IMS_CFG_CONFIG_CHANGED:
        return mtk_radio_ext_aidl_handle_ims_cfg_config_changed(self, args);
    case IMS_RADIO_IND_IMS_REG_INFO_IND:
        return mtk_radio_ext_aidl_handle_ims_reg_info_ind(self, args);
    case IMS_RADIO_IND_SIP_CALL_PROGRESS_INDICATOR:
        return mtk_radio_ext_aidl_handle_sip_call_progress_indicator(self, args);
    case IMS_RADIO_IND_VIDEO_CAPABILITY_INDICATOR:
        return mtk_radio_ext_aidl_handle_video_capability_indicator(self, args);
    case IMS_RADIO_IND_ON_XUI:
        return mtk_radio_ext_aidl_handle_on_xui(self, args);
    case IMS_RADIO_IND_SIP_REG_INFO_IND:
        return mtk_radio_ext_aidl_handle_sip_reg_info_ind(self, args);
    case IMS_RADIO_IND_RTT_CAPABILITY_INDICATION:
        return mtk_radio_ext_aidl_handle_rtt_capability_indication(self, args);
    case IMS_RADIO_IND_SEND_VOPS_INDICATION:
        return mtk_radio_ext_aidl_handle_send_vops_indication(self, args);
    case IMS_RADIO_IND_ON_VOLTE_SUBSCRIPTION:
        return mtk_radio_ext_aidl_handle_on_volte_subscription(self, args);
    case IMS_RADIO_IND_CALL_RAT_INDICATION:
        return mtk_radio_ext_aidl_handle_call_rat_indication(self, args);
    case IMS_RADIO_IND_IMS_REGISTRATION_INFO:
        return mtk_radio_ext_aidl_handle_ims_registration_info(self, args);
    case IMS_RADIO_IND_ECONF_RESULT_INDICATION:
        return mtk_radio_ext_aidl_handle_econf_result(self, args);
    case IMS_RADIO_IND_IMS_CONFERENCE_INFO_INDICATION:
        return mtk_radio_ext_aidl_handle_conf_info(self, args);
    case IMS_RADIO_IND_SPEECH_CODEC_INFO_INDICATION:
        return mtk_radio_ext_aidl_handle_speech_codec_info_indication(self, args);
    case IMS_RADIO_IND_IMS_CFG_FEATURE_CHANGED:
        return mtk_radio_ext_aidl_handle_ims_cfg_feature_changed(self, args);
    case IMS_RADIO_IND_IMS_BEARER_STATE_NOTIFY:
        return mtk_radio_ext_aidl_handle_ims_bearer_state_notify(self, args);
    default:
        return FALSE;
    }
}

#define MAP_AIDL_IMS_REQ(offset, name, NAME) [MTK_RADIO_REQ_##NAME] = AIDL_FC(offset),
#define MAP_AIDL_IMS_RESP(offset, name, NAME) [IMS_RADIO_RESP_##NAME] = AIDL_FC(offset),
#define MAP_AIDL_IMS_IND(offset, name, NAME) [IMS_RADIO_IND_##NAME] = AIDL_FC(offset),
#define MAP_AIDL_VOICE_REQ(offset, name, NAME) [MTK_RADIO_VOICE_REQ_##NAME] = AIDL_FC(offset),
#define MAP_AIDL_VOICE_RESP(offset, name, NAME) [MTK_RADIO_VOICE_RESP_##NAME] = AIDL_FC(offset),
#define MAP_AIDL_VOICE_IND(offset, name, NAME) [MTK_RADIO_VOICE_IND_##NAME] = AIDL_FC(offset),
#define MAP_AIDL_MWI_IND(offset, NAME) [MTK_RADIO_MWI_IND_##NAME] = AIDL_FC(offset),

static
GBinderLocalReply*
mtk_radio_ext_aidl_atci_response(
    GBinderLocalObject* obj,
    GBinderRemoteRequest* req,
    guint code,
    guint flags,
    int* status,
    void* user_data)
{
    MtkRadioExt* self = user_data;
    RadioResponseInfo info;
    GBinderReader reader;
    gint32 non_null = 0;
    guint32 size = 0;
    const void* data;
    gsize len = 0;

    /* sendAtciResponse(RadioResponseInfo info, byte[] data) */
    gbinder_remote_request_init_reader(req, &reader);
    if (code != MTK_RADIO_AIDL_ATCI_RESP_SEND_ATCI_RESPONSE ||
        !gbinder_reader_read_int32(&reader, &non_null) || !non_null ||
        !gbinder_reader_read_uint32(&reader, &size) || size < 16 ||
        !gbinder_reader_read_int32(&reader, (gint32*)&info.type) ||
        !gbinder_reader_read_int32(&reader, (gint32*)&info.serial) ||
        !gbinder_reader_read_int32(&reader, (gint32*)&info.error)) {
        DBG("%s: failed to parse sendAtciResponse", self->slot);
        *status = GBINDER_STATUS_FAILED;
        return NULL;
    }

    /* The size counts itself, skip whatever a newer RadioResponseInfo has */
    for (size -= 16; size >= 4; size -= 4) {
        gint32 skip;

        if (!gbinder_reader_read_int32(&reader, &skip)) {
            break;
        }
    }

    if (info.type == RADIO_RESP_SOLICITED_ACK_EXP) {
        const gint32 ack = MTK_RADIO_AIDL_MODEM_REQ_RESPONSE_ACKNOWLEDGEMENT_MTK;
        GBinderLocalRequest* ack_req =
            gbinder_client_new_request2(self->modem_client, ack);

        gbinder_client_transact(self->modem_client, ack,
            GBINDER_TX_FLAG_ONEWAY, ack_req, NULL, NULL, NULL);
        gbinder_local_request_unref(ack_req);
    }

    data = gbinder_reader_read_byte_array(&reader, &len);
    if (!dbus_ext_handle_atci_response(self->dbus, info.serial,
        info.error == RADIO_ERROR_NONE, data, len)) {
        DBG("Failed to handle ATCI response through D-Bus extension");
        *status = GBINDER_STATUS_FAILED;
    } else {
        *status = GBINDER_STATUS_OK;
    }
    return NULL;
}

static
GBinderLocalReply*
mtk_radio_ext_aidl_atci_indication(
    GBinderLocalObject* obj,
    GBinderRemoteRequest* req,
    guint code,
    guint flags,
    int* status,
    void* user_data)
{
    /* ATCI indications aren't of interest */
    return NULL;
}

static
gboolean
mtk_radio_ext_aidl_dispatch_at_command(
    MtkRadioExt* self,
    guint32 serial,
    const char* command)
{
    const gint32 code = MTK_RADIO_AIDL_MODEM_REQ_SEND_ATCI_REQUEST;
    const gsize len = strlen(command);
    GBinderLocalRequest* req;
    GBinderWriter writer;
    int status;

    /* A byte[] takes an int32 length */
    if (!self->modem_client || len > G_MAXINT32) {
        return FALSE;
    }

    /* sendAtciRequest(int serial, byte[] data), and the client id */
    req = gbinder_client_new_request2(self->modem_client, code);
    gbinder_local_request_init_writer(req, &writer);
    gbinder_writer_append_int32(&writer, serial);
    gbinder_writer_append_byte_array(&writer, command, (gint32)len);
    gbinder_writer_append_int32(&writer, MTK_AIDL_CLIENT_SLOT);
    status = gbinder_client_transact_sync_oneway(self->modem_client, code,
        req);
    if (status != GBINDER_STATUS_OK) {
        DBG("Failed to send AT command %d", status);
    }
    gbinder_local_request_unref(req);
    return status == GBINDER_STATUS_OK;
}

static
void
mtk_radio_ext_aidl_init_atci(
    MtkRadioExt* self,
    GBinderServiceManager* sm)
{
    const gint32 code = MTK_RADIO_AIDL_MODEM_REQ_SET_RESPONSE_FUNCTIONS_FOR_ATCI;
    char* fqname = g_strconcat(MTK_RADIO_AIDL_MODEM, "/", self->slot, NULL);
    GBinderRemoteObject* modem = /* autoreleased */
        gbinder_servicemanager_get_service_sync(sm, fqname, NULL);
    GBinderLocalRequest* req;
    GBinderWriter writer;
    int status = 0;

    g_free(fqname);
    if (!modem) {
        DBG("%s: no AIDL modem service, no AT commands", self->slot);
        return;
    }

    self->modem_client = gbinder_client_new(modem, MTK_RADIO_AIDL_MODEM);
    self->atci_response = gbinder_servicemanager_new_local_object(sm,
        MTK_RADIO_AIDL_ATCI_RESPONSE, mtk_radio_ext_aidl_atci_response, self);
    self->atci_indication = gbinder_servicemanager_new_local_object(sm,
        MTK_RADIO_AIDL_ATCI_INDICATION, mtk_radio_ext_aidl_atci_indication,
        self);
    gbinder_local_object_set_stability(self->atci_response,
        GBINDER_STABILITY_VENDOR);
    gbinder_local_object_set_stability(self->atci_indication,
        GBINDER_STABILITY_VENDOR);

    /* setResponseFunctionsForAtci(IAtciResponse, IAtciIndication) */
    req = gbinder_client_new_request2(self->modem_client, code);
    gbinder_local_request_init_writer(req, &writer);
    gbinder_writer_append_local_object(&writer, self->atci_response);
    gbinder_writer_append_local_object(&writer, self->atci_indication);
    gbinder_remote_reply_unref(gbinder_client_transact_sync_reply(
        self->modem_client, code, req, &status));
    gbinder_local_request_unref(req);
    DBG("AIDL setResponseFunctionsForAtci status %d", status);

    self->dbus = dbus_ext_init(self, self->slot);
    if (!self->dbus) {
        DBG("Failed to initialize D-Bus extension for slot %s", self->slot);
    }

    /* Register AT command dispatch function */
    dbus_ext_register_dispatch_func(self->dbus,
        mtk_radio_ext_aidl_dispatch_at_command);
}

static gboolean
mtk_radio_ext_aidl_initialize(
    MtkRadioExt* self,
    GBinderServiceManager* sm,
    GBinderRemoteObject* remote)
{
    /*
     * AIDL: Two separate service interfaces—IMS and Voice.
     * The remote object passed in is for the IMS service.
     * We need to separately look up the Voice service.
     */
    GBinderLocalRequest *ims_req;
    GBinderWriter ims_writer;
    gint32 ims_req_code;
    int status;

    self->client = gbinder_client_new(remote, MTK_RADIO_AIDL_IMS);

    /* Create response/indication objects for IMS */
    self->ims_response = gbinder_servicemanager_new_local_object(sm,
        MTK_RADIO_AIDL_IMS_RESPONSE, mtk_radio_ext_response, self);
    self->ims_indication = gbinder_servicemanager_new_local_object(sm,
        MTK_RADIO_AIDL_IMS_INDICATION, mtk_radio_ext_indication, self);
    if (self->ims_response) {
        gbinder_local_object_set_stability(self->ims_response,
            GBINDER_STABILITY_VENDOR);
    }
    if (self->ims_indication) {
        gbinder_local_object_set_stability(self->ims_indication,
            GBINDER_STABILITY_VENDOR);
    }

    /* setResponseFunctionsMtk on IMS interface */
    ims_req_code = mtk_radio_ext_req_code_for(self,
        MTK_RADIO_REQ_SET_RESPONSE_FUNCTIONS_IMS);
    ims_req = gbinder_client_new_request2(self->client, ims_req_code);
    gbinder_local_request_init_writer(ims_req, &ims_writer);
    gbinder_writer_append_local_object(&ims_writer, self->ims_response);
    gbinder_writer_append_local_object(&ims_writer, self->ims_indication);

    mtk_radio_ext_log_req(self, MTK_AIDL_IMS, ims_req_code, 0);
    mtk_radio_ext_dump_request(ims_req);
    gbinder_remote_reply_unref(gbinder_client_transact_sync_reply(
        self->client, ims_req_code, ims_req, &status));
    DBG("AIDL setResponseFunctionsMtk (IMS) status %d", status);
    gbinder_local_request_unref(ims_req);

    /* Look up the Voice service */
    {
        char* voice_fqname = g_strconcat(
            MTK_RADIO_AIDL_VOICE, "/", self->slot, NULL);
        GBinderRemoteObject* voice_obj =
            gbinder_servicemanager_get_service_sync(sm, voice_fqname, NULL);
        g_free(voice_fqname);

        if (voice_obj) {
            GBinderLocalRequest *voice_req;
            GBinderWriter voice_writer;
            gint32 voice_req_code;

            DBG("Connected to AIDL Voice service for %s", self->slot);
            self->voice_remote = gbinder_remote_object_ref(voice_obj);
            self->voice_client = gbinder_client_new(voice_obj,
                MTK_RADIO_AIDL_VOICE);

            /* Create response/indication objects for Voice */
            self->voice_response = gbinder_servicemanager_new_local_object(sm,
                MTK_RADIO_AIDL_VOICE_RESPONSE, mtk_radio_ext_response, self);
            self->voice_indication = gbinder_servicemanager_new_local_object(sm,
                MTK_RADIO_AIDL_VOICE_INDICATION, mtk_radio_ext_indication, self);
            if (self->voice_response) {
                gbinder_local_object_set_stability(self->voice_response,
                    GBINDER_STABILITY_VENDOR);
            }
            if (self->voice_indication) {
                gbinder_local_object_set_stability(self->voice_indication,
                    GBINDER_STABILITY_VENDOR);
            }

            /* setResponseFunctionsImsMtk on Voice interface */
            voice_req_code = MTK_RADIO_AIDL_VOICE_REQ_SET_RESPONSE_FUNCTIONS_MTK_IMS;
            voice_req = gbinder_client_new_request2(
                self->voice_client, voice_req_code);
            gbinder_local_request_init_writer(voice_req, &voice_writer);
            gbinder_writer_append_local_object(&voice_writer,
                self->voice_response);
            gbinder_writer_append_local_object(&voice_writer,
                self->voice_indication);

            mtk_radio_ext_log_req(self, MTK_AIDL_VOICE, voice_req_code, 0);
            mtk_radio_ext_dump_request(voice_req);
            gbinder_remote_reply_unref(
                gbinder_client_transact_sync_reply(
                    self->voice_client, voice_req_code,
                    voice_req, &status));
            DBG("AIDL setResponseFunctionsMtk (Voice) status %d", status);
            gbinder_local_request_unref(voice_req);
        } else {
            DBG("AIDL Voice service not available for %s", self->slot);
        }
    }

    mtk_radio_ext_aidl_init_atci(self, sm);
    mtk_radio_ext_init_mwi(self, sm);
    return TRUE;
}

/*
 * The tables below first set every code to -1 (unsupported) and then the
 * ones the interface has, which is what -Woverride-init warns about.
 */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Woverride-init"

const MtkRadioExtIface mtk_radio_ext_iface_aidl = {
    .type = MTK_RADIO_IFACE_AIDL,
    .version = MTK_RADIO_INTERFACE_NONE,
    .radio_iface = MTK_RADIO_AIDL_IMS,
    .ims_response_iface = MTK_RADIO_AIDL_IMS_RESPONSE,
    .ims_indication_iface = MTK_RADIO_AIDL_IMS_INDICATION,
    .mtk_response_iface = MTK_RADIO_AIDL_IMS_RESPONSE,
    .mtk_indication_iface = MTK_RADIO_AIDL_IMS_INDICATION,
    .voice_iface = MTK_RADIO_AIDL_VOICE,
    .voice_response_iface = MTK_RADIO_AIDL_VOICE_RESPONSE,
    .voice_indication_iface = MTK_RADIO_AIDL_VOICE_INDICATION,
    .mwi_response_iface = MTK_RADIO_AIDL_MWI_RESPONSE,
    .mwi_indication_iface = MTK_RADIO_AIDL_MWI_INDICATION,
    .req_codes = {
        [0 ... MTK_RADIO_REQ_COUNT - 1] = -1,
        MTK_RADIO_AIDL_IMS_CALL(MAP_AIDL_IMS_REQ)
    },
    .aidl_req_iface = {
        [0 ... MTK_RADIO_REQ_COUNT - 1] = MTK_AIDL_IMS,
        [MTK_RADIO_REQ_HANGUP_ALL] = MTK_AIDL_VOICE,
        [MTK_RADIO_REQ_SET_CALL_INDICATION] = MTK_AIDL_VOICE
    },
    .resp_codes = {
        [0 ... IMS_RADIO_RESP_COUNT - 1] = -1,
        MTK_RADIO_AIDL_IMS_RESP(MAP_AIDL_IMS_RESP)
    },
    .ind_codes = {
        [0 ... IMS_RADIO_IND_COUNT - 1] = -1,
        MTK_RADIO_AIDL_IMS_IND(MAP_AIDL_IMS_IND)
    },
    .mtk_resp_codes = {
        [0 ... MTK_RADIO_RESP_COUNT - 1] = -1
    },
    .mwi_ind_codes = {
        [0 ... MTK_RADIO_MWI_IND_COUNT - 1] = -1,
        MTK_RADIO_AIDL_MWI_IND_CODES(MAP_AIDL_MWI_IND)
    },
    .voice_req_codes = {
        [0 ... MTK_RADIO_VOICE_REQ_COUNT - 1] = -1,
        MTK_RADIO_AIDL_VOICE_CALL(MAP_AIDL_VOICE_REQ)
    },
    .voice_resp_codes = {
        [0 ... MTK_RADIO_VOICE_RESP_COUNT - 1] = -1,
        MTK_RADIO_AIDL_VOICE_RESP(MAP_AIDL_VOICE_RESP)
    },
    .voice_ind_codes = {
        [0 ... MTK_RADIO_VOICE_IND_COUNT - 1] = -1,
        MTK_RADIO_AIDL_VOICE_IND(MAP_AIDL_VOICE_IND)
    },
    .client_id = MTK_AIDL_CLIENT_IMS,
    .req_name = mtk_radio_ext_aidl_req_name,
    .resp_name = mtk_radio_ext_aidl_resp_name,
    .ind_name = mtk_radio_ext_aidl_ind_name,
    .read_response_info = mtk_radio_ext_aidl_read_response_info,
    .read_send_sms_result = mtk_radio_ext_aidl_read_send_sms_result,
    .response_aidl_iface = mtk_radio_ext_aidl_response_aidl_iface,
    .handle_indication = mtk_radio_ext_aidl_handle_indication,
    .handle_ims_indication = mtk_radio_ext_aidl_handle_ims_indication,
    .sms_ims_message = mtk_radio_ext_aidl_sms_ims_message,
    .set_wifi_enabled_args = mtk_radio_ext_aidl_set_wifi_enabled_args,
    .set_wifi_ip_address_args = mtk_radio_ext_aidl_set_wifi_ip_address_args,
    .wfc_config_args = mtk_radio_ext_aidl_wfc_config_args,
    .strings_args = mtk_radio_ext_aidl_strings_args,
    .conf_member_args = mtk_radio_ext_aidl_conf_member_args,
    .read_strings = mtk_radio_ext_aidl_read_strings,
    .read_ints = mtk_radio_ext_aidl_read_ints,
    .initialize = mtk_radio_ext_aidl_initialize
};

#pragma GCC diagnostic pop
