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

#ifndef MTK_RADIO_EXT_2_0_TYPES_H
#define MTK_RADIO_EXT_2_0_TYPES_H

#include "mtk_radio_ext_types.h"

#define MTK_RADIO_IFACE_2_0_PREFIX    "vendor.mediatek.hardware.mtkradioex@2.0::"
#define MTK_RADIO_IFACE_2_0(x)        MTK_RADIO_IFACE_2_0_PREFIX x
#define MTK_RADIO_2_0                 MTK_RADIO_IFACE_2_0("IMtkRadioEx")
#define MTK_RADIO_IMS_RESPONSE_2_0    MTK_RADIO_IFACE_2_0("IImsRadioResponse")
#define MTK_RADIO_IMS_INDICATION_2_0  MTK_RADIO_IFACE_2_0("IImsRadioIndication")
#define MTK_RADIO_MTK_RESPONSE_2_0    MTK_RADIO_IFACE_2_0("IMtkRadioExResponse")
#define MTK_RADIO_MTK_INDICATION_2_0  MTK_RADIO_IFACE_2_0("IMtkRadioExIndication")
#define MTK_RADIO_ATCI_RESPONSE_2_0   MTK_RADIO_IFACE_2_0("IAtciResponse")
#define MTK_RADIO_ATCI_INDICATION_2_0 MTK_RADIO_IFACE_2_0("IAtciIndication")
#define MTK_RADIO_MWI_RESPONSE_2_0    MTK_RADIO_IFACE_2_0("IMwiRadioResponse")
#define MTK_RADIO_MWI_INDICATION_2_0  MTK_RADIO_IFACE_2_0("IMwiRadioIndication")

/*
 * IMwiRadioIndication codes, from the vendor's HIDL stubs: the same
 * methods, codes and vec<int32>/vec<string> payloads as in 3.0.
 * c(code, NAME)
 */
#define MTK_RADIO_MWI_IND_CODES_2_0(c) \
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

/* c(req, resp, callName, CALL_NAME) */
#define MTK_RADIO_EXT_MTK_CALL_2_0(c) \
    c(141, 126, setWifiEnabled, SET_WIFI_ENABLED) \
    c(144, 128, setWifiIpAddress, SET_WIFI_IP_ADDRESS)

/* c(req, resp, callName, CALL_NAME) */
#define MTK_RADIO_EXT_IMS_CALL_2_0(c) \
    c(14, 7, setImsEnabled, SET_IMS_ENABLED) \
    c(27, 24, imsBearerStateConfirm, IMS_BEARER_STATE_CONFIRM) \
    c(30, 29, setImsRegistrationReport, SET_IMS_REGISTRATION_REPORT) \
    c(16, 9, setImsCfg, SET_IMS_CFG) \
    c(19, 12, controlImsConferenceCallMember, \
        CONTROL_IMS_CONFERENCE_CALL_MEMBER) \
    c(49, 1, hangupAll, HANGUP_ALL) \
    c(50, 2, setCallIndication, SET_CALL_INDICATION) \
    c(100, 40, sendImsSmsEx, SEND_IMS_SMS_EX) \
    c(154, 44, setImsCfgFeatureValue, SET_IMS_CFG_FEATURE_VALUE)

