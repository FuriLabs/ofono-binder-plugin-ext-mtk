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

/* c(req, resp, callName, CALL_NAME) */
#define MTK_RADIO_EXT_MTK_CALL_1_0(c) \
    c(140, 1, setWifiEnabled, SET_WIFI_ENABLED) \
    c(143, 4, setWifiIpAddress, SET_WIFI_IP_ADDRESS)

/* c(req, resp, callName, CALL_NAME) */
#define MTK_RADIO_EXT_IMS_CALL_1_0(c) \
    c(13, 7, setImsEnabled, SET_IMS_ENABLED) \
    c(26, 24, imsBearerStateConfirm, IMS_BEARER_STATE_CONFIRM) \
    c(15, 9, setImsCfg, SET_IMS_CFG) \
    c(48, 1, hangupAll, HANGUP_ALL) \
    c(49, 2, setCallIndication, SET_CALL_INDICATION) \
    c(97, 40, sendImsSmsEx, SEND_IMS_SMS_EX) \
    c(153, 44, setImsCfgFeatureValue, SET_IMS_CFG_FEATURE_VALUE)

typedef enum mtk_radio_req_1_0 {
    MTK_RADIO_REQ_1_0_RESPONSE_ACKNOWLEDGEMENT_MTK = 1,
    MTK_RADIO_REQ_1_0_SET_RESPONSE_FUNCTIONS_MTK = 2,
    MTK_RADIO_REQ_1_0_SET_RESPONSE_FUNCTIONS_IMS = 3,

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
