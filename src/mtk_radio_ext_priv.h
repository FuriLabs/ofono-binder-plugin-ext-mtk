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

#ifndef MTK_RADIO_EXT_PRIV_H
#define MTK_RADIO_EXT_PRIV_H

#include <glib-object.h>
#include <gbinder.h>
#include <gutil_idlepool.h>

#include "mtk_radio_ext.h"
#include "mtk_radio_ext_iface.h"
#include "dbus_ext.h"

struct mtk_radio_ext {
    GObject parent;
    char* slot;
    const MtkRadioExtIface* iface;
    GBinderClient* client;
    GBinderRemoteObject* remote;
    MTK_RADIO_IFACE_TYPE iface_type;
    MTK_RADIO_INTERFACE iface_version;
    GBinderLocalObject* ims_response;
    GBinderLocalObject* ims_indication;
    GBinderLocalObject* mtk_response;
    GBinderLocalObject* mtk_indication;
    /* IAtciResponse/IAtciIndication (NULL if not supported) */
    DBusExt* dbus;
    GBinderLocalObject* atci_response;
    GBinderLocalObject* atci_indication;
    /* IMwiRadioResponse/IMwiRadioIndication (NULL if not supported) */
    GBinderLocalObject* mwi_response;
    GBinderLocalObject* mwi_indication;
    /* AIDL voice interface (NULL for HIDL) */
    GBinderClient* voice_client;
    GBinderRemoteObject* voice_remote;
    GBinderClient* modem_client; /* AIDL IMtkRadioExModem, for AT commands */
    GBinderLocalObject* voice_response;
    GBinderLocalObject* voice_indication;
    GUtilIdlePool* pool;
    GHashTable* requests;
    MtkUtilImsBearerState ims_bearer_state;
    MTK_IMS_BEARER ims_bearer;
};

GBinderLocalReply*
mtk_radio_ext_response(
    GBinderLocalObject* obj,
    GBinderRemoteRequest* req,
    guint code,
    guint flags,
    int* status,
    void* user_data) G_GNUC_INTERNAL;

GBinderLocalReply*
mtk_radio_ext_indication(
    GBinderLocalObject* obj,
    GBinderRemoteRequest* req,
    guint code,
    guint flags,
    int* status,
    void* user_data) G_GNUC_INTERNAL;

gint32
mtk_radio_ext_req_code_for(
    MtkRadioExt* self,
    MTK_RADIO_REQ req_id) G_GNUC_INTERNAL;

gint32
mtk_radio_ext_voice_req_code_for(
    MtkRadioExt* self,
    MTK_RADIO_VOICE_REQ req_id) G_GNUC_INTERNAL;

guint
mtk_radio_ext_new_req_id(void) G_GNUC_INTERNAL;

gulong
mtk_radio_ext_call(
    MtkRadioExt* self,
    gint32 code,
    gint32 serial,
    MTK_AIDL_INTERFACE aidl_iface,
    GBinderLocalRequest* req,
    GBinderClientReplyFunc reply,
    GDestroyNotify destroy,
    void* user_data) G_GNUC_INTERNAL;

/* setResponseFunctionsMwi, where the interface has it */
void
mtk_radio_ext_init_mwi(
    MtkRadioExt* self,
    GBinderServiceManager* sm) G_GNUC_INTERNAL;

void
mtk_radio_ext_log_req(
    MtkRadioExt* self,
    MTK_AIDL_INTERFACE aidl_iface,
    guint32 code,
    guint32 serial) G_GNUC_INTERNAL;

void
mtk_radio_ext_dump_request(
    GBinderLocalRequest* args) G_GNUC_INTERNAL;

void
mtk_radio_ext_emit_call_info(
    MtkRadioExt* self,
    guint call_id,
    guint msg_type,
    guint call_mode,
    const char* number) G_GNUC_INTERNAL;

void
mtk_radio_ext_emit_econf(
    MtkRadioExt* self,
    const char* conf_call_id,
    const char* op,
    const char* result,
    const char* joined_call_id) G_GNUC_INTERNAL;

void
mtk_radio_ext_emit_conf_info(
    MtkRadioExt* self,
    const char* const* user_addrs,
    const char* const* statuses,
    guint count) G_GNUC_INTERNAL;

void
mtk_radio_ext_emit_sms_status_report(
    MtkRadioExt* self,
    const void* pdu,
    guint pdu_len) G_GNUC_INTERNAL;

void
mtk_radio_ext_emit_new_sms(
    MtkRadioExt* self,
    const void* pdu,
    guint pdu_len) G_GNUC_INTERNAL;

void
mtk_radio_ext_emit_ims_reg_status(
    MtkRadioExt* self,
    guint report_type) G_GNUC_INTERNAL;

void
mtk_radio_ext_emit_ims_registration_info(
    MtkRadioExt* self,
    gint register_state,
    gint capability) G_GNUC_INTERNAL;

/* +EIREG (imsRegInfoInd) */
void
mtk_radio_ext_handle_eireg(
    MtkRadioExt* self,
    const gint32* info,
    gsize count) G_GNUC_INTERNAL;

/* callRatIndication */
void
mtk_radio_ext_handle_call_rat(
    MtkRadioExt* self,
    int domain,
    int rat) G_GNUC_INTERNAL;

void
mtk_radio_ext_ims_bearer_state_confirm(
    MtkRadioExt* self,
    gint32 aid,
    gint32 action) G_GNUC_INTERNAL;

void
mtk_radio_ext_submit_call_indication(
    MtkRadioExt* self,
    const IncomingCallNotification* notification) G_GNUC_INTERNAL;

#endif /* MTK_RADIO_EXT_PRIV_H */
