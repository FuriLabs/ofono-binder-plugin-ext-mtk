/*
 *  oFono - Open Source Telephony - binder based adaptation MTK plugin
 *
 *  Copyright (C) 2022 Jolla Ltd.
 *  Copyright (C) 2024 Furi Labs
 *  Copyright (C) 2024 Bardia Moshiri <bardia@furilabs.com>
 *  Copyright (C) 2024-2026 TheKit <thekit@disroot.org>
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

#include <ofono/log.h>
#include <ofono/misc.h>

#include "binder_util.h"
#include "dbus_ext.h"

#include <string.h>

#define MAYBE_HIDL_STRING(hstr) ((hstr).data.str ? (hstr).data.str : "")

#define MAP_REQ(req, resp, name, NAME) [MTK_RADIO_REQ_##NAME] = req,
#define MAP_IMS_RESP(req, resp, name, NAME) [IMS_RADIO_RESP_##NAME] = resp,
#define MAP_MTK_RESP(req, resp, name, NAME) [MTK_RADIO_RESP_##NAME] = resp,
#define MAP_IND(code, name, NAME) [IMS_RADIO_IND_##NAME] = code,
#define MAP_REQ_SYNC(version, name) [MTK_RADIO_REQ_##name] = MTK_RADIO_REQ_##version##_##name,
#define MAP_MWI_IND(code, NAME) [MTK_RADIO_MWI_IND_##NAME] = code,

static const char*
mtk_radio_ext_hidl_1_0_req_name(
    guint32 req,
    MTK_AIDL_INTERFACE aidl_iface)
{
    switch (req) {
#define MTK_RADIO_REQ_(req, resp, name, NAME) \
        case MTK_RADIO_REQ_1_0_##NAME: return #name;
    MTK_RADIO_EXT_IMS_CALL_1_0(MTK_RADIO_REQ_)
    MTK_RADIO_EXT_MTK_CALL_1_0(MTK_RADIO_REQ_)
#undef MTK_RADIO_REQ_
    case MTK_RADIO_REQ_1_0_SET_RESPONSE_FUNCTIONS_MTK:
        return "setResponseFunctionsMtk";
    case MTK_RADIO_REQ_1_0_SET_RESPONSE_FUNCTIONS_IMS:
        return "setResponseFunctionsIms";
    case MTK_RADIO_REQ_1_0_SET_RESPONSE_FUNCTIONS_FOR_ATCI:
        return "setResponseFunctionsForAtci";
    case MTK_RADIO_REQ_1_0_SEND_ATCI_REQUEST:
        return "sendAtciRequest";
    case MTK_RADIO_REQ_1_0_SET_RESPONSE_FUNCTIONS_MWI:
        return "setResponseFunctionsMwi";
    case MTK_RADIO_REQ_1_0_SET_WFC_PROFILE:
        return "setWfcProfile";
    case MTK_RADIO_REQ_1_0_SET_WIFI_ASSOCIATED:
        return "setWifiAssociated";
    case MTK_RADIO_REQ_1_0_SET_WIFI_SIGNAL_LEVEL:
        return "setWifiSignalLevel";
    case MTK_RADIO_REQ_1_0_SET_LOCATION_INFO:
        return "setLocationInfo";
    case MTK_RADIO_REQ_1_0_ACKNOWLEDGE_LAST_INCOMING_GSM_SMS_EX:
        return "acknowledgeLastIncomingGsmSmsEx";
    default:
        return NULL;
    }
}

static const char*
mtk_radio_ext_hidl_2_0_req_name(
    guint32 req,
    MTK_AIDL_INTERFACE aidl_iface)
{
    switch (req) {
#define MTK_RADIO_REQ_(req, resp, name, NAME) \
        case MTK_RADIO_REQ_2_0_##NAME: return #name;
    MTK_RADIO_EXT_IMS_CALL_2_0(MTK_RADIO_REQ_)
    MTK_RADIO_EXT_MTK_CALL_2_0(MTK_RADIO_REQ_)
#undef MTK_RADIO_REQ_
    case MTK_RADIO_REQ_2_0_SET_RESPONSE_FUNCTIONS_MTK:
        return "setResponseFunctionsMtk";
    case MTK_RADIO_REQ_2_0_SET_RESPONSE_FUNCTIONS_IMS:
        return "setResponseFunctionsIms";
    case MTK_RADIO_REQ_2_0_SET_RESPONSE_FUNCTIONS_FOR_ATCI:
        return "setResponseFunctionsForAtci";
    case MTK_RADIO_REQ_2_0_SEND_ATCI_REQUEST:
        return "sendAtciRequest";
    case MTK_RADIO_REQ_2_0_SET_RESPONSE_FUNCTIONS_MWI:
        return "setResponseFunctionsMwi";
    case MTK_RADIO_REQ_2_0_SET_WFC_PROFILE:
        return "setWfcProfile";
    case MTK_RADIO_REQ_2_0_SET_WIFI_ASSOCIATED:
        return "setWifiAssociated";
    case MTK_RADIO_REQ_2_0_SET_WIFI_SIGNAL_LEVEL:
        return "setWifiSignalLevel";
    case MTK_RADIO_REQ_2_0_SET_LOCATION_INFO:
        return "setLocationInfo";
    case MTK_RADIO_REQ_2_0_ACKNOWLEDGE_LAST_INCOMING_GSM_SMS_EX:
        return "acknowledgeLastIncomingGsmSmsEx";
    default:
        return NULL;
    }
}

static const char*
mtk_radio_ext_hidl_3_0_req_name(
    guint32 req,
    MTK_AIDL_INTERFACE aidl_iface)
{
    switch (req) {
#define MTK_RADIO_REQ_(req, resp, name, NAME) \
        case MTK_RADIO_REQ_3_0_##NAME: return #name;
    MTK_RADIO_EXT_IMS_CALL_3_0(MTK_RADIO_REQ_)
    MTK_RADIO_EXT_MTK_CALL_3_0(MTK_RADIO_REQ_)
#undef MTK_RADIO_REQ_
    case MTK_RADIO_REQ_3_0_SET_RESPONSE_FUNCTIONS_MTK:
        return "setResponseFunctionsMtk";
    case MTK_RADIO_REQ_3_0_SET_RESPONSE_FUNCTIONS_IMS:
        return "setResponseFunctionsIms";
    case MTK_RADIO_REQ_3_0_SET_RESPONSE_FUNCTIONS_FOR_ATCI:
        return "setResponseFunctionsForAtci";
    case MTK_RADIO_REQ_3_0_SEND_ATCI_REQUEST:
        return "sendAtciRequest";
    case MTK_RADIO_REQ_3_0_SET_RESPONSE_FUNCTIONS_MWI:
        return "setResponseFunctionsMwi";
    case MTK_RADIO_REQ_3_0_SET_WFC_PROFILE:
        return "setWfcProfile";
    case MTK_RADIO_REQ_3_0_SET_WIFI_ASSOCIATED:
        return "setWifiAssociated";
    case MTK_RADIO_REQ_3_0_SET_WIFI_SIGNAL_LEVEL:
        return "setWifiSignalLevel";
    case MTK_RADIO_REQ_3_0_SET_LOCATION_INFO:
        return "setLocationInfo";
    default:
        return NULL;
    }
}

static const char*
mtk_radio_ext_hidl_1_0_resp_name(
    guint32 resp,
    MTK_AIDL_INTERFACE aidl_iface)
{
    switch (resp) {
#define MTK_RADIO_RESP_(req, resp, name, NAME) \
        case IMS_RADIO_RESP_1_0_##NAME: return #name;
    MTK_RADIO_EXT_IMS_CALL_1_0(MTK_RADIO_RESP_)
#undef MTK_RADIO_RESP_
    default:
        return NULL;
    }
}

static const char*
mtk_radio_ext_hidl_2_0_resp_name(
    guint32 resp,
    MTK_AIDL_INTERFACE aidl_iface)
{
    switch (resp) {
#define MTK_RADIO_RESP_(req, resp, name, NAME) \
        case IMS_RADIO_RESP_2_0_##NAME: return #name;
    MTK_RADIO_EXT_IMS_CALL_2_0(MTK_RADIO_RESP_)
#undef MTK_RADIO_RESP_
    default:
        return NULL;
    }
}

static const char*
mtk_radio_ext_hidl_3_0_resp_name(
    guint32 resp,
    MTK_AIDL_INTERFACE aidl_iface)
{
    switch (resp) {
#define MTK_RADIO_RESP_(req, resp, name, NAME) \
        case IMS_RADIO_RESP_3_0_##NAME: return #name;
    MTK_RADIO_EXT_IMS_CALL_3_0(MTK_RADIO_RESP_)
#undef MTK_RADIO_RESP_
    default:
        return NULL;
    }
}

static const char*
mtk_radio_ext_hidl_2_0_ind_name(
    guint32 ind,
    MTK_AIDL_INTERFACE aidl_iface)
{
    switch (ind) {
#define IMS_RADIO_IND_(code, name, NAME) \
        case IMS_RADIO_IND_2_0_##NAME: return #name;
    IMS_RADIO_INDICATION_2_0(IMS_RADIO_IND_)
#undef IMS_RADIO_IND_
    default:
        return NULL;
    }
}

static const char*
mtk_radio_ext_hidl_1_0_ind_name(
    guint32 ind,
    MTK_AIDL_INTERFACE aidl_iface)
{
    return mtk_radio_ext_hidl_2_0_ind_name(ind, aidl_iface);
}

static const char*
mtk_radio_ext_hidl_3_0_ind_name(
    guint32 ind,
    MTK_AIDL_INTERFACE aidl_iface)
{
    switch (ind) {
#define IMS_RADIO_IND_(code, name, NAME) \
        case IMS_RADIO_IND_3_0_##NAME: return #name;
    IMS_RADIO_INDICATION_3_0(IMS_RADIO_IND_)
#undef IMS_RADIO_IND_
    default:
        return NULL;
    }
}

static void
mtk_ims_sms_gsm_message(
    GBinderWriter* writer,
    RadioGsmSmsMessage* msg,
    const unsigned char* pdu,
    int tpdu_len,
    const GBinderParent* parent)
{
    char* tpdu;
    guint msg_index;

    binder_copy_hidl_string(writer, &msg->smscPdu, NULL);

    msg->pdu.len = tpdu_len * 2;
    tpdu = gbinder_writer_malloc(writer, msg->pdu.len + 1);
    ofono_encode_hex(pdu, tpdu_len, tpdu);
    msg->pdu.data.str = tpdu;
    DBG("PDU: %s", tpdu);

    msg_index = gbinder_writer_append_buffer_object_with_parent(writer,
        msg, sizeof(*msg), parent);
    binder_append_hidl_string_data(writer, msg, smscPdu, msg_index);
    binder_append_hidl_string_data(writer, msg, pdu, msg_index);
}

static void
mtk_radio_ext_hidl_sms_ims_message(
    GBinderWriter* writer,
    const unsigned char* pdu,
    int tpdu_len)
{
    RadioImsSmsMessage* ims = gbinder_writer_new0(writer, RadioImsSmsMessage);
    RadioGsmSmsMessage* gsm = gbinder_writer_new0(writer, RadioGsmSmsMessage);
    GBinderParent parent;

    ims->tech = RADIO_TECH_FAMILY_3GPP2;
    ims->gsmMessage.count = 1;
    ims->gsmMessage.data.ptr = gsm;
    ims->gsmMessage.owns_buffer = TRUE;

    parent.index = gbinder_writer_append_buffer_object(writer, ims, sizeof(*ims));
    parent.offset = G_STRUCT_OFFSET(RadioImsSmsMessage, cdmaMessage.data.ptr);
    gbinder_writer_append_buffer_object_with_parent(writer, NULL, 0, &parent);

    parent.offset = G_STRUCT_OFFSET(RadioImsSmsMessage, gsmMessage.data.ptr);
    mtk_ims_sms_gsm_message(writer, gsm, pdu, tpdu_len, &parent);
}

/* controlImsConferenceCallMember's arguments after the serial */
static void
mtk_radio_ext_hidl_conf_member_args(
    GBinderWriter* args,
    va_list va)
{
    const gint32 control = va_arg(va, gint32);
    const guint conf_id = va_arg(va, guint);
    const char* address = va_arg(va, const char*);
    const guint call_id = va_arg(va, guint);

    gbinder_writer_append_int32(args, control);
    gbinder_writer_append_int32(args, (gint32)conf_id);
    gbinder_writer_append_hidl_string_copy(args, address);
    gbinder_writer_append_int32(args, (gint32)call_id);
}

