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

#ifndef MTK_RADIO_EXT_AIDL_TYPES_H
#define MTK_RADIO_EXT_AIDL_TYPES_H

#include "mtk_radio_ext_types.h"

/*
 * AIDL interface descriptors.
 * In AIDL, the single HIDL IMtkRadioEx service is split into separate
 * services per functional domain. We currently use two:
 *   - IMtkRadioExIms   (IMS, config, WiFi, SMS)
 *   - IMtkRadioExVoice (hangup, call indication, incoming call)
 */
#define MTK_RADIO_AIDL_IMS \
    "vendor.mediatek.hardware.mtkradioex.ims.IMtkRadioExIms"
#define MTK_RADIO_AIDL_IMS_RESPONSE \
    "vendor.mediatek.hardware.mtkradioex.ims.IMtkRadioExImsResponse"
#define MTK_RADIO_AIDL_IMS_INDICATION \
    "vendor.mediatek.hardware.mtkradioex.ims.IMtkRadioExImsIndication"

#define MTK_RADIO_AIDL_VOICE \
    "vendor.mediatek.hardware.mtkradioex.voice.IMtkRadioExVoice"
#define MTK_RADIO_AIDL_VOICE_RESPONSE \
    "vendor.mediatek.hardware.mtkradioex.voice.IMtkRadioExVoiceResponse"
#define MTK_RADIO_AIDL_VOICE_INDICATION \
    "vendor.mediatek.hardware.mtkradioex.voice.IMtkRadioExVoiceIndication"

/* IMwiRadioResponse and IMwiRadioIndication, for Wi-Fi calling */
#define MTK_RADIO_AIDL_MWI_RESPONSE \
    "vendor.mediatek.hardware.mtkradioex.mwi.IMwiRadioResponse"
#define MTK_RADIO_AIDL_MWI_INDICATION \
    "vendor.mediatek.hardware.mtkradioex.mwi.IMwiRadioIndication"

/*
 * IMwiRadioIndication offsets, ordered unlike HIDL's.
 * c(offset, NAME)
 */
#define MTK_RADIO_AIDL_MWI_IND_CODES(c) \
    c(0, ON_LOCATION_REQUEST) \
    c(1, ON_NATT_KEEP_ALIVE_CHANGED) \
    c(2, ON_PDN_HANDOVER) \
    c(3, ON_WFC_PDN_ERROR) \
    c(4, ON_WFC_PDN_STATE_CHANGED) \
    c(5, ON_WIFI_LOCK) \
    c(6, ON_WIFI_MONITORING_THRESHOULD_CHANGED) \
    c(7, ON_WIFI_PDN_ACTIVATE) \
    c(8, ON_WIFI_PDN_OOS) \
    c(9, ON_WIFI_PING_REQUEST) \
    c(10, ON_WIFI_ROVEOUT)

/* IMtkRadioExModem takes AT commands, IAtciResponse brings the answers */
#define MTK_RADIO_AIDL_MODEM \
    "vendor.mediatek.hardware.mtkradioex.modem.IMtkRadioExModem"
#define MTK_RADIO_AIDL_ATCI_RESPONSE \
    "vendor.mediatek.hardware.mtkradioex.atci.IAtciResponse"
#define MTK_RADIO_AIDL_ATCI_INDICATION \
    "vendor.mediatek.hardware.mtkradioex.atci.IAtciIndication"

/* IMtkRadioExModem and IAtciResponse transaction codes */
#define MTK_RADIO_AIDL_MODEM_REQ_SEND_ATCI_REQUEST AIDL_FC(7)
#define MTK_RADIO_AIDL_MODEM_REQ_RESPONSE_ACKNOWLEDGEMENT_MTK AIDL_FC(24)
#define MTK_RADIO_AIDL_MODEM_REQ_SET_RESPONSE_FUNCTIONS_FOR_ATCI AIDL_FC(28)
#define MTK_RADIO_AIDL_ATCI_RESP_SEND_ATCI_RESPONSE AIDL_FC(0)

#define MTK_AIDL_CLIENT_IMS 1 /* used for clientId in AIDL requests */
#define MTK_AIDL_CLIENT_SLOT 0 /* the RIL answers ATCI on clientId 0 only */

