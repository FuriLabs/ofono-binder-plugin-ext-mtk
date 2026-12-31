/*
 *  oFono - Open Source Telephony - binder based adaptation MTK plugin
 *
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

#ifndef MTK_RADIO_EXT_TYPES_H
#define MTK_RADIO_EXT_TYPES_H

#define MTK_RADIO_IFACE_PREFIX      "vendor.mediatek.hardware.mtkradioex@"

#include "mtk_radio_ext_1_0_types.h"
#include "mtk_radio_ext_2_0_types.h"
#include "mtk_radio_ext_3_0_types.h"

/* MTK Radio interface type (transport) enum */
typedef enum mtk_radio_iface_type {
    MTK_RADIO_IFACE_HIDL,
    MTK_RADIO_IFACE_AIDL
} MTK_RADIO_IFACE_TYPE;

/* MTK Radio interface version enum */
typedef enum mtk_radio_interface {
    MTK_RADIO_INTERFACE_NONE = -1,
    MTK_RADIO_INTERFACE_1_0,
    MTK_RADIO_INTERFACE_2_0,
    MTK_RADIO_INTERFACE_3_0,
    MTK_RADIO_INTERFACE_COUNT
} MTK_RADIO_INTERFACE;

/* ImsConfig.FeatureConstants in AOSP */
typedef enum ims_feature_type {
    FEATURE_TYPE_VOICE_OVER_LTE = 0,
    FEATURE_TYPE_VIDEO_OVER_LTE = 1,
    FEATURE_TYPE_VOICE_OVER_WIFI = 2,
    FEATURE_TYPE_VIDEO_OVER_WIFI = 3,
    FEATURE_TYPE_UT_OVER_LTE = 4,
    FEATURE_TYPE_UT_OVER_WIFI = 5,
} IMS_FEATURE_TYPE;

/*
 * setWifiEnabled's third value (WifiPdnHandler's generateWifiEnableCause).
 * The RIL sends AT+EWIFIEN only with SEND_WIFI, AT+EWIFIAPM only with
 * SEND_APM.
 */
typedef enum wifi_enable_cause {
    WIFI_ENABLE_CAUSE_WFC_IN_APM = 0x01,
    WIFI_ENABLE_CAUSE_WIFI_ON = 0x02,
    WIFI_ENABLE_CAUSE_SEND_WIFI = 0x04,
    WIFI_ENABLE_CAUSE_APM_ON = 0x08,
    WIFI_ENABLE_CAUSE_SEND_APM = 0x10,
} WIFI_ENABLE_CAUSE;

/* setWfcProfile (AT+EWFCP). NONE is ours: the modem keeps its own. */
typedef enum wfc_preference {
    WFC_PREFERENCE_NONE = 0,
    WFC_PREFERENCE_WIFI_PREFERRED = 1,
    WFC_PREFERENCE_CELLULAR_PREFERRED = 2,
    WFC_PREFERENCE_WIFI_ONLY = 3
} WFC_PREFERENCE;

/* setWfcConfig's setting (MwiRIL's WfcConfigType) */
typedef enum wfc_config {
    WFC_CONFIG_WIFI_UEMAC = 0,
    WFC_CONFIG_LOCATION_SETTING = 1,    /* "locenable", "1" or "0" */
    WFC_CONFIG_WIFI_CONN_STATE = 2,
    WFC_CONFIG_PACKET_FORWARD = 3,
    WFC_CONFIG_WIFI_APM_STATE = 4
} WFC_CONFIG;

/* setLocationInfo takes 16 strings, onLocationRequest starts with two */
#define MTK_LOCATION_INFO_COUNT (16)