static void
mtk_radio_ext_hidl_set_wifi_enabled_args(
    GBinderWriter* args,
    va_list va)
{
    const char* ifname = va_arg(va, const char*);
    guint32 is_wifi_enabled = va_arg(va, guint32);
    /* WIFI_ENABLE_CAUSE, named isFlightModeOn in the interface */
    guint32 cause = va_arg(va, guint32);

    gbinder_writer_append_hidl_string_copy(args, ifname);
    gbinder_writer_append_int32(args, is_wifi_enabled);
    gbinder_writer_append_int32(args, cause);
}

static void
mtk_radio_ext_hidl_legacy_set_wifi_ip_address_args(
    GBinderWriter* args,
    va_list va)
{
    const char* if_name = va_arg(va, const char*);
    const char* ipv4_addr = va_arg(va, const char*);
    const char* ipv4_prefix_len = va_arg(va, const char*);
    const char* ipv4_gateway = va_arg(va, const char*);
    const char* dns_count = va_arg(va, const char*);
    const char* dns_servers = va_arg(va, const char*);

    gbinder_writer_append_hidl_string_copy(args, if_name);
    gbinder_writer_append_hidl_string_copy(args, ipv4_addr);
    gbinder_writer_append_hidl_string_copy(args, "");
    gbinder_writer_append_int32(args, atoi(ipv4_prefix_len));
    gbinder_writer_append_int32(args, 0);
    gbinder_writer_append_hidl_string_copy(args, ipv4_gateway);
    gbinder_writer_append_hidl_string_copy(args, "");
    gbinder_writer_append_int32(args, atoi(dns_count));
    gbinder_writer_append_hidl_string_copy(args, dns_servers);
}

static void
mtk_radio_ext_hidl_3_0_set_wifi_ip_address_args(
    GBinderWriter* args,
    va_list va)
{
    const char* ifName = va_arg(va, const char*);
    const char* ipv4Addr = va_arg(va, const char*);
    const char* ipv4PrefixLen = va_arg(va, const char*);
    const char* ipv4Gateway = va_arg(va, const char*);
    const char* dnsCount = va_arg(va, const char*);
    const char* dnsServers = va_arg(va, const char*);
    const char* data[] = {
        ifName,
        ipv4Addr,
        "",
        ipv4PrefixLen,
        "0", /* ipv6PrefixLen, a number as MediaTek's MwiRIL sends it */
        ipv4Gateway,
        "",
        dnsCount,
        dnsServers
    };
    gssize count = sizeof(data) / sizeof(data[0]);
    gssize i;

    DBG("ifName: %s, ipv4Addr: %s, ipv4PrefixLen: %s, ipv4Gateway: %s, dnsCount: %s, dnsServers: %s",
        ifName, ipv4Addr, ipv4PrefixLen, ipv4Gateway, dnsCount, dnsServers);

    /*
     * The vector only points at the strings, and the transaction goes out
     * after we return: two of them are on the caller's stack.
     */
    for (i = 0; i < count; i++) {
        data[i] = gbinder_writer_strdup(args, data[i]);
    }
    gbinder_writer_append_hidl_string_vec(args, data, count);
}