/*
 * AIDL transaction codes = FIRST_CALL_TRANSACTION + offset.
 * FIRST_CALL_TRANSACTION = 1 in the Android binder protocol.
 */
#define AIDL_FIRST_CALL_TRANSACTION 1
#define AIDL_FC(offset) (AIDL_FIRST_CALL_TRANSACTION + (offset))

/* IMtkRadioExIms request transaction codes */
/* c(offset, callName, CALL_NAME) */
#define MTK_RADIO_AIDL_IMS_CALL(c) \
    c(0,  imsBearerStateConfirm,  IMS_BEARER_STATE_CONFIRM) \
    c(3,  acknowledgeLastIncomingGsmSmsEx, ACKNOWLEDGE_LAST_INCOMING_GSM_SMS_EX) \
    c(4,  sendImsSmsEx,           SEND_IMS_SMS_EX) \
    c(11, setImsRegistrationReport, SET_IMS_REGISTRATION_REPORT) \
    c(24, controlImsConferenceCallMember, \
        CONTROL_IMS_CONFERENCE_CALL_MEMBER) \
    c(38, setImsCfgFeatureValue,  SET_IMS_CFG_FEATURE_VALUE) \
    c(40, setImscfg,              SET_IMS_CFG) \
    c(42, setWfcProfile,          SET_WFC_PROFILE) \
    c(48, setLocationInfo,        SET_LOCATION_INFO) \
    c(50, setWfcConfig,           SET_WFC_CONFIG) \
    c(51, setWifiAssociated,      SET_WIFI_ASSOCIATED) \
    c(52, setWifiEnabled,         SET_WIFI_ENABLED) \
    c(53, setWifiIpAddress,       SET_WIFI_IP_ADDRESS) \
    c(55, setWifiSignalLevel,     SET_WIFI_SIGNAL_LEVEL) \
    c(56, responseAcknowledgementMtk, RESPONSE_ACKNOWLEDGEMENT_MTK) \
    c(57, setResponseFunctionsMtk, SET_RESPONSE_FUNCTIONS_IMS) \
    c(58, setResponseFunctionsMwi, SET_RESPONSE_FUNCTIONS_MWI)

/* IMtkRadioExImsResponse transaction codes */
/* c(offset, callName, CALL_NAME) */
#define MTK_RADIO_AIDL_IMS_RESP(c) \
    c(0,  imsBearerStateConfirmResponse, IMS_BEARER_STATE_CONFIRM) \
    c(4,  sendImsSmsExResponse,          SEND_IMS_SMS_EX) \
    c(29, controlImsConferenceCallMemberResponse, \
        CONTROL_IMS_CONFERENCE_CALL_MEMBER) \
    c(34, setImscfgResponse,             SET_IMS_CFG) \
    c(36, setImsCfgFeatureValueResponse, SET_IMS_CFG_FEATURE_VALUE)

