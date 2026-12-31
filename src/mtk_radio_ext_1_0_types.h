/*
 *  oFono - Open Source Telephony - binder based adaptation MTK plugin
 *
 *  Copyright (C) 2026 TheKit <thekit@disroot.org>
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License version 2 as
 *  published by the Free Software Foundation.
 */

#ifndef MTK_RADIO_EXT_1_0_TYPES_H
#define MTK_RADIO_EXT_1_0_TYPES_H

#include "mtk_radio_ext_types.h"

#define MTK_RADIO_IFACE_1_0_PREFIX    "vendor.mediatek.hardware.mtkradioex@1.0::"
#define MTK_RADIO_IFACE_1_0(x)        MTK_RADIO_IFACE_1_0_PREFIX x
#define MTK_RADIO_1_0                 MTK_RADIO_IFACE_1_0("IMtkRadioEx")
#define MTK_RADIO_IMS_RESPONSE_1_0    MTK_RADIO_IFACE_1_0("IImsRadioResponse")
#define MTK_RADIO_IMS_INDICATION_1_0  MTK_RADIO_IFACE_1_0("IImsRadioIndication")
#define MTK_RADIO_MTK_RESPONSE_1_0    MTK_RADIO_IFACE_1_0("IMtkRadioExResponse")
#define MTK_RADIO_MTK_INDICATION_1_0  MTK_RADIO_IFACE_1_0("IMtkRadioExIndication")
#define MTK_RADIO_ATCI_RESPONSE_1_0   MTK_RADIO_IFACE_1_0("IAtciResponse")
#define MTK_RADIO_ATCI_INDICATION_1_0 MTK_RADIO_IFACE_1_0("IAtciIndication")
#define MTK_RADIO_MWI_RESPONSE_1_0    MTK_RADIO_IFACE_1_0("IMwiRadioResponse")
#define MTK_RADIO_MWI_INDICATION_1_0  MTK_RADIO_IFACE_1_0("IMwiRadioIndication")

/*
 * The codes below come from the proxies in the vendor's
 * vendor.mediatek.hardware.mtkradioex@1.0.so (an MT6771 phone, whose
 * vendor registers 1.0 to 1.9 for imsSlotN). The later 1.x versions add
 * nothing used here, so a 1.x modem is driven through these 1.0 methods.
 * The arguments are as 2.0 takes them.
 */

/*
 * IMwiRadioIndication codes, the same as 2.0's.
 * c(code, NAME)
 */
#define MTK_RADIO_MWI_IND_CODES_1_0(c) \
    c(1, ON_WIFI_MONITORING_THRESHOULD_CHANGED) \
    c(2, ON_WIFI_PDN_ACTIVATE) \
    c(3, ON_WFC_PDN_ERROR) \
    c(4, ON_PDN_HANDOVER) \
    c(5, ON_WIFI_ROVEOUT) \
    c(6, ON_LOCATION_REQUEST) \
    c(7, ON_WFC_PDN_STATE_CHANGED) \
    c(8, ON_NATT_KEEP_ALIVE_CHANGED) \
    c(9, ON_WIFI_PING_REQUEST) \
    c(10, ON_WIFI_PDN_OOS) \
    c(11, ON_WIFI_LOCK)

/*
 * c(req, resp, callName, CALL_NAME). 1.0's IMtkRadioExResponse has no
 * answer to these: the RIL gives them on IMwiRadioResponse (1, 5), and
 * nothing waits for them (they go out untracked), so mtk_resp_codes stays
 * empty.
 */
#define MTK_RADIO_EXT_MTK_CALL_1_0(c) \
    c(140, 1, setWifiEnabled, SET_WIFI_ENABLED) \
    c(143, 5, setWifiIpAddress, SET_WIFI_IP_ADDRESS)

/* c(req, resp, callName, CALL_NAME) */
#define MTK_RADIO_EXT_IMS_CALL_1_0(c) \
    c(13, 7, setImsEnabled, SET_IMS_ENABLED) \
    c(26, 24, imsBearerStateConfirm, IMS_BEARER_STATE_CONFIRM) \
    c(15, 9, setImsCfg, SET_IMS_CFG) \
    c(29, 29, setImsRegistrationReport, SET_IMS_REGISTRATION_REPORT) \
    c(18, 12, controlImsConferenceCallMember, \
        CONTROL_IMS_CONFERENCE_CALL_MEMBER) \
    c(48, 1, hangupAll, HANGUP_ALL) \
    c(49, 2, setCallIndication, SET_CALL_INDICATION) \
    c(97, 40, sendImsSmsEx, SEND_IMS_SMS_EX) \
    c(153, 44, setImsCfgFeatureValue, SET_IMS_CFG_FEATURE_VALUE)

typedef enum mtk_radio_req_1_0 {
    MTK_RADIO_REQ_1_0_RESPONSE_ACKNOWLEDGEMENT_MTK = 1,
    MTK_RADIO_REQ_1_0_SET_RESPONSE_FUNCTIONS_MTK = 2,
    MTK_RADIO_REQ_1_0_SET_RESPONSE_FUNCTIONS_IMS = 3,
    MTK_RADIO_REQ_1_0_SET_RESPONSE_FUNCTIONS_MWI = 4, /* setResponseFunctionsMwi */
    MTK_RADIO_REQ_1_0_SET_WFC_PROFILE = 19, /* setWfcProfile */
    MTK_RADIO_REQ_1_0_ACKNOWLEDGE_LAST_INCOMING_GSM_SMS_EX = 98, /* acknowledgeLastIncomingGsmSmsEx */
    MTK_RADIO_REQ_1_0_SET_RESPONSE_FUNCTIONS_FOR_ATCI = 131, /* setResponseFunctionsForAtci */
    MTK_RADIO_REQ_1_0_SEND_ATCI_REQUEST = 132, /* sendAtciRequest */
    /* Separate arguments, as in 2.0 */
    MTK_RADIO_REQ_1_0_SET_WIFI_ASSOCIATED = 141, /* setWifiAssociated */
    MTK_RADIO_REQ_1_0_SET_WIFI_SIGNAL_LEVEL = 142, /* setWifiSignalLevel */
    MTK_RADIO_REQ_1_0_SET_LOCATION_INFO = 146, /* setLocationInfo */
    MTK_RADIO_REQ_1_0_SET_WFC_CONFIG = 144, /* setWfcConfig */

#define MTK_RADIO_REQ_(req, resp, name, NAME) MTK_RADIO_REQ_1_0_##NAME = req,
    MTK_RADIO_EXT_IMS_CALL_1_0(MTK_RADIO_REQ_)
    MTK_RADIO_EXT_MTK_CALL_1_0(MTK_RADIO_REQ_)
#undef MTK_RADIO_REQ_
} MTK_RADIO_REQ_1_0;

typedef enum ims_radio_resp_1_0 {
#define MTK_RADIO_RESP_(req, resp, name, NAME) IMS_RADIO_RESP_1_0_##NAME = resp,
    MTK_RADIO_EXT_IMS_CALL_1_0(MTK_RADIO_RESP_)
#undef MTK_RADIO_RESP_
} IMS_RADIO_RESP_1_0;

#endif /* MTK_RADIO_EXT_1_0_TYPES_H */
