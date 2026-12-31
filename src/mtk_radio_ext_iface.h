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

#ifndef MTK_RADIO_EXT_IFACE_H
#define MTK_RADIO_EXT_IFACE_H

#include <stdarg.h>
#include <gbinder.h>

#include "mtk_radio_ext_code_map.h"

typedef struct mtk_radio_ext_iface MtkRadioExtIface;
typedef struct mtk_radio_ext MtkRadioExt;

typedef void (*MtkRadioExtArgWriteFunc)(
    GBinderWriter* args,
    va_list va);

typedef const char* (*MtkRadioExtNameFunc)(
    guint32 code,
    MTK_AIDL_INTERFACE aidl_iface);

typedef void (*MtkRadioExtSmsWriterFunc)(
    GBinderWriter* writer,
    const unsigned char* tpdu,
    int tpdu_len);

/* The values of an MWI indication, NULL if they aren't there */
typedef char** (*MtkRadioExtReadStringsFunc)(
    GBinderReader* reader);

typedef gint32* (*MtkRadioExtReadIntsFunc)(
    GBinderReader* reader,
    guint* count);

typedef gboolean (*MtkRadioExtReadResponseInfoFunc)(
    GBinderReader* reader,
    RadioResponseInfo* out);

typedef gboolean (*MtkRadioExtReadSendSmsResultFunc)(
    const GBinderReader* args,
    guint* msg_ref,
    gint* error_code);

typedef MTK_AIDL_INTERFACE (*MtkRadioExtResponseAidlIfaceFunc)(
    const char* iface_name);

typedef void (*MtkRadioExtDispatchImsIndFunc)(
    void* user_data,
    IMS_RADIO_IND ind_id,
    const GBinderReader* args);

typedef gboolean (*MtkRadioExtHandleIndicationFunc)(
    const MtkRadioExtIface* iface,
    const char* iface_name,
    guint code,
    GBinderReader* args,
    int* status,
    void* user_data,
    MtkRadioExtDispatchImsIndFunc dispatch);

typedef gboolean (*MtkRadioExtHandleImsIndicationFunc)(
    MtkRadioExt* self,
    IMS_RADIO_IND ind_id,
    const GBinderReader* args);

struct mtk_radio_ext_iface {
    MTK_RADIO_IFACE_TYPE type;
    MTK_RADIO_INTERFACE version;

    const char* radio_iface;
    const char* ims_response_iface;
    const char* ims_indication_iface;
    const char* mtk_response_iface;
    const char* mtk_indication_iface;
    const char* atci_response_iface;
    const char* atci_indication_iface;
    /* setResponseFunctionsForAtci is oneway (1.0), else it is answered */
    const char* mwi_response_iface;
    const char* mwi_indication_iface;
    const char* voice_iface;
    const char* voice_response_iface;
    const char* voice_indication_iface;

    gint32 req_codes[MTK_RADIO_REQ_COUNT];
    gint32 resp_codes[IMS_RADIO_RESP_COUNT];
    gint32 ind_codes[IMS_RADIO_IND_COUNT];
    gint32 mtk_resp_codes[MTK_RADIO_RESP_COUNT];
    gint32 mwi_ind_codes[MTK_RADIO_MWI_IND_COUNT];

    gint32 voice_req_codes[MTK_RADIO_VOICE_REQ_COUNT];
    gint32 voice_resp_codes[MTK_RADIO_VOICE_RESP_COUNT];
    gint32 voice_ind_codes[MTK_RADIO_VOICE_IND_COUNT];

    MTK_AIDL_INTERFACE aidl_req_iface[MTK_RADIO_REQ_COUNT];
    gint32 client_id;

    MtkRadioExtNameFunc req_name;
    MtkRadioExtNameFunc resp_name;
    MtkRadioExtNameFunc ind_name;

    MtkRadioExtReadResponseInfoFunc read_response_info;
    MtkRadioExtReadSendSmsResultFunc read_send_sms_result;
    MtkRadioExtResponseAidlIfaceFunc response_aidl_iface;
    MtkRadioExtHandleIndicationFunc handle_indication;
    MtkRadioExtHandleImsIndicationFunc handle_ims_indication;

    MtkRadioExtSmsWriterFunc sms_ims_message;
    MtkRadioExtArgWriteFunc set_wifi_enabled_args;
    /*
     * (const char* ifname, ipv4_addr, ipv6_addr, ipv4_prefix_len,
     * ipv6_prefix_len, ipv4_gateway, ipv6_gateway, dns_count, dns_servers),
     * all of them strings. ipv6_addr is "" without an IPv6 address.
     */
    MtkRadioExtArgWriteFunc set_wifi_ip_address_args;
    /* (gint32 setting, const char* ifname, const char* value) */
    MtkRadioExtArgWriteFunc wfc_config_args;
    /* (const char* const* strings, guint count), a vec<string> or String[] */
    MtkRadioExtArgWriteFunc strings_args;
    /*
     * setWifiAssociated's and setLocationInfo's, given the same strings
     * as strings_args. NULL where they go as those strings.
     */
    MtkRadioExtArgWriteFunc wifi_associated_args;
    MtkRadioExtArgWriteFunc location_info_args;
    /* (gint32 control, guint conf_id, const char* address, guint call_id) */
    MtkRadioExtArgWriteFunc conf_member_args;
    MtkRadioExtReadStringsFunc read_strings;
    MtkRadioExtReadIntsFunc read_ints;

    gboolean (*initialize)(
        MtkRadioExt* self,
        GBinderServiceManager* sm,
        GBinderRemoteObject* remote);
};

extern const MtkRadioExtIface mtk_radio_ext_iface_hidl_1_0;
extern const MtkRadioExtIface mtk_radio_ext_iface_hidl_2_0;
extern const MtkRadioExtIface mtk_radio_ext_iface_hidl_3_0;
extern const MtkRadioExtIface mtk_radio_ext_iface_aidl;

#endif /* MTK_RADIO_EXT_IFACE_H */