/*
 * A vec<string>. HIDL strings only point at their text, which is sent
 * after we return, so the request keeps its own copies.
 */
static void
mtk_radio_ext_hidl_strings_args(
    GBinderWriter* args,
    va_list va)
{
    const char* const* data = va_arg(va, const char* const*);
    const guint count = va_arg(va, guint);
    const char** copy = gbinder_writer_malloc(args, count * sizeof(copy[0]));
    guint i;

    for (i = 0; i < count; i++) {
        copy[i] = gbinder_writer_strdup(args, data[i] ? data[i] : "");
    }
    gbinder_writer_append_hidl_string_vec(args, copy, count);
}

/* The count-th of the strings, or "" past the end */
static const char*
mtk_radio_ext_hidl_nth_string(
    const char* const* data,
    guint count,
    guint i)
{
    return (i < count && data[i]) ? data[i] : "";
}

/*
 * 2.0 setWifiAssociated(serial, string ifName, int32 associated,
 * string ssid, string apMac, int32 mtuSize, string ueMac), from the
 * strings 3.0 takes as a vec<string>: ifName, associated, ssid, apMac,
 * mtuSize, ueMac and the connection state, which 2.0 hasn't got.
 */
static void
mtk_radio_ext_hidl_2_0_wifi_associated_args(
    GBinderWriter* args,
    va_list va)
{
    const char* const* data = va_arg(va, const char* const*);
    const guint count = va_arg(va, guint);

    gbinder_writer_append_hidl_string_copy(args,
        mtk_radio_ext_hidl_nth_string(data, count, 0));
    gbinder_writer_append_int32(args,
        atoi(mtk_radio_ext_hidl_nth_string(data, count, 1)));
    gbinder_writer_append_hidl_string_copy(args,
        mtk_radio_ext_hidl_nth_string(data, count, 2));
    gbinder_writer_append_hidl_string_copy(args,
        mtk_radio_ext_hidl_nth_string(data, count, 3));
    gbinder_writer_append_int32(args,
        atoi(mtk_radio_ext_hidl_nth_string(data, count, 4)));
    gbinder_writer_append_hidl_string_copy(args,
        mtk_radio_ext_hidl_nth_string(data, count, 5));
}

/*
 * 2.0 setLocationInfo(serial, accountId, broadcastFlag, latitude,
 * longitude, accuracy, method, city, state, zip, countryCode, ueWlanMac),
 * eleven strings: the first eleven of the sixteen 3.0 takes as a
 * vec<string>, which go on with the confidence and altitudes.
 */
#define MTK_RADIO_EXT_HIDL_2_0_LOCATION_INFO_COUNT (11)

static void
mtk_radio_ext_hidl_2_0_location_info_args(
    GBinderWriter* args,
    va_list va)
{
    const char* const* data = va_arg(va, const char* const*);
    const guint count = va_arg(va, guint);
    guint i;

    for (i = 0; i < MTK_RADIO_EXT_HIDL_2_0_LOCATION_INFO_COUNT; i++) {
        gbinder_writer_append_hidl_string_copy(args,
            mtk_radio_ext_hidl_nth_string(data, count, i));
    }
}

static char**
mtk_radio_ext_hidl_read_strings(
    GBinderReader* reader)
{
    return gbinder_reader_read_hidl_string_vec(reader);
}

static gint32*
mtk_radio_ext_hidl_read_ints(
    GBinderReader* reader,
    guint* count)
{
    gsize n = 0;
    const gint32* values = gbinder_reader_read_hidl_vec1(reader, &n,
        sizeof(gint32));
    gint32* copy = NULL;

    *count = 0;
    if (values && n <= G_MAXUINT) {
        copy = g_new(gint32, n + 1);
        memcpy(copy, values, n * sizeof(gint32));
        *count = (guint)n;
    }
    return copy;
}

static gboolean
mtk_radio_ext_hidl_read_response_info(
    GBinderReader* reader,
    RadioResponseInfo* out)
{
    const RadioResponseInfo* info =
        gbinder_reader_read_hidl_struct(reader, RadioResponseInfo);

    if (info) {
        *out = *info;
        return TRUE;
    }
    return FALSE;
}

static gboolean
mtk_radio_ext_hidl_read_send_sms_result(
    const GBinderReader* args,
    guint* msg_ref,
    gint* error_code)
{
    GBinderReader reader;
    const RadioSendSmsResult* res;

    gbinder_reader_copy(&reader, args);
    res = gbinder_reader_read_hidl_struct(&reader, RadioSendSmsResult);
    if (res) {
        *msg_ref = res->messageRef;
        *error_code = res->errorCode;
        return TRUE;
    }
    return FALSE;
}

static MTK_AIDL_INTERFACE
mtk_radio_ext_hidl_response_aidl_iface(
    const char* iface_name)
{
    return MTK_AIDL_NONE;
}

static gboolean
mtk_radio_ext_hidl_handle_indication(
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
            dispatch(user_data, ind_id, args);
            if ((gint32)ind_id < 0) {
                DBG("Unhandled IMS indication, code: %u, mapped id: %d", code, ind_id);
            }
        } else {
            DBG("Failed to decode IMS indication %s %u", iface_name, code);
            *status = GBINDER_STATUS_FAILED;
        }
        return TRUE;
    }

    if (g_str_equal(iface_name, iface->mtk_indication_iface)) {
        guint type;
        if (gbinder_reader_read_uint32(args, &type)) {
            DBG("Unhandled IMtkRadioEx indication code: %u", code);
        } else {
            DBG("Failed to decode IMtkRadioEx indication %s %u", iface_name, code);
            *status = GBINDER_STATUS_FAILED;
        }
        return TRUE;
    }

    DBG("Unexpected indication %s %u", iface_name, code);
    *status = GBINDER_STATUS_FAILED;
    return TRUE;
}

/*
 * gbinder_reader_read_hidl_struct() only checks the outer buffer. Make sure
 * that the strings it points to are in the transaction and NUL terminated.
 */
static
gboolean
mtk_radio_ext_hidl_strings_valid(
    GBinderReader* reader,
    const GBinderHidlString* const* strings,
    guint count)
{
    GPtrArray* buffers = g_ptr_array_new_with_free_func((GDestroyNotify)
        gbinder_buffer_free);
    GBinderBuffer* buf;
    gboolean valid = TRUE;
    guint i, k;

    while ((buf = gbinder_reader_read_buffer(reader)) != NULL) {
        g_ptr_array_add(buffers, buf);
    }

    for (i = 0; i < count && valid; i++) {
        const GBinderHidlString* s = strings[i];

        if (s->data.str) {
            const gsize addr = (gsize)s->data.str;

            valid = FALSE;
            for (k = 0; k < buffers->len && !valid; k++) {
                const GBinderBuffer* b = g_ptr_array_index(buffers, k);
                const gsize start = (gsize)b->data;

                valid = addr >= start && addr - start < b->size &&
                    s->len < b->size - (addr - start) &&
                    !s->data.str[s->len];
            }
        }
    }

    g_ptr_array_free(buffers, TRUE);
    return valid;
}