typedef enum mtk_radio_req_2_0 {
    /* vendor.mediatek.hardware.mtkradioex@2.0::IMtkRadioExt */
    MTK_RADIO_REQ_2_0_RESPONSE_ACKNOWLEDGEMENT_MTK = 1, /* responseAcknowledgementMtk */
    MTK_RADIO_REQ_2_0_SET_RESPONSE_FUNCTIONS_MTK = 2, /* setResponseFunctionsMtk */
    MTK_RADIO_REQ_2_0_SET_RESPONSE_FUNCTIONS_IMS = 3, /* setResponseFunctionsIms */
    MTK_RADIO_REQ_2_0_SET_RESPONSE_FUNCTIONS_FOR_ATCI = 134, /* setResponseFunctionsForAtci */
    MTK_RADIO_REQ_2_0_SEND_ATCI_REQUEST = 135, /* sendAtciRequest */
    MTK_RADIO_REQ_2_0_SET_RESPONSE_FUNCTIONS_MWI = 4, /* setResponseFunctionsMwi */
    MTK_RADIO_REQ_2_0_SET_WFC_PROFILE = 20, /* setWfcProfile */
    /* Separate arguments, where 3.0 takes a vec<string> */
    MTK_RADIO_REQ_2_0_SET_WIFI_ASSOCIATED = 142, /* setWifiAssociated */
    MTK_RADIO_REQ_2_0_SET_WIFI_SIGNAL_LEVEL = 143, /* setWifiSignalLevel */
    MTK_RADIO_REQ_2_0_SET_LOCATION_INFO = 147, /* setLocationInfo */
    MTK_RADIO_REQ_2_0_SET_WFC_CONFIG = 145, /* setWfcConfig */
    MTK_RADIO_REQ_2_0_ACKNOWLEDGE_LAST_INCOMING_GSM_SMS_EX = 101, /* acknowledgeLastIncomingGsmSmsEx */

#define MTK_RADIO_REQ_(req, resp, name, NAME) MTK_RADIO_REQ_2_0_##NAME = req,
    MTK_RADIO_EXT_IMS_CALL_2_0(MTK_RADIO_REQ_)
    MTK_RADIO_EXT_MTK_CALL_2_0(MTK_RADIO_REQ_)
#undef MTK_RADIO_REQ_
} MTK_RADIO_REQ_2_0;

/* Response codes for IMtkRadioExResponse */
typedef enum mtk_radio_resp_2_0 {
    /* vendor.mediatek.hardware.mtkradioex@2.0::IMtkRadioExResponse */
#define MTK_RADIO_RESP_(req, resp, name, NAME) MTK_RADIO_RESP_2_0_##NAME = resp,
    MTK_RADIO_EXT_MTK_CALL_2_0(MTK_RADIO_RESP_)
#undef MTK_RADIO_RESP_
} MTK_RADIO_RESP_2_0;

/* Response codes for IImsRadioResponse */
typedef enum ims_radio_resp_2_0 {
    /* vendor.mediatek.hardware.mtkradioex@2.0::IImsRadioResponse */
#define MTK_RADIO_RESP_(req, resp, name, NAME) IMS_RADIO_RESP_2_0_##NAME = resp,
    MTK_RADIO_EXT_IMS_CALL_2_0(MTK_RADIO_RESP_)
#undef MTK_RADIO_RESP_
} IMS_RADIO_RESP_2_0;