/* IMtkRadioExImsIndication transaction codes */
/* e(offset, name, NAME) */
#define MTK_RADIO_AIDL_IMS_IND(e) \
    e(0,  imsBearerStateNotify,           IMS_BEARER_STATE_NOTIFY) \
    e(1,  imsBearerInit,                  IMS_BEARER_INIT) \
    e(2,  imsDataInfoNotify,              IMS_DATA_INFO_NOTIFY) \
    e(3,  cdmaNewSmsEx,                   CDMA_NEW_SMS_EX) \
    e(4,  newSmsStatusReportEx,           NEW_SMS_STATUS_REPORT_EX) \
    e(5,  newSmsEx,                       NEW_SMS_EX) \
    e(6,  rttModifyResponse,              RTT_MODIFY_RESPONSE) \
    e(7,  rttTextReceive,                 RTT_TEXT_RECEIVE) \
    e(8,  rttCapabilityIndication,        RTT_CAPABILITY_INDICATION) \
    e(9,  rttModifyRequestReceive,        RTT_MODIFY_REQUEST_RECEIVE) \
    e(10, audioIndication,                AUDIO_INDICATION) \
    e(11, sendVopsIndication,             SEND_VOPS_INDICATION) \
    e(12, volteSetting,                   VOLTE_SETTING) \
    e(13, imsRegistrationInfo,            IMS_REGISTRATION_INFO) \
    e(14, imsSupportEcc,                  IMS_SUPPORT_ECC) \
    e(15, sipRegInfoInd,                  SIP_REG_INFO_IND) \
    e(16, imsRegStatusReport,             IMS_REG_STATUS_REPORT) \
    e(17, imsRegInfoInd,                  IMS_REG_INFO_IND) \
    e(18, eregrtInfoInd,                  EREG_RT_INFO_IND) \
    e(19, imsRegFlagInd,                  IMS_REG_FLAG_IND) \
    e(20, imsRtpInfo,                     IMS_RTP_INFO) \
    e(21, onXui,                          ON_XUI) \
    e(22, onUssi,                         ON_USSI) \
    e(23, onVolteSubscription,            ON_VOLTE_SUBSCRIPTION) \
    e(24, videoCapabilityIndicator,       VIDEO_CAPABILITY_INDICATOR) \
    e(25, videoRingtoneEventInd,          VIDEO_RINGTONE_EVENT_IND) \
    e(26, onMDInternetUsageInd,           ON_MD_INTERNET_USAGE_IND) \
    e(27, ectIndication,                  ECT_INDICATION) \
    e(28, callInfoIndication,             CALL_INFO_INDICATION) \
    e(29, callmodChangeIndicator,         CALLMOD_CHANGE_INDICATOR) \
    e(30, econfResultIndication,          ECONF_RESULT_INDICATION) \
    e(31, sipCallProgressIndicator,       SIP_CALL_PROGRESS_INDICATOR) \
    e(32, imsConferenceInfoIndication,    IMS_CONFERENCE_INFO_INDICATION) \
    e(33, lteMessageWaitingIndication,    LTE_MESSAGE_WAITING_INDICATION) \
    e(34, imsDialogIndication,            IMS_DIALOG_INDICATION) \
    e(35, noEmergencyCallbackMode,        NO_EMERGENCY_CALLBACK_MODE) \
    e(36, imsRedialEmergencyIndication,   IMS_REDIAL_EMERGENCY_INDICATION) \
    e(37, speechCodecInfoIndication,      SPEECH_CODEC_INFO_INDICATION) \
    e(38, imsEventPackageIndication,      IMS_EVENT_PACKAGE_INDICATION) \
    e(39, sipHeaderReport,                SIP_HEADER_REPORT) \
    e(40, callRatIndication,              CALL_RAT_INDICATION) \
    e(41, imsCfgDynamicImsSwitchComplete, IMS_CFG_DYNAMIC_IMS_SWITCH_COMPLETE) \
    e(42, imsCfgConfigChanged,            IMS_CFG_CONFIG_CHANGED) \
    e(43, imsCfgFeatureChanged,           IMS_CFG_FEATURE_CHANGED) \
    e(44, imsCfgConfigLoaded,             IMS_CFG_CONFIG_LOADED) \
    e(45, onSsacStatus,                   ON_SSAC_STATUS)

/* IMtkRadioExVoice request transaction codes */
/* c(offset, callName, CALL_NAME) */
#define MTK_RADIO_AIDL_VOICE_CALL(c) \
    c(0,  hangupAll,                    HANGUP_ALL) \
    c(11, setCallIndication,            SET_CALL_INDICATION) \
    c(24, responseAcknowledgementMtk,   RESPONSE_ACKNOWLEDGEMENT_MTK) \
    c(25, setResponseFunctionsMtk,      SET_RESPONSE_FUNCTIONS_MTK) \
    c(26, setResponseFunctionsMtkIms,   SET_RESPONSE_FUNCTIONS_MTK_IMS)

/* IMtkRadioExVoiceResponse transaction codes */
/* c(offset, callName, CALL_NAME) */
#define MTK_RADIO_AIDL_VOICE_RESP(c) \
    c(0,  hangupAllResponse,          HANGUP_ALL) \
    c(10, setCallIndicationResponse,  SET_CALL_INDICATION)

/* IMtkRadioExVoiceIndication transaction codes */
/* e(offset, name, NAME) */
#define MTK_RADIO_AIDL_VOICE_IND(e) \
    e(7,  incomingCallIndication,     INCOMING_CALL_INDICATION)