static const IncomingCallNotification*
mtk_radio_ext_hidl_read_incoming_call_notification(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    const IncomingCallNotification* notification;

    gbinder_reader_copy(&reader, args);
    notification = gbinder_reader_read_hidl_struct(&reader, IncomingCallNotification);
    if (notification) {
        const GBinderHidlString* strings[] = {
            &notification->callId, &notification->number,
            &notification->type, &notification->callMode,
            &notification->seqNo, &notification->redirectNumber,
            &notification->toNumber
        };

        if (!mtk_radio_ext_hidl_strings_valid(&reader, strings,
            G_N_ELEMENTS(strings))) {
            ofono_warn("%s: malformed IncomingCallNotification", self->slot);
            return NULL;
        }
        DBG("%s: IncomingCallNotification callId:%s number:%s type:%s\n"
            "callMode:%s seqNo:%s redirectNumber:%s toNumber:%s",
            self->slot,
            MAYBE_HIDL_STRING(notification->callId),
            MAYBE_HIDL_STRING(notification->number),
            MAYBE_HIDL_STRING(notification->type),
            MAYBE_HIDL_STRING(notification->callMode),
            MAYBE_HIDL_STRING(notification->seqNo),
            MAYBE_HIDL_STRING(notification->redirectNumber),
            MAYBE_HIDL_STRING(notification->toNumber));
        return notification;
    }
    DBG("%s: failed to parse IncomingCallNotification", self->slot);
    return NULL;
}

static char**
mtk_radio_ext_hidl_read_string_array(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;

    gbinder_reader_copy(&reader, args);
    return gbinder_reader_read_hidl_string_vec(&reader);
}

static const ImsRegStatusInfo*
mtk_radio_ext_hidl_read_ims_reg_status_info(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    const ImsRegStatusInfo* info;

    gbinder_reader_copy(&reader, args);
    info = gbinder_reader_read_hidl_struct(&reader, ImsRegStatusInfo);
    if (info) {
        DBG("%s: ImsRegStatusInfo report_type:%d account_id:%d"
            " expire_time:%d error_code:%d\n"
            " uri:%s error_msg:%s",
            self->slot,
            info->report_type,
            info->account_id,
            info->expire_time,
            info->error_code,
            MAYBE_HIDL_STRING(info->uri),
            MAYBE_HIDL_STRING(info->error_msg));
        return info;
    }
    DBG("%s: failed to parse ImsRegStatusInfo", self->slot);
    return NULL;
}

static gboolean
mtk_radio_ext_hidl_handle_incoming_call_indication(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    const IncomingCallNotification* notification =
        mtk_radio_ext_hidl_read_incoming_call_notification(self, args);

    if (notification) {
        mtk_radio_ext_submit_call_indication(self, notification);
    }
    return TRUE;
}