/* e(code, name, NAME) */
#define IMS_RADIO_INDICATION_2_0(e) \
    e(1, incomingCallIndication, INCOMING_CALL_INDICATION) \
    e(2, callInfoIndication, CALL_INFO_INDICATION) \
    e(3, econfResultIndication, ECONF_RESULT_INDICATION) \
    e(4, sipCallProgressIndicator, SIP_CALL_PROGRESS_INDICATOR) \
    e(5, callmodChangeIndicator, CALLMOD_CHANGE_INDICATOR) \
    e(6, videoCapabilityIndicator, VIDEO_CAPABILITY_INDICATOR) \
    e(7, onUssi, ON_USSI) \
    e(8, getProvisionDone, GET_PROVISION_DONE) \
    e(9, onXui, ON_XUI) \
    e(10, onVolteSubscription, ON_VOLTE_SUBSCRIPTION) \
    e(11, suppSvcNotify, SUPP_SVC_NOTIFY) \
    e(12, imsEventPackageIndication, IMS_EVENT_PACKAGE_INDICATION) \
    e(13, imsRegistrationInfo, IMS_REGISTRATION_INFO) \
    e(14, imsEnableDone, IMS_ENABLE_DONE) \
    e(15, imsDisableDone, IMS_DISABLE_DONE) \
    e(16, imsEnableStart, IMS_ENABLE_START) \
    e(17, imsDisableStart, IMS_DISABLE_START) \
    e(18, ectIndication, ECT_INDICATION) \
    e(19, volteSetting, VOLTE_SETTING) \
    e(20, imsBearerStateNotify, IMS_BEARER_STATE_NOTIFY) \
    e(21, imsBearerInit, IMS_BEARER_INIT) \
    e(22, imsDeregDone, IMS_DEREG_DONE) \
    e(23, multiImsCount, MULTI_IMS_COUNT) \
    e(24, imsSupportEcc, IMS_SUPPORT_ECC) \
    e(25, imsRadioInfoChange, IMS_RADIO_INFO_CHANGE) \
    e(26, speechCodecInfoIndication, SPEECH_CODEC_INFO_INDICATION) \
    e(27, imsConferenceInfoIndication, IMS_CONFERENCE_INFO_INDICATION) \
    e(28, lteMessageWaitingIndication, LTE_MESSAGE_WAITING_INDICATION) \
    e(29, imsDialogIndication, IMS_DIALOG_INDICATION) \
    e(30, imsCfgDynamicImsSwitchComplete, IMS_CFG_DYNAMIC_IMS_SWITCH_COMPLETE) \
    e(31, imsCfgFeatureChanged, IMS_CFG_FEATURE_CHANGED) \
    e(32, imsCfgConfigChanged, IMS_CFG_CONFIG_CHANGED) \
    e(33, imsCfgConfigLoaded, IMS_CFG_CONFIG_LOADED) \
    e(34, imsDataInfoNotify, IMS_DATA_INFO_NOTIFY) \
    e(35, newSmsEx, NEW_SMS_EX) \
    e(36, newSmsStatusReportEx, NEW_SMS_STATUS_REPORT_EX) \
    e(37, cdmaNewSmsEx, CDMA_NEW_SMS_EX) \
    e(38, noEmergencyCallbackMode, NO_EMERGENCY_CALLBACK_MODE) \
    e(39, imsRedialEmergencyIndication, IMS_REDIAL_EMERGENCY_INDICATION) \
    e(40, imsRtpInfo, IMS_RTP_INFO) \
    e(41, rttCapabilityIndication, RTT_CAPABILITY_INDICATION) \
    e(42, rttModifyResponse, RTT_MODIFY_RESPONSE) \
    e(43, rttTextReceive, RTT_TEXT_RECEIVE) \
    e(44, rttModifyRequestReceive, RTT_MODIFY_REQUEST_RECEIVE) \
    e(45, audioIndication, AUDIO_INDICATION) \
    e(46, sendVopsIndication, SEND_VOPS_INDICATION) \
    e(47, callAdditionalInfoInd, CALL_ADDITIONAL_INFO_IND) \
    e(48, sipHeaderReport, SIP_HEADER_REPORT) \
    e(49, callRatIndication, CALL_RAT_INDICATION) \
    e(50, sipRegInfoInd, SIP_REG_INFO_IND) \
    e(51, imsRegStatusReport, IMS_REG_STATUS_REPORT) \
    e(52, imsRegInfoInd, IMS_REG_INFO_IND) \
    e(53, onSsacStatus, ON_SSAC_STATUS)

typedef enum ims_radio_ind_2_0 {
    /* vendor.mediatek.hardware.mtkradioex@2.0::IImsRadioIndication */
#define IMS_RADIO_IND_(code, name, NAME) IMS_RADIO_IND_2_0_##NAME = code,
    IMS_RADIO_INDICATION_2_0(IMS_RADIO_IND_)
#undef IMS_RADIO_IND_
} IMS_RADIO_IND_2_0;

#endif /* MTK_RADIO_EXT_2_0_TYPES_H */

/*
 * Local Variables:
 * mode: C
 * c-basic-offset: 4
 * indent-tabs-mode: nil
 * End:
 */