/* IMtkRadioExIms request codes */
typedef enum mtk_radio_aidl_ims_req {
    /* vendor.mediatek.hardware.mtkradioex.ims.IMtkRadioExIms */
#define MTK_RADIO_AIDL_IMS_REQ_(offset, name, NAME) \
    MTK_RADIO_AIDL_IMS_REQ_##NAME = AIDL_FC(offset), /* name */
    MTK_RADIO_AIDL_IMS_CALL(MTK_RADIO_AIDL_IMS_REQ_)
#undef MTK_RADIO_AIDL_IMS_REQ_
} MTK_RADIO_AIDL_IMS_REQ;

/* IMtkRadioExImsResponse response codes */
typedef enum mtk_radio_aidl_ims_resp {
    /* vendor.mediatek.hardware.mtkradioex.ims.IMtkRadioExImsResponse */
#define MTK_RADIO_AIDL_IMS_RESP_(offset, name, NAME) \
    MTK_RADIO_AIDL_IMS_RESP_##NAME = AIDL_FC(offset), /* name */
    MTK_RADIO_AIDL_IMS_RESP(MTK_RADIO_AIDL_IMS_RESP_)
#undef MTK_RADIO_AIDL_IMS_RESP_
} MTK_RADIO_AIDL_IMS_RESP;

/* IMtkRadioExImsIndication indication codes */
typedef enum mtk_radio_aidl_ims_ind {
    /* vendor.mediatek.hardware.mtkradioex.ims.IMtkRadioExImsIndication */
#define MTK_RADIO_AIDL_IMS_IND_(offset, name, NAME) \
    MTK_RADIO_AIDL_IMS_IND_##NAME = AIDL_FC(offset), /* name */
    MTK_RADIO_AIDL_IMS_IND(MTK_RADIO_AIDL_IMS_IND_)
#undef MTK_RADIO_AIDL_IMS_IND_
} MTK_RADIO_AIDL_IMS_IND;

/* IMtkRadioExVoice request codes */
typedef enum mtk_radio_aidl_voice_req {
    /* vendor.mediatek.hardware.mtkradioex.voice.IMtkRadioExVoice */
#define MTK_RADIO_AIDL_VOICE_REQ_(offset, name, NAME) \
    MTK_RADIO_AIDL_VOICE_REQ_##NAME = AIDL_FC(offset), /* name */
    MTK_RADIO_AIDL_VOICE_CALL(MTK_RADIO_AIDL_VOICE_REQ_)
#undef MTK_RADIO_AIDL_VOICE_REQ_
} MTK_RADIO_AIDL_VOICE_REQ;

/* IMtkRadioExVoiceResponse response codes */
typedef enum mtk_radio_aidl_voice_resp {
    /* vendor.mediatek.hardware.mtkradioex.voice.IMtkRadioExVoiceResponse */
#define MTK_RADIO_AIDL_VOICE_RESP_(offset, name, NAME) \
    MTK_RADIO_AIDL_VOICE_RESP_##NAME = AIDL_FC(offset), /* name */
    MTK_RADIO_AIDL_VOICE_RESP(MTK_RADIO_AIDL_VOICE_RESP_)
#undef MTK_RADIO_AIDL_VOICE_RESP_
} MTK_RADIO_AIDL_VOICE_RESP;

/* IMtkRadioExVoiceIndication indication codes */
typedef enum mtk_radio_aidl_voice_ind {
    /* vendor.mediatek.hardware.mtkradioex.voice.IMtkRadioExVoiceIndication */
#define MTK_RADIO_AIDL_VOICE_IND_(offset, name, NAME) \
    MTK_RADIO_AIDL_VOICE_IND_##NAME = AIDL_FC(offset), /* name */
    MTK_RADIO_AIDL_VOICE_IND(MTK_RADIO_AIDL_VOICE_IND_)
#undef MTK_RADIO_AIDL_VOICE_IND_
} MTK_RADIO_AIDL_VOICE_IND;

#endif /* MTK_RADIO_EXT_AIDL_TYPES_H */

/*
 * Local Variables:
 * mode: C
 * c-basic-offset: 4
 * indent-tabs-mode: nil
 * End:
 */