static gboolean
mtk_radio_ext_hidl_handle_call_info_indication(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    char** data = mtk_radio_ext_hidl_read_string_array(self, args);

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
mtk_radio_ext_hidl_handle_ims_reg_status_report(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    const ImsRegStatusInfo* info =
        mtk_radio_ext_hidl_read_ims_reg_status_info(self, args);

    if (info) {
        mtk_radio_ext_emit_ims_reg_status(self, info->report_type);
    } else {
        DBG("%s: failed to parse imsRegStatusReport", self->slot);
    }
    return TRUE;
}

static gboolean
mtk_radio_ext_hidl_handle_ims_cfg_config_changed(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    int phone_id = 0;
    const char* config_id;
    const char* value;

    gbinder_reader_copy(&reader, args);
    gbinder_reader_read_int32(&reader, &phone_id);
    config_id = gbinder_reader_read_hidl_string_c(&reader);
    value = gbinder_reader_read_hidl_string_c(&reader);
    DBG("%s: IMS Config changed (imsCfgConfigChanged): phone id: %d, config id: %s, value: %s",
        self->slot, phone_id, config_id, value);
    return TRUE;
}

static gboolean
mtk_radio_ext_hidl_handle_ims_reg_info_ind(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    gsize count = 0;
    const gint32* vals;

    gbinder_reader_copy(&reader, args);
    vals = gbinder_reader_read_hidl_vec1(&reader, &count, sizeof(gint32));
    if (vals && count >= 7) {
        DBG("%s: IMS registration info indication (imsRegInfoInd):"
            " reg state: %d, reg type: %d, ext info: %d, dereg cause: %d, ims retry: %d, rat: %d, sip uri type: %d",
            self->slot, vals[0], vals[1], vals[2], vals[3], vals[4], vals[5], vals[6]);
        mtk_radio_ext_handle_eireg(self, vals, count);
    } else {
        DBG("%s: failed to parse imsRegInfoInd data", self->slot);
    }
    return TRUE;
}

static gboolean
mtk_radio_ext_hidl_handle_sip_call_progress_indicator(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    const char* call_id;
    const char* dir;
    const char* sip_msg_type;
    const char* method;
    const char* response_code;
    const char* reason_text;

    gbinder_reader_copy(&reader, args);
    call_id = gbinder_reader_read_hidl_string_c(&reader);
    dir = gbinder_reader_read_hidl_string_c(&reader);
    sip_msg_type = gbinder_reader_read_hidl_string_c(&reader);
    method = gbinder_reader_read_hidl_string_c(&reader);
    response_code = gbinder_reader_read_hidl_string_c(&reader);
    reason_text = gbinder_reader_read_hidl_string_c(&reader);
    DBG("%s: SIP Call progress indicator (sipCallProgressIndicator): call id: %s, dir: %s,"
        " SIP message type: %s, method: %s, response code: %s, reason text: %s",
        self->slot, call_id, dir, sip_msg_type, method, response_code, reason_text);
    return TRUE;
}

static gboolean
mtk_radio_ext_hidl_handle_video_capability_indicator(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    const char* call_id;
    const char* local_video_cap;
    const char* remote_video_cap;

    gbinder_reader_copy(&reader, args);
    call_id = gbinder_reader_read_hidl_string_c(&reader);
    local_video_cap = gbinder_reader_read_hidl_string_c(&reader);
    remote_video_cap = gbinder_reader_read_hidl_string_c(&reader);
    DBG("%s: Video capability indicator (videoCapabilityIndicator): call id: %s,"
        " local video capibility: %s, remote video capability: %s",
        self->slot, call_id, local_video_cap, remote_video_cap);
    return TRUE;
}

static gboolean
mtk_radio_ext_hidl_handle_on_xui(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    const char* account_id;
    const char* broadcast_flag;
    const char* xui_info;

    gbinder_reader_copy(&reader, args);
    account_id = gbinder_reader_read_hidl_string_c(&reader);
    broadcast_flag = gbinder_reader_read_hidl_string_c(&reader);
    xui_info = gbinder_reader_read_hidl_string_c(&reader);
    DBG("%s: XUI (onXui): account id: %s, broadcast flag: %s, xui info: %s",
        self->slot, account_id, broadcast_flag, xui_info);
    return TRUE;
}

static gboolean
mtk_radio_ext_hidl_handle_sip_reg_info_ind(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    int account_id = 0;
    int response_code = 0;
    char** data;

    gbinder_reader_copy(&reader, args);
    gbinder_reader_read_int32(&reader, &account_id);
    gbinder_reader_read_int32(&reader, &response_code);
    data = gbinder_reader_read_hidl_string_vec(&reader);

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
mtk_radio_ext_hidl_handle_rtt_capability_indication(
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
mtk_radio_ext_hidl_handle_send_vops_indication(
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
mtk_radio_ext_hidl_handle_on_volte_subscription(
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
mtk_radio_ext_hidl_handle_call_rat_indication(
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
mtk_radio_ext_hidl_handle_econf_result(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    const char* data[6];

    /* confCallId, op, num, result, cause, joinedCallId */
    gbinder_reader_copy(&reader, args);
    for (guint i = 0; i < G_N_ELEMENTS(data); i++) {
        const char* str = gbinder_reader_read_hidl_string_c(&reader);

        data[i] = str ? str : "";
    }
    mtk_radio_ext_emit_econf(self, data[0], data[1], data[3], data[5]);
    return TRUE;
}

/* imsConferenceInfoIndication(type, vec<ImsConfParticipant>) */
G_STATIC_ASSERT(sizeof(ImsConfParticipant) == 80);
static gboolean
mtk_radio_ext_hidl_handle_conf_info(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    gsize count = 0;
    const ImsConfParticipant* parties;
    const GBinderHidlString** strings;
    const char** addrs;
    const char** statuses;

    gbinder_reader_copy(&reader, args);
    parties = gbinder_reader_read_hidl_type_vec(&reader, ImsConfParticipant,
        &count);
    if (!parties && count) {
        DBG("%s: failed to parse imsConferenceInfoIndication", self->slot);
        return TRUE;
    }
    strings = g_new0(const GBinderHidlString*, count * 5 + 1);
    for (gsize i = 0; i < count; i++) {
        strings[i * 5] = &parties[i].user_addr;
        strings[i * 5 + 1] = &parties[i].end_point;
        strings[i * 5 + 2] = &parties[i].entity;
        strings[i * 5 + 3] = &parties[i].display_text;
        strings[i * 5 + 4] = &parties[i].status;
    }
    if (!mtk_radio_ext_hidl_strings_valid(&reader, strings, count * 5)) {
        ofono_warn("%s: malformed imsConferenceInfoIndication", self->slot);
        g_free(strings);
        return TRUE;
    }
    g_free(strings);

    addrs = g_new0(const char*, count + 1);
    statuses = g_new0(const char*, count + 1);
    for (gsize i = 0; i < count; i++) {
        addrs[i] = parties[i].user_addr.data.str;
        statuses[i] = parties[i].status.data.str;
    }
    mtk_radio_ext_emit_conf_info(self, addrs, statuses, (guint)count);
    g_free(addrs);
    g_free(statuses);
    return TRUE;
}

static gboolean
mtk_radio_ext_hidl_handle_ims_registration_info(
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
mtk_radio_ext_hidl_handle_speech_codec_info_indication(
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
mtk_radio_ext_hidl_handle_ims_cfg_feature_changed(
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
mtk_radio_ext_hidl_handle_ims_bearer_state_notify(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    GBinderReader reader;
    gint32 aid = 0;
    gint32 action = 0;
    const char* capability;

    gbinder_reader_copy(&reader, args);
    if (!gbinder_reader_read_int32(&reader, &aid) ||
        !gbinder_reader_read_int32(&reader, &action)) {
        return FALSE;
    }
    capability = gbinder_reader_read_hidl_string_c(&reader);
    DBG("%s: IMS bearer (imsBearerStateNotify): aid: %d, action: %d (%s), type: %s",
        self->slot, aid, action, action ? "activate" : "deactivate",
        capability ? capability : "");

    mtk_radio_ext_ims_bearer_state_confirm(self, aid, action);
    return TRUE;
}

static gboolean
mtk_radio_ext_hidl_handle_sms_status_report(
    MtkRadioExt* self,
    const GBinderReader* args)
{
    /* newSmsStatusReportEx(RadioIndicationType type, vec<uint8_t> pdu) */
    GBinderReader reader;
    const void* pdu;
    gsize count = 0;

    gbinder_reader_copy(&reader, args);
    pdu = gbinder_reader_read_hidl_vec1(&reader, &count, 1);
    if (pdu && count) {
        mtk_radio_ext_emit_sms_status_report(self, pdu, (guint)count);
    } else {
        DBG("%s: failed to parse newSmsStatusReportEx", self->slot);
    }
    return TRUE;
}

static gboolean
mtk_radio_ext_hidl_handle_ims_indication(
    MtkRadioExt* self,
    IMS_RADIO_IND ind_id,
    const GBinderReader* args)
{
    switch (ind_id) {
    case IMS_RADIO_IND_INCOMING_CALL_INDICATION:
        return mtk_radio_ext_hidl_handle_incoming_call_indication(self, args);
    case IMS_RADIO_IND_CALL_INFO_INDICATION:
        return mtk_radio_ext_hidl_handle_call_info_indication(self, args);
    case IMS_RADIO_IND_NEW_SMS_STATUS_REPORT_EX:
        return mtk_radio_ext_hidl_handle_sms_status_report(self, args);
    case IMS_RADIO_IND_IMS_REG_STATUS_REPORT:
        return mtk_radio_ext_hidl_handle_ims_reg_status_report(self, args);
    case IMS_RADIO_IND_IMS_CFG_CONFIG_CHANGED:
        return mtk_radio_ext_hidl_handle_ims_cfg_config_changed(self, args);
    case IMS_RADIO_IND_IMS_REG_INFO_IND:
        return mtk_radio_ext_hidl_handle_ims_reg_info_ind(self, args);
    case IMS_RADIO_IND_SIP_CALL_PROGRESS_INDICATOR:
        return mtk_radio_ext_hidl_handle_sip_call_progress_indicator(self, args);
    case IMS_RADIO_IND_VIDEO_CAPABILITY_INDICATOR:
        return mtk_radio_ext_hidl_handle_video_capability_indicator(self, args);
    case IMS_RADIO_IND_ON_XUI:
        return mtk_radio_ext_hidl_handle_on_xui(self, args);
    case IMS_RADIO_IND_SIP_REG_INFO_IND:
        return mtk_radio_ext_hidl_handle_sip_reg_info_ind(self, args);
    case IMS_RADIO_IND_RTT_CAPABILITY_INDICATION:
        return mtk_radio_ext_hidl_handle_rtt_capability_indication(self, args);
    case IMS_RADIO_IND_SEND_VOPS_INDICATION:
        return mtk_radio_ext_hidl_handle_send_vops_indication(self, args);
    case IMS_RADIO_IND_ON_VOLTE_SUBSCRIPTION:
        return mtk_radio_ext_hidl_handle_on_volte_subscription(self, args);
    case IMS_RADIO_IND_CALL_RAT_INDICATION:
        return mtk_radio_ext_hidl_handle_call_rat_indication(self, args);
    case IMS_RADIO_IND_IMS_REGISTRATION_INFO:
        return mtk_radio_ext_hidl_handle_ims_registration_info(self, args);
    case IMS_RADIO_IND_ECONF_RESULT_INDICATION:
        return mtk_radio_ext_hidl_handle_econf_result(self, args);
    case IMS_RADIO_IND_IMS_CONFERENCE_INFO_INDICATION:
        return mtk_radio_ext_hidl_handle_conf_info(self, args);
    case IMS_RADIO_IND_SPEECH_CODEC_INFO_INDICATION:
        return mtk_radio_ext_hidl_handle_speech_codec_info_indication(self, args);
    case IMS_RADIO_IND_IMS_CFG_FEATURE_CHANGED:
        return mtk_radio_ext_hidl_handle_ims_cfg_feature_changed(self, args);
    case IMS_RADIO_IND_IMS_BEARER_STATE_NOTIFY:
        return mtk_radio_ext_hidl_handle_ims_bearer_state_notify(self, args);
    default:
        return FALSE;
    }
}

static GBinderLocalReply*
mtk_radio_ext_hidl_atci_response(
    GBinderLocalObject* obj,
    GBinderRemoteRequest* req,
    guint code,
    guint flags,
    int* status,
    void* user_data)
{
    GBinderReader reader;
    const AtciResponseInfo* info;
    const void *vec_data;
    gsize count = 0, elem_size = 0;
    MtkRadioExt* self = user_data;

    gbinder_remote_request_init_reader(req, &reader);
    info = gbinder_reader_read_hidl_struct(&reader, AtciResponseInfo);
    if (!info) {
        DBG("Failed to parse AtciResponseInfo");
        *status = GBINDER_STATUS_FAILED;
        return NULL;
    }

    /* An empty vector is a valid response, and the caller still waits */
    vec_data = gbinder_reader_read_hidl_vec(&reader, &count, &elem_size);
    if (count && elem_size != 1) {
        vec_data = NULL;
    }

    /* Hand off response processing to the D-Bus extension */
    if (!dbus_ext_handle_atci_response(self->dbus, info->serial,
        info->error == RADIO_ERROR_NONE, vec_data, count)) {
        DBG("Failed to handle ATCI response through D-Bus extension");
        *status = GBINDER_STATUS_FAILED;
    } else {
        DBG("ATCI response successfully passed to D-Bus extension");
        *status = GBINDER_STATUS_OK;
    }

    return NULL;
}

static GBinderLocalReply*
mtk_radio_ext_hidl_atci_indication(
    GBinderLocalObject* obj,
    GBinderRemoteRequest* req,
    guint code,
    guint flags,
    int* status,
    void* user_data)
{
    /* We do not care about ATCI indications (nor do we know even when they are sent) */
    return NULL;
}

static gboolean
mtk_radio_ext_hidl_dispatch_at_command(
    MtkRadioExt* self,
    guint32 serial,
    const char* command)
{
    const gint32 code = mtk_radio_ext_req_code_for(self,
        MTK_RADIO_REQ_SEND_ATCI_REQUEST);
    GBinderLocalRequest* req;
    GBinderWriter writer;
    int status;

    req = gbinder_client_new_request2(self->client, code);
    gbinder_local_request_init_writer(req, &writer);
    gbinder_writer_append_int32(&writer, serial);
    gbinder_writer_append_hidl_vec(&writer, command, strlen(command), 1);

    status = gbinder_client_transact_sync_oneway(self->client, code, req);
    if (status != GBINDER_STATUS_OK) {
        DBG("Failed to send AT command %d", status);
    }

    gbinder_local_request_unref(req);
    return status == GBINDER_STATUS_OK;
}

static void
mtk_radio_ext_hidl_init_atci(
    MtkRadioExt* self,
    GBinderServiceManager* sm)
{
    const gint32 code = mtk_radio_ext_req_code_for(self,
        MTK_RADIO_REQ_SET_RESPONSE_FUNCTIONS_FOR_ATCI);
    GBinderLocalRequest* req;
    GBinderWriter writer;
    int status;

    if (code < 0 || !self->iface->atci_response_iface ||
        !self->iface->atci_indication_iface ||
        mtk_radio_ext_req_code_for(self, MTK_RADIO_REQ_SEND_ATCI_REQUEST) < 0) {
        DBG("%s: no ATCI interface", self->slot);
        return;
    }

    self->atci_response = gbinder_servicemanager_new_local_object(sm,
        self->iface->atci_response_iface, mtk_radio_ext_hidl_atci_response,
        self);
    self->atci_indication = gbinder_servicemanager_new_local_object(sm,
        self->iface->atci_indication_iface,
        mtk_radio_ext_hidl_atci_indication, self);

    /* IMtkRadioEx:setResponseFunctionsForAtci */
    req = gbinder_client_new_request2(self->client, code);
    gbinder_local_request_init_writer(req, &writer);
    gbinder_writer_append_local_object(&writer, self->atci_response);
    gbinder_writer_append_local_object(&writer, self->atci_indication);

    mtk_radio_ext_log_req(self, MTK_AIDL_NONE, code, 0);
    mtk_radio_ext_dump_request(req);
    /*
     * oneway in every HIDL version (1.0 and 2.0 vendor proxies, 3.0
     * MediaTek's Java). A stub may turn down a call whose oneway flag
     * differs from the method's, with UNKNOWN_ERROR and before the RIL
     * sees it: an MT6771's 1.0 one does, an MT6739's 2.0 one does not.
     */
    status = gbinder_client_transact_sync_oneway(self->client, code, req);
    DBG("HIDL setResponseFunctionsForAtci status %d", status);
    gbinder_local_request_unref(req);

    /*
     * Initialize D-Bus extension. Without the ATCI response functions an
     * AT command would never be answered, so then there is no AT command
     * interface.
     */
    if (status != GBINDER_STATUS_OK) {
        DBG("%s: ATCI setup failed, no AT commands", self->slot);
        return;
    }
    self->dbus = dbus_ext_new(self, self->slot,
        mtk_radio_ext_hidl_dispatch_at_command);
    if (!self->dbus) {
        DBG("Failed to initialize D-Bus extension for slot %s", self->slot);
    }
}

static gboolean
mtk_radio_ext_hidl_initialize(
    MtkRadioExt* self,
    GBinderServiceManager* sm,
    GBinderRemoteObject* remote)
{
    const char* ims_response_iface = self->iface->ims_response_iface;
    const char* ims_indication_iface = self->iface->ims_indication_iface;
    const char* mtk_response_iface = self->iface->mtk_response_iface;
    const char* mtk_indication_iface = self->iface->mtk_indication_iface;
    const char* radio_iface = self->iface->radio_iface;
    gint32 ims_req_code, mtk_req_code;
    GBinderLocalRequest *ims_req, *mtk_req;
    GBinderWriter ims_writer, mtk_writer;
    int status;

    self->client = gbinder_client_new(remote, radio_iface);

    self->ims_response = gbinder_servicemanager_new_local_object(sm,
        ims_response_iface, mtk_radio_ext_response, self);
    self->ims_indication = gbinder_servicemanager_new_local_object(sm,
        ims_indication_iface, mtk_radio_ext_indication, self);

    ims_req_code = mtk_radio_ext_req_code_for(self,
        MTK_RADIO_REQ_SET_RESPONSE_FUNCTIONS_IMS);
    mtk_req_code = mtk_radio_ext_req_code_for(self,
        MTK_RADIO_REQ_SET_RESPONSE_FUNCTIONS_MTK);

    /* IMtkRadioEx:setResponseFunctionsIms */
    ims_req = gbinder_client_new_request2(self->client, ims_req_code);
    gbinder_local_request_init_writer(ims_req, &ims_writer);
    gbinder_writer_append_local_object(&ims_writer, self->ims_response);
    gbinder_writer_append_local_object(&ims_writer, self->ims_indication);

    mtk_radio_ext_log_req(self, MTK_AIDL_NONE, ims_req_code, 0);
    mtk_radio_ext_dump_request(ims_req);
    gbinder_remote_reply_unref(gbinder_client_transact_sync_reply(
        self->client, ims_req_code, ims_req, &status));
    DBG("HIDL setResponseFunctionsIms status %d", status);
    gbinder_local_request_unref(ims_req);

    /* IMtkRadioEx:setResponseFunctionsMtk */
    self->mtk_response = gbinder_servicemanager_new_local_object(sm,
        mtk_response_iface, mtk_radio_ext_response, self);
    self->mtk_indication = gbinder_servicemanager_new_local_object(sm,
        mtk_indication_iface, mtk_radio_ext_indication, self);

    mtk_req = gbinder_client_new_request2(self->client, mtk_req_code);
    gbinder_local_request_init_writer(mtk_req, &mtk_writer);
    gbinder_writer_append_local_object(&mtk_writer, self->mtk_response);
    gbinder_writer_append_local_object(&mtk_writer, self->mtk_indication);

    mtk_radio_ext_log_req(self, MTK_AIDL_NONE, mtk_req_code, 0);
    mtk_radio_ext_dump_request(mtk_req);
    gbinder_remote_reply_unref(gbinder_client_transact_sync_reply(
        self->client, mtk_req_code, mtk_req, &status));
    DBG("HIDL setResponseFunctionsMtk status %d", status);
    gbinder_local_request_unref(mtk_req);

    mtk_radio_ext_hidl_init_atci(self, sm);
    mtk_radio_ext_init_mwi(self, sm);
    return TRUE;
}

/*
 * The tables below first set every code to -1 (unsupported) and then the
 * ones the interface has, which is what -Woverride-init warns about.
 */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Woverride-init"

const MtkRadioExtIface mtk_radio_ext_iface_hidl_1_0 = {
    .type = MTK_RADIO_IFACE_HIDL,
    .version = MTK_RADIO_INTERFACE_1_0,
    .radio_iface = MTK_RADIO_1_0,
    .ims_response_iface = MTK_RADIO_IMS_RESPONSE_1_0,
    .ims_indication_iface = MTK_RADIO_IMS_INDICATION_1_0,
    .mtk_response_iface = MTK_RADIO_MTK_RESPONSE_1_0,
    .mtk_indication_iface = MTK_RADIO_MTK_INDICATION_1_0,
    .atci_response_iface = MTK_RADIO_ATCI_RESPONSE_1_0,
    .atci_indication_iface = MTK_RADIO_ATCI_INDICATION_1_0,
    .mwi_response_iface = MTK_RADIO_MWI_RESPONSE_1_0,
    .mwi_indication_iface = MTK_RADIO_MWI_INDICATION_1_0,
    .voice_iface = NULL,
    .voice_response_iface = NULL,
    .voice_indication_iface = NULL,
    .req_codes = {
        [0 ... MTK_RADIO_REQ_COUNT - 1] = -1,
        MAP_REQ_SYNC(1_0, SET_RESPONSE_FUNCTIONS_MTK)
        MAP_REQ_SYNC(1_0, SET_RESPONSE_FUNCTIONS_IMS)
        MAP_REQ_SYNC(1_0, RESPONSE_ACKNOWLEDGEMENT_MTK)
        MAP_REQ_SYNC(1_0, SET_RESPONSE_FUNCTIONS_FOR_ATCI)
        MAP_REQ_SYNC(1_0, SEND_ATCI_REQUEST)
        MAP_REQ_SYNC(1_0, SET_RESPONSE_FUNCTIONS_MWI)
        MAP_REQ_SYNC(1_0, SET_WFC_PROFILE)
        MAP_REQ_SYNC(1_0, SET_WIFI_ASSOCIATED)
        MAP_REQ_SYNC(1_0, SET_WIFI_SIGNAL_LEVEL)
        MAP_REQ_SYNC(1_0, SET_LOCATION_INFO)
        MAP_REQ_SYNC(1_0, ACKNOWLEDGE_LAST_INCOMING_GSM_SMS_EX)
        MTK_RADIO_EXT_IMS_CALL_1_0(MAP_REQ)
        MTK_RADIO_EXT_MTK_CALL_1_0(MAP_REQ)
    },
    .aidl_req_iface = {
        [0 ... MTK_RADIO_REQ_COUNT - 1] = MTK_AIDL_NONE
    },
    .resp_codes = {
        [0 ... IMS_RADIO_RESP_COUNT - 1] = -1,
        MTK_RADIO_EXT_IMS_CALL_1_0(MAP_IMS_RESP)
    },
    .ind_codes = {
        [0 ... IMS_RADIO_IND_COUNT - 1] = -1,
        IMS_RADIO_INDICATION_2_0(MAP_IND)
    },
    .mtk_resp_codes = { [0 ... MTK_RADIO_RESP_COUNT - 1] = -1 },
    .mwi_ind_codes = {
        [0 ... MTK_RADIO_MWI_IND_COUNT - 1] = -1,
        MTK_RADIO_MWI_IND_CODES_1_0(MAP_MWI_IND)
    },
    .voice_req_codes = { [0 ... MTK_RADIO_VOICE_REQ_COUNT - 1] = -1 },
    .voice_resp_codes = { [0 ... MTK_RADIO_VOICE_RESP_COUNT - 1] = -1 },
    .voice_ind_codes = { [0 ... MTK_RADIO_VOICE_IND_COUNT - 1] = -1 },
    .client_id = -1,
    .req_name = mtk_radio_ext_hidl_1_0_req_name,
    .resp_name = mtk_radio_ext_hidl_1_0_resp_name,
    .ind_name = mtk_radio_ext_hidl_1_0_ind_name,
    .read_response_info = mtk_radio_ext_hidl_read_response_info,
    .read_send_sms_result = mtk_radio_ext_hidl_read_send_sms_result,
    .response_aidl_iface = mtk_radio_ext_hidl_response_aidl_iface,
    .handle_indication = mtk_radio_ext_hidl_handle_indication,
    .handle_ims_indication = mtk_radio_ext_hidl_handle_ims_indication,
    .sms_ims_message = mtk_radio_ext_hidl_sms_ims_message,
    .set_wifi_enabled_args = mtk_radio_ext_hidl_set_wifi_enabled_args,
    .set_wifi_ip_address_args = mtk_radio_ext_hidl_legacy_set_wifi_ip_address_args,
    .strings_args = mtk_radio_ext_hidl_strings_args,
    /* 1.0 takes them as 2.0 does */
    .wifi_associated_args = mtk_radio_ext_hidl_2_0_wifi_associated_args,
    .location_info_args = mtk_radio_ext_hidl_2_0_location_info_args,
    .conf_member_args = mtk_radio_ext_hidl_conf_member_args,
    .read_strings = mtk_radio_ext_hidl_read_strings,
    .read_ints = mtk_radio_ext_hidl_read_ints,
    .initialize = mtk_radio_ext_hidl_initialize
};

const MtkRadioExtIface mtk_radio_ext_iface_hidl_2_0 = {
    .type = MTK_RADIO_IFACE_HIDL,
    .version = MTK_RADIO_INTERFACE_2_0,
    .radio_iface = MTK_RADIO_2_0,
    .ims_response_iface = MTK_RADIO_IMS_RESPONSE_2_0,
    .ims_indication_iface = MTK_RADIO_IMS_INDICATION_2_0,
    .mtk_response_iface = MTK_RADIO_MTK_RESPONSE_2_0,
    .mtk_indication_iface = MTK_RADIO_MTK_INDICATION_2_0,
    .atci_response_iface = MTK_RADIO_ATCI_RESPONSE_2_0,
    .atci_indication_iface = MTK_RADIO_ATCI_INDICATION_2_0,
    .mwi_response_iface = MTK_RADIO_MWI_RESPONSE_2_0,
    .mwi_indication_iface = MTK_RADIO_MWI_INDICATION_2_0,
    .voice_iface = NULL,
    .voice_response_iface = NULL,
    .voice_indication_iface = NULL,
    .req_codes = {
        [0 ... MTK_RADIO_REQ_COUNT - 1] = -1,
        MAP_REQ_SYNC(2_0, SET_RESPONSE_FUNCTIONS_MTK)
        MAP_REQ_SYNC(2_0, SET_RESPONSE_FUNCTIONS_IMS)
        MAP_REQ_SYNC(2_0, RESPONSE_ACKNOWLEDGEMENT_MTK)
        MAP_REQ_SYNC(2_0, SET_RESPONSE_FUNCTIONS_FOR_ATCI)
        MAP_REQ_SYNC(2_0, SEND_ATCI_REQUEST)
        MAP_REQ_SYNC(2_0, SET_RESPONSE_FUNCTIONS_MWI)
        MAP_REQ_SYNC(2_0, SET_WFC_PROFILE)
        MAP_REQ_SYNC(2_0, SET_WIFI_ASSOCIATED)
        MAP_REQ_SYNC(2_0, SET_WIFI_SIGNAL_LEVEL)
        MAP_REQ_SYNC(2_0, SET_LOCATION_INFO)
        MAP_REQ_SYNC(2_0, ACKNOWLEDGE_LAST_INCOMING_GSM_SMS_EX)
        MTK_RADIO_EXT_IMS_CALL_2_0(MAP_REQ)
        MTK_RADIO_EXT_MTK_CALL_2_0(MAP_REQ)
    },
    .aidl_req_iface = {
        [0 ... MTK_RADIO_REQ_COUNT - 1] = MTK_AIDL_NONE
    },
    .resp_codes = {
        [0 ... IMS_RADIO_RESP_COUNT - 1] = -1,
        MTK_RADIO_EXT_IMS_CALL_2_0(MAP_IMS_RESP)
    },
    .ind_codes = {
        [0 ... IMS_RADIO_IND_COUNT - 1] = -1,
        IMS_RADIO_INDICATION_2_0(MAP_IND)
    },
    .mtk_resp_codes = {
        [0 ... MTK_RADIO_RESP_COUNT - 1] = -1,
        MTK_RADIO_EXT_MTK_CALL_2_0(MAP_MTK_RESP)
    },
    .mwi_ind_codes = {
        [0 ... MTK_RADIO_MWI_IND_COUNT - 1] = -1,
        MTK_RADIO_MWI_IND_CODES_2_0(MAP_MWI_IND)
    },
    .voice_req_codes = { [0 ... MTK_RADIO_VOICE_REQ_COUNT - 1] = -1 },
    .voice_resp_codes = { [0 ... MTK_RADIO_VOICE_RESP_COUNT - 1] = -1 },
    .voice_ind_codes = { [0 ... MTK_RADIO_VOICE_IND_COUNT - 1] = -1 },
    .client_id = -1,
    .req_name = mtk_radio_ext_hidl_2_0_req_name,
    .resp_name = mtk_radio_ext_hidl_2_0_resp_name,
    .ind_name = mtk_radio_ext_hidl_2_0_ind_name,
    .read_response_info = mtk_radio_ext_hidl_read_response_info,
    .read_send_sms_result = mtk_radio_ext_hidl_read_send_sms_result,
    .response_aidl_iface = mtk_radio_ext_hidl_response_aidl_iface,
    .handle_indication = mtk_radio_ext_hidl_handle_indication,
    .handle_ims_indication = mtk_radio_ext_hidl_handle_ims_indication,
    .sms_ims_message = mtk_radio_ext_hidl_sms_ims_message,
    .set_wifi_enabled_args = mtk_radio_ext_hidl_set_wifi_enabled_args,
    .set_wifi_ip_address_args = mtk_radio_ext_hidl_legacy_set_wifi_ip_address_args,
    .strings_args = mtk_radio_ext_hidl_strings_args,
    .wifi_associated_args = mtk_radio_ext_hidl_2_0_wifi_associated_args,
    .location_info_args = mtk_radio_ext_hidl_2_0_location_info_args,
    .conf_member_args = mtk_radio_ext_hidl_conf_member_args,
    .read_strings = mtk_radio_ext_hidl_read_strings,
    .read_ints = mtk_radio_ext_hidl_read_ints,
    .initialize = mtk_radio_ext_hidl_initialize
};

const MtkRadioExtIface mtk_radio_ext_iface_hidl_3_0 = {
    .type = MTK_RADIO_IFACE_HIDL,
    .version = MTK_RADIO_INTERFACE_3_0,
    .radio_iface = MTK_RADIO_3_0,
    .ims_response_iface = MTK_RADIO_IMS_RESPONSE_3_0,
    .ims_indication_iface = MTK_RADIO_IMS_INDICATION_3_0,
    .mtk_response_iface = MTK_RADIO_MTK_RESPONSE_3_0,
    .mtk_indication_iface = MTK_RADIO_MTK_INDICATION_3_0,
    .atci_response_iface = MTK_RADIO_ATCI_RESPONSE_3_0,
    .atci_indication_iface = MTK_RADIO_ATCI_INDICATION_3_0,
    .mwi_response_iface = MTK_RADIO_MWI_RESPONSE_3_0,
    .mwi_indication_iface = MTK_RADIO_MWI_INDICATION_3_0,
    .voice_iface = NULL,
    .voice_response_iface = NULL,
    .voice_indication_iface = NULL,
    .req_codes = {
        [0 ... MTK_RADIO_REQ_COUNT - 1] = -1,
        MAP_REQ_SYNC(3_0, SET_RESPONSE_FUNCTIONS_MTK)
        MAP_REQ_SYNC(3_0, SET_RESPONSE_FUNCTIONS_IMS)
        MAP_REQ_SYNC(3_0, RESPONSE_ACKNOWLEDGEMENT_MTK)
        MAP_REQ_SYNC(3_0, SET_RESPONSE_FUNCTIONS_FOR_ATCI)
        MAP_REQ_SYNC(3_0, SEND_ATCI_REQUEST)
        MAP_REQ_SYNC(3_0, ACKNOWLEDGE_LAST_INCOMING_GSM_SMS_EX)
        MAP_REQ_SYNC(3_0, SET_RESPONSE_FUNCTIONS_MWI)
        MAP_REQ_SYNC(3_0, SET_WFC_PROFILE)
        MAP_REQ_SYNC(3_0, SET_WIFI_ASSOCIATED)
        MAP_REQ_SYNC(3_0, SET_WIFI_SIGNAL_LEVEL)
        MAP_REQ_SYNC(3_0, SET_LOCATION_INFO)
        MTK_RADIO_EXT_IMS_CALL_3_0(MAP_REQ)
        MTK_RADIO_EXT_MTK_CALL_3_0(MAP_REQ)
    },
    .aidl_req_iface = {
        [0 ... MTK_RADIO_REQ_COUNT - 1] = MTK_AIDL_NONE
    },
    .resp_codes = {
        [0 ... IMS_RADIO_RESP_COUNT - 1] = -1,
        MTK_RADIO_EXT_IMS_CALL_3_0(MAP_IMS_RESP)
    },
    .ind_codes = {
        [0 ... IMS_RADIO_IND_COUNT - 1] = -1,
        IMS_RADIO_INDICATION_3_0(MAP_IND)
    },
    .mtk_resp_codes = {
        [0 ... MTK_RADIO_RESP_COUNT - 1] = -1,
        MTK_RADIO_EXT_MTK_CALL_3_0(MAP_MTK_RESP)
    },
    .mwi_ind_codes = {
        [0 ... MTK_RADIO_MWI_IND_COUNT - 1] = -1,
        MTK_RADIO_MWI_IND_CODES_3_0(MAP_MWI_IND)
    },
    .voice_req_codes = { [0 ... MTK_RADIO_VOICE_REQ_COUNT - 1] = -1 },
    .voice_resp_codes = { [0 ... MTK_RADIO_VOICE_RESP_COUNT - 1] = -1 },
    .voice_ind_codes = { [0 ... MTK_RADIO_VOICE_IND_COUNT - 1] = -1 },
    .client_id = -1,
    .req_name = mtk_radio_ext_hidl_3_0_req_name,
    .resp_name = mtk_radio_ext_hidl_3_0_resp_name,
    .ind_name = mtk_radio_ext_hidl_3_0_ind_name,
    .read_response_info = mtk_radio_ext_hidl_read_response_info,
    .read_send_sms_result = mtk_radio_ext_hidl_read_send_sms_result,
    .response_aidl_iface = mtk_radio_ext_hidl_response_aidl_iface,
    .handle_indication = mtk_radio_ext_hidl_handle_indication,
    .handle_ims_indication = mtk_radio_ext_hidl_handle_ims_indication,
    .sms_ims_message = mtk_radio_ext_hidl_sms_ims_message,
    .set_wifi_enabled_args = mtk_radio_ext_hidl_set_wifi_enabled_args,
    .set_wifi_ip_address_args = mtk_radio_ext_hidl_3_0_set_wifi_ip_address_args,
    .strings_args = mtk_radio_ext_hidl_strings_args,
    .conf_member_args = mtk_radio_ext_hidl_conf_member_args,
    .read_strings = mtk_radio_ext_hidl_read_strings,
    .read_ints = mtk_radio_ext_hidl_read_ints,
    .initialize = mtk_radio_ext_hidl_initialize
};

#pragma GCC diagnostic pop