/* TelephonyManager.NETWORK_TYPES */
/* note: the numeric values are different from RADIO_TECH enum */
typedef enum network_type {
    NETWORK_TYPE_UNKNOWN = 0,
    NETWORK_TYPE_GPRS = 1,
    NETWORK_TYPE_EDGE = 2,
    NETWORK_TYPE_UMTS = 3,
    NETWORK_TYPE_CDMA = 4,
    NETWORK_TYPE_EVDO_0 = 5,
    NETWORK_TYPE_EVDO_A = 6,
    NETWORK_TYPE_1XRTT = 7,
    NETWORK_TYPE_HSDPA = 8,
    NETWORK_TYPE_HSUPA = 9,
    NETWORK_TYPE_HSPA = 10,
    NETWORK_TYPE_IDEN = 11,
    NETWORK_TYPE_EVDO_B = 12,
    NETWORK_TYPE_LTE = 13,
    NETWORK_TYPE_EHRPD = 14,
    NETWORK_TYPE_HSPAP = 15,
    NETWORK_TYPE_GSM = 16,
    NETWORK_TYPE_TD_SCDMA = 17,
    NETWORK_TYPE_IWLAN = 18,
    NETWORK_TYPE_LTE_CA = 19,
    NETWORK_TYPE_NR = 20,
} NETWORK_TYPE;

typedef enum multival_req_islast {
    ISLAST_NULL = -1,
    ISLAST_FALSE = 0,
    ISLAST_TRUE = 1,
} MULTIVAL_REQ_ISLAST;

enum incoming_call_indication_mode {
    IMS_ALLOW_INCOMING_CALL_INDICATION = 0,
    IMS_DISALLOW_INCOMING_CALL_INDICATION = 1,
};

typedef enum ims_reg_status_report_type {
    IMS_REGISTERING,
    IMS_REGISTERED,
    IMS_REGISTER_FAIL
} ImsRegStatusReportType;

typedef enum call_info_msg_type {
    CALL_INFO_MSG_TYPE_SETUP = 0,
    CALL_INFO_MSG_TYPE_ALERT = 2,
    CALL_INFO_MSG_TYPE_CONNECTED = 6,
    CALL_INFO_MSG_TYPE_MO_CALL_ID_ASSIGN = 130,
    CALL_INFO_MSG_TYPE_HELD = 131,
    CALL_INFO_MSG_TYPE_ACTIVE = 132,
    CALL_INFO_MSG_TYPE_DISCONNECTED = 133,
    CALL_INFO_MSG_TYPE_REMOTE_HOLD = 135,
    CALL_INFO_MSG_TYPE_REMOTE_RESUME = 136
} CallInfoMsgType;

typedef struct incoming_call_notification {
    GBinderHidlString callId RADIO_ALIGNED(8);
    GBinderHidlString number RADIO_ALIGNED(8);
    GBinderHidlString type RADIO_ALIGNED(8);
    GBinderHidlString callMode RADIO_ALIGNED(8);
    GBinderHidlString seqNo RADIO_ALIGNED(8);
    GBinderHidlString redirectNumber RADIO_ALIGNED(8);
    GBinderHidlString toNumber RADIO_ALIGNED(8);
} IncomingCallNotification;

/* A party of an IMS conference (imsConferenceInfoIndication) */
typedef struct ims_conf_participant {
    GBinderHidlString user_addr RADIO_ALIGNED(8);
    GBinderHidlString end_point RADIO_ALIGNED(8);
    GBinderHidlString entity RADIO_ALIGNED(8);
    GBinderHidlString display_text RADIO_ALIGNED(8);
    GBinderHidlString status RADIO_ALIGNED(8);
} ImsConfParticipant;

typedef struct ims_reg_status_info {
    guint32 report_type RADIO_ALIGNED(4); /* ImsRegStatusReportType */
    guint32 account_id RADIO_ALIGNED(4);
    guint32 expire_time RADIO_ALIGNED(4);
    guint32 error_code RADIO_ALIGNED(4);
    GBinderHidlString uri RADIO_ALIGNED(8);
    GBinderHidlString error_msg RADIO_ALIGNED(8);
} ImsRegStatusInfo;

typedef struct atci_response_info {
    guint32 type RADIO_ALIGNED(4);
    guint32 serial RADIO_ALIGNED(4);
    guint32 error RADIO_ALIGNED(4);
} AtciResponseInfo;

#endif /* MTK_RADIO_EXT_TYPES_H */

/*
 * Local Variables:
 * mode: C
 * c-basic-offset: 4
 * indent-tabs-mode: nil
 * End:
 */
