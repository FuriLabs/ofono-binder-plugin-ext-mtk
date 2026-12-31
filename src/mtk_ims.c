/*
 * Copyright (C) 2022 Jolla Ltd.
 * Copyright (C) 2022 Slava Monich <slava.monich@jolla.com>
 * Copyright (C) 2024 TheKit <thekit@disroot.org>
 * Copyright (C) 2024 Furi Labs
 * Copyright (C) 2024 Bardia Moshiri <bardia@furilabs.com>
 *
 * You may use this file under the terms of the BSD license as follows:
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 *   1. Redistributions of source code must retain the above copyright
 *      notice, this list of conditions and the following disclaimer.
 *   2. Redistributions in binary form must reproduce the above copyright
 *      notice, this list of conditions and the following disclaimer in
 *      the documentation and/or other materials provided with the
 *      distribution.
 *   3. Neither the names of the copyright holders nor the names of its
 *      contributors may be used to endorse or promote products derived
 *      from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 * A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 * OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 * The views and conclusions contained in the software and documentation
 * are those of the authors and should not be interpreted as representing
 * any official policies, either expressed or implied.
 */

#include "mtk_ims.h"
#include "mtk_ims_call.h"
#include "mtk_slot.h"
#include "mtk_radio_ext.h"
#include "mtk_radio_ext_types.h"
#include "mtk_util.h"

#include "cm_dbus.h"
#include "nm_dbus.h"

#include <binder_ext_ims_impl.h>

#include <ofono/log.h>
#include <ofono/modem.h>
#include <ofono/netreg.h>
#include <ofono/sim.h>
#include <ofono/watch.h>
#include <gbinder.h>

#include <gutil_macros.h>
#include <gutil_misc.h>

#include <hybris/properties/properties.h>

/* Where oFono's own provisioning finds it */
#ifndef MTK_MBPI_DATABASE
#  define MTK_MBPI_DATABASE \
    "/usr/share/mobile-broadband-provider-info/serviceproviders.xml"
#endif

/* ConnMan's and NetworkManager's strength: the RSSI plus 120, capped */
#define MTK_IMS_RSSI(strength) ((gint32)(strength) - 120)

#define MTK_IMS_MAX_THRESHOLDS (8)

/* MediaTek's switch for Wi-Fi calling in airplane mode */
#define MTK_IMS_WFC_ENABLE_PROP "persist.vendor.mtk.wfc.enable"

typedef GObjectClass MtkImsClass;
typedef struct mtk_ims {
    GObject parent;
    char* slot;
    MtkRadioExt* radio_ext;
    BINDER_EXT_IMS_STATE ims_state;
    NMInfo nm_info;
    CmWatch* cm_watch;
    gulong reg_status_id;
    gulong reg_info_id;
    gulong bearer_id;
    gulong location_id;
    gulong thresholds_id;
    struct ofono_watch* watch;
    gulong online_id;
    gboolean wifi_enabled; /* what the modem was last told */
    guint wfc_preference;
    /* What the modem was last told of the access point */
    gboolean associated;
    char* ssid;
    char* bssid;
    guint mtu;
    char* mac;
    gint32 rssi;
    /* The signal levels the modem wants to hear of */
    gboolean rssi_monitor;
    gint32 thresholds[MTK_IMS_MAX_THRESHOLDS];
    guint n_thresholds;
    guint rssi_band;
    char ifname[PROP_VALUE_MAX];
} MtkIms;

static
void
mtk_ims_iface_init(
    BinderExtImsInterface* iface);

GType mtk_ims_get_type() G_GNUC_INTERNAL;
G_DEFINE_TYPE_WITH_CODE(MtkIms, mtk_ims, G_TYPE_OBJECT,
G_IMPLEMENT_INTERFACE(BINDER_EXT_TYPE_IMS, mtk_ims_iface_init))

#define THIS_TYPE mtk_ims_get_type()
#define THIS(obj) G_TYPE_CHECK_INSTANCE_CAST(obj, THIS_TYPE, MtkIms)
#define PARENT_CLASS mtk_ims_parent_class

enum mtk_ims_signal {
    SIGNAL_STATE_CHANGED,
    SIGNAL_COUNT
};

#define SIGNAL_STATE_CHANGED_NAME    "mtk-ims-state-changed"

static guint mtk_ims_signals[SIGNAL_COUNT] = { 0 };

typedef struct mtk_ims_result_request {
    BinderExtIms* ext;
    BinderExtImsResultFunc complete;
    GDestroyNotify destroy;
    void* user_data;
} MtkImsResultRequest;

static
MtkImsResultRequest*
mtk_ims_result_request_new(
    BinderExtIms* ext,
    BinderExtImsResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    MtkImsResultRequest* req = g_slice_new(MtkImsResultRequest);

    req->ext = binder_ext_ims_ref(ext);
    req->complete = complete;
    req->destroy = destroy;
    req->user_data = user_data;
    return req;
}

static
void
mtk_ims_result_request_free(
    MtkImsResultRequest* req)
{
    binder_ext_ims_unref(req->ext);
    gutil_slice_free(req);
}

static
void
mtk_ims_result_request_complete(
    MtkRadioExt* radio_ext,
    int result,
    void* user_data)
{
    MtkImsResultRequest* req = user_data;

    req->complete(req->ext, result ? BINDER_EXT_IMS_RESULT_ERROR :
        BINDER_EXT_IMS_RESULT_OK, req->user_data);
}

static
void
mtk_ims_result_request_destroy(
    gpointer user_data)
{
    MtkImsResultRequest* req = user_data;

    if (req->destroy) {
        req->destroy(req->user_data);
    }
    mtk_ims_result_request_free(req);
}

static
void
mtk_ims_reg_status_changed(
    MtkRadioExt* radio,
    ImsRegStatusReportType status,
    void* user_data)
{
    MtkIms* self = THIS(user_data);
    BINDER_EXT_IMS_STATE ims_state;

    switch (status) {
    case IMS_REGISTERING:
        ims_state = BINDER_EXT_IMS_STATE_REGISTERING;
        break;
    case IMS_REGISTERED:
        ims_state = BINDER_EXT_IMS_STATE_REGISTERED;
        break;
    case IMS_REGISTER_FAIL:
        ims_state = BINDER_EXT_IMS_STATE_NOT_REGISTERED;
        break;
    default:
        ims_state = BINDER_EXT_IMS_STATE_UNKNOWN;
    }

    if (ims_state != self->ims_state) {
        self->ims_state = ims_state;
        g_signal_emit(self, mtk_ims_signals[SIGNAL_STATE_CHANGED], 0);
    }
}

static
void
mtk_ims_registration_info_changed(
    MtkRadioExt* radio,
    int register_state,
    int capability,
    void* user_data)
{
    MtkIms* self = THIS(user_data);
    BINDER_EXT_IMS_STATE ims_state;

    ims_state = register_state ? BINDER_EXT_IMS_STATE_REGISTERED :
        BINDER_EXT_IMS_STATE_NOT_REGISTERED;

    if (ims_state != self->ims_state) {
        self->ims_state = ims_state;
        g_signal_emit(self, mtk_ims_signals[SIGNAL_STATE_CHANGED], 0);
    }
}

static
void
mtk_ims_nm_callback_wrapper(
    const char* ipv4_addr,
    guint32 ipv4_prefix_len,
    const char* ipv4_gateway,
    const CmIpv6* ipv6,
    guint32 dns_count,
    const char* dns_servers,
    void* user_data)
{
    MtkIms* self = THIS(user_data);
    mtk_radio_ext_set_wifi_ip_address(self->radio_ext,
        self->ifname,
        ipv4_addr,
        ipv4_prefix_len,
        ipv4_gateway,
        ipv6 ? ipv6->addr : NULL,
        ipv6 ? ipv6->prefix_len : 0,
        ipv6 ? ipv6->gateway : NULL,
        dns_count,
        dns_servers);
}

/* How many of the thresholds the signal is at or above */
static
guint
mtk_ims_rssi_band(
    MtkIms* self,
    gint32 rssi)
{
    guint i, band = 0;

    for (i = 0; i < self->n_thresholds; i++) {
        if (rssi >= self->thresholds[i]) {
            band++;
        }
    }
    return band;
}

static
void
mtk_ims_send_signal_level(
    MtkIms* self)
{
    self->rssi_band = mtk_ims_rssi_band(self, self->rssi);
    mtk_radio_ext_set_wifi_signal_level(self->radio_ext, self->rssi);
}

static
void
mtk_ims_forget_wifi(
    MtkIms* self)
{
    self->associated = FALSE;
    g_free(self->ssid);
    g_free(self->bssid);
    g_free(self->mac);
    self->ssid = self->bssid = self->mac = NULL;
    self->mtu = 0;
}

/*
 * The modem needs the access point before the address. The signal level
 * goes with it, then only when it crosses a level the modem asked for.
 */
static
void
mtk_ims_wifi_changed(
    const CmWifi* wifi,
    void* user_data)
{
    MtkIms* self = THIS(user_data);

    if (!wifi) {
        if (self->associated) {
            mtk_radio_ext_set_wifi_associated(self->radio_ext, self->ifname,
                FALSE, NULL, NULL, 0, self->mac);
        }
        mtk_ims_forget_wifi(self);
        return;
    }

    self->rssi = MTK_IMS_RSSI(wifi->strength);
    if (!self->associated || g_strcmp0(wifi->ssid, self->ssid) ||
        g_strcmp0(wifi->bssid, self->bssid) || wifi->mtu != self->mtu ||
        g_strcmp0(wifi->mac, self->mac)) {
        mtk_ims_forget_wifi(self);
        self->associated = TRUE;
        self->ssid = g_strdup(wifi->ssid);
        self->bssid = g_strdup(wifi->bssid);
        self->mtu = wifi->mtu;
        self->mac = g_strdup(wifi->mac);
        mtk_radio_ext_set_wifi_associated(self->radio_ext, self->ifname, TRUE,
            wifi->ssid, wifi->bssid, wifi->mtu, wifi->mac);
        mtk_ims_send_signal_level(self);
        /* Setting the preference again moves IMS from LTE to Wi-Fi */
        if (self->wfc_preference != WFC_PREFERENCE_NONE) {
            mtk_radio_ext_set_wfc_profile(self->radio_ext,
                self->wfc_preference);
        }
    } else if (self->rssi_monitor &&
        mtk_ims_rssi_band(self, self->rssi) != self->rssi_band) {
        mtk_ims_send_signal_level(self);
    }
}

static
void
mtk_ims_rssi_thresholds(
    MtkRadioExt* radio,
    gboolean enabled,
    const gint32* thresholds,
    guint count,
    void* user_data)
{
    MtkIms* self = THIS(user_data);
    guint i;

    self->rssi_monitor = enabled;
    self->n_thresholds = MIN(count, MTK_IMS_MAX_THRESHOLDS);
    for (i = 0; i < self->n_thresholds; i++) {
        self->thresholds[i] = thresholds[i];
    }

    /* Where the signal is now, against the new levels */
    if (enabled && self->associated) {
        mtk_ims_send_signal_level(self);
    }
}

/*
 * Offline, the radio is off: Wi-Fi calling goes on in airplane mode, as
 * MediaTek's WifiPdnHandler has it, when persist.vendor.mtk.wfc.enable is
 * 1 or more and no emergency call is up.
 */
static
gboolean
mtk_ims_wfc_in_apm(
    MtkIms* self)
{
    struct ofono_watch* watch = self->watch;

    if (watch && watch->modem && !watch->online &&
        !ofono_modem_get_emergency_mode(watch->modem)) {
        char value[PROP_VALUE_MAX];
        int n;

        /* As SystemProperties.getInt(key, 0) >= 1: anything else is 0 */
        property_get(MTK_IMS_WFC_ENABLE_PROP, value, "0");
        return gutil_parse_int(value, 10, &n) && n >= 1;
    }
    return FALSE;
}

static
void
mtk_ims_send_wifi_enabled(
    MtkIms* self)
{
    const gboolean wfc_in_apm = mtk_ims_wfc_in_apm(self);

    DBG("%s: Wi-Fi %d, Wi-Fi calling in airplane mode %d", self->slot,
        self->wifi_enabled, wfc_in_apm);
    mtk_radio_ext_set_wifi_enabled(self->radio_ext, self->ifname,
        self->wifi_enabled, wfc_in_apm);
}

static
void
mtk_ims_online_changed(
    struct ofono_watch* watch,
    void* user_data)
{
    MtkIms* self = THIS(user_data);

    /* Only once IMS has been set up */
    if (self->ifname[0]) {
        mtk_ims_send_wifi_enabled(self);
    }
}

/* The country of the network we're on, or else of the SIM's */
static
char*
mtk_ims_country(
    MtkIms* self)
{
    struct ofono_watch* watch = self->watch;
    const char* mcc = NULL;

    if (watch && watch->netreg) {
        mcc = ofono_netreg_get_mcc(watch->netreg);
    }
    if (!mcc && watch && watch->sim) {
        mcc = ofono_sim_get_mcc(watch->sim);
    }
    return mcc ? mtk_util_country_for_mcc(MTK_MBPI_DATABASE, mcc) : NULL;
}

static
void
mtk_ims_location_request(
    MtkRadioExt* radio,
    const char* account_id,
    const char* broadcast_flag,
    void* user_data)
{
    MtkIms* self = THIS(user_data);
    char* country = mtk_ims_country(self);

    DBG("%s: country %s", self->slot, country ? country : "unknown");
    mtk_radio_ext_set_location_info(self->radio_ext, account_id,
        broadcast_flag, country);
    g_free(country);
}

/*==========================================================================*
 * BinderExtImsInterface
 *==========================================================================*/

/* The bearer is part of the state: say when it changes */
static
void
mtk_ims_bearer_changed(
    MtkRadioExt* radio,
    void* user_data)
{
    g_signal_emit(THIS(user_data), mtk_ims_signals[SIGNAL_STATE_CHANGED], 0);
}

#if BINDER_EXT_IMS_INTERFACE_VERSION >= 2
static
BINDER_EXT_IMS_REGISTRATION_TECHNOLOGY
mtk_ims_get_registration_technology(
    BinderExtIms* ext)
{
    MtkIms* self = THIS(ext);

    switch (mtk_radio_ext_get_ims_bearer(self->radio_ext)) {
    case MTK_IMS_BEARER_CELLULAR:
        return BINDER_EXT_IMS_REGISTRATION_TECHNOLOGY_CELLULAR;
    case MTK_IMS_BEARER_WIFI:
        return BINDER_EXT_IMS_REGISTRATION_TECHNOLOGY_IWLAN;
    case MTK_IMS_BEARER_UNKNOWN:
        break;
    }
    return BINDER_EXT_IMS_REGISTRATION_TECHNOLOGY_UNKNOWN;
}
#endif

#if BINDER_EXT_IMS_INTERFACE_VERSION >= 3
/* The preference from the slot's configuration, which the modem is given */
static
BINDER_EXT_IMS_WFC_PREFERENCE
mtk_ims_get_wfc_preference(
    BinderExtIms* ext)
{
    switch (THIS(ext)->wfc_preference) {
    case WFC_PREFERENCE_WIFI_PREFERRED:
        return BINDER_EXT_IMS_WFC_PREFERENCE_WLAN_PREFERRED;
    case WFC_PREFERENCE_CELLULAR_PREFERRED:
        return BINDER_EXT_IMS_WFC_PREFERENCE_CELLULAR_PREFERRED;
    case WFC_PREFERENCE_WIFI_ONLY:
        return BINDER_EXT_IMS_WFC_PREFERENCE_WLAN_ONLY;
    default:
        break;
    }
    return BINDER_EXT_IMS_WFC_PREFERENCE_UNKNOWN;
}
#endif

static
BINDER_EXT_IMS_STATE
mtk_ims_get_state(
    BinderExtIms* ext)
{
    MtkIms* self = THIS(ext);

    DBG("%s ims_state=%d", self->slot, self->ims_state);
    return self->ims_state;
}

static
guint
mtk_ims_set_registration(
    BinderExtIms* ext,
    BINDER_EXT_IMS_REGISTRATION registration,
    BinderExtImsResultFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    MtkIms* self = THIS(ext);
    const gboolean enabled = (registration != BINDER_EXT_IMS_REGISTRATION_OFF);
    gboolean have_wifi_interface;

    DBG("%s, IMS registration: %d", self->slot, enabled);

    property_get("wifi.interface", self->ifname, "wlan0");
    have_wifi_interface = strcmp(self->ifname, "") != 0;

    mtk_radio_ext_set_ims_cfg_feature_value(self->radio_ext,
        FEATURE_TYPE_VOICE_OVER_LTE, NETWORK_TYPE_LTE, enabled,
        have_wifi_interface ? ISLAST_FALSE : ISLAST_TRUE,
        NULL, NULL, NULL);

    if (have_wifi_interface) {
        mtk_radio_ext_set_ims_cfg_feature_value(self->radio_ext,
            FEATURE_TYPE_VOICE_OVER_WIFI, NETWORK_TYPE_IWLAN, enabled, ISLAST_TRUE,
            NULL, NULL, NULL);

        self->wifi_enabled = enabled;
        mtk_ims_send_wifi_enabled(self);
        /*
         * MediaTek's ImsLocationHandler tells the modem whether it may
         * be told where we are. It may: onLocationRequest is answered
         * with the country.
         */
        if (enabled) {
            mtk_radio_ext_set_wfc_config(self->radio_ext,
                WFC_CONFIG_LOCATION_SETTING, "locenable", "1");
        }
        if (enabled && self->wfc_preference != WFC_PREFERENCE_NONE) {
            mtk_radio_ext_set_wfc_profile(self->radio_ext,
                self->wfc_preference);
        }

        DBG("wifi interface is %s", self->ifname);
    }

    /* Each registration replaces the previous watch, if there was one */
    nm_info_free(&self->nm_info);
    cm_watch_free(self->cm_watch);
    self->cm_watch = NULL;
    /* A new watch tells it all again */
    mtk_ims_forget_wifi(self);
    if (have_wifi_interface && enabled) {
        if (nm_initialize(&self->nm_info, self->ifname,
            mtk_ims_nm_callback_wrapper, mtk_ims_wifi_changed, self)) {
            DBG("NM initialization successful for interface %s", self->ifname);
        } else {
            /* Without NetworkManager, the address comes from ConnMan */
            DBG("NM initialization failed for interface %s, watching ConnMan",
                self->ifname);
            self->cm_watch = cm_watch_new(self->ifname,
                mtk_ims_nm_callback_wrapper, mtk_ims_wifi_changed, self);
        }
    }

    MtkImsResultRequest* req = mtk_ims_result_request_new(ext,
        complete, destroy, user_data);
    guint id = mtk_radio_ext_set_enabled(self->radio_ext,
        enabled,
        complete ? mtk_ims_result_request_complete : NULL,
        mtk_ims_result_request_destroy, req);

    if (id) {
        return id;
    } else {
        mtk_ims_result_request_free(req);
        return 0;
    }
}

static
void
mtk_ims_cancel(
    BinderExtIms* ext,
    guint id)
{
    MtkIms* self = THIS(ext);

    /*
     * Cancel a pending operation identified by the id returned by the
     * above mtk_ims_set_registration() call.
     */
    DBG("%s %u", self->slot, id);
    mtk_radio_ext_cancel(self->radio_ext, id);
}

static
gulong
mtk_ims_add_state_handler(
    BinderExtIms* ext,
    BinderExtImsFunc handler,
    void* user_data)
{
    MtkIms* self = THIS(ext);

    DBG("%s", self->slot);
    return G_LIKELY(handler) ? g_signal_connect(self,
        SIGNAL_STATE_CHANGED_NAME, G_CALLBACK(handler), user_data) : 0;
}

static
void
mtk_ims_iface_init(
    BinderExtImsInterface* iface)
{
    iface->flags |= (BINDER_EXT_IMS_INTERFACE_FLAG_SMS_SUPPORT | BINDER_EXT_IMS_INTERFACE_FLAG_VOICE_SUPPORT);
    iface->version = BINDER_EXT_IMS_INTERFACE_VERSION;
    iface->get_state = mtk_ims_get_state;
    iface->set_registration = mtk_ims_set_registration;
    iface->cancel = mtk_ims_cancel;
    iface->add_state_handler = mtk_ims_add_state_handler;
#if BINDER_EXT_IMS_INTERFACE_VERSION >= 2
    iface->get_registration_technology = mtk_ims_get_registration_technology;
#endif
#if BINDER_EXT_IMS_INTERFACE_VERSION >= 3
    iface->flags |= BINDER_EXT_IMS_INTERFACE_FLAG_WFC_PREFERENCE_SUPPORT;
    iface->get_wfc_preference = mtk_ims_get_wfc_preference;
#endif
}

/*==========================================================================*
 * API
 *==========================================================================*/

BinderExtIms*
mtk_ims_new(
    const char* slot,
    MtkRadioExt* radio_ext,
    guint wfc_preference)
{
    MtkIms* self = g_object_new(THIS_TYPE, NULL);
    char* path = mtk_util_modem_path(slot);

    /*
     * This could be the place to register a listener that gets invoked
     * on registration state change and emits SIGNAL_STATE_CHANGED.
     */
    self->slot = g_strdup(slot);
    self->radio_ext = mtk_radio_ext_ref(radio_ext);
    self->ims_state = BINDER_EXT_IMS_STATE_NOT_REGISTERED;
    self->wfc_preference = wfc_preference;
    /* For the country, which the modem asks for along with the location */
    self->watch = path ? ofono_watch_new(path) : NULL;
    if (self->watch) {
        self->online_id = ofono_watch_add_online_changed_handler(self->watch,
            mtk_ims_online_changed, self);
    }
    g_free(path);

    if (self->radio_ext) {
        self->reg_status_id = mtk_radio_ext_add_ims_reg_status_handler(
            self->radio_ext, mtk_ims_reg_status_changed, self);
        self->reg_info_id = mtk_radio_ext_add_ims_registration_info_handler(
            self->radio_ext, mtk_ims_registration_info_changed, self);
        self->bearer_id = mtk_radio_ext_add_ims_bearer_handler(
            self->radio_ext, mtk_ims_bearer_changed, self);
        self->location_id = mtk_radio_ext_add_location_request_handler(
            self->radio_ext, mtk_ims_location_request, self);
        self->thresholds_id = mtk_radio_ext_add_rssi_thresholds_handler(
            self->radio_ext, mtk_ims_rssi_thresholds, self);
        /* IMS may have registered before we started: ask now */
        mtk_radio_ext_query_ims_registration(self->radio_ext);
    }

    return BINDER_EXT_IMS(self);
}

/*==========================================================================*
 * Internals
 *==========================================================================*/

static
void
mtk_ims_finalize(
    GObject* object)
{
    MtkIms* self = THIS(object);

    nm_info_free(&self->nm_info);
    cm_watch_free(self->cm_watch);
    mtk_radio_ext_remove_handler(self->radio_ext, self->reg_status_id);
    mtk_radio_ext_remove_handler(self->radio_ext, self->reg_info_id);
    mtk_radio_ext_remove_handler(self->radio_ext, self->bearer_id);
    mtk_radio_ext_remove_handler(self->radio_ext, self->location_id);
    mtk_radio_ext_remove_handler(self->radio_ext, self->thresholds_id);
    mtk_radio_ext_unref(self->radio_ext);
    if (self->watch) {
        ofono_watch_remove_handler(self->watch, self->online_id);
        ofono_watch_unref(self->watch);
    }
    mtk_ims_forget_wifi(self);
    g_free(self->slot);

    G_OBJECT_CLASS(PARENT_CLASS)->finalize(object);
}

static
void
mtk_ims_init(
    MtkIms* self)
{
}

static
void
mtk_ims_class_init(
    MtkImsClass* klass)
{
    G_OBJECT_CLASS(klass)->finalize = mtk_ims_finalize;
    mtk_ims_signals[SIGNAL_STATE_CHANGED] =
        g_signal_new(SIGNAL_STATE_CHANGED_NAME, G_OBJECT_CLASS_TYPE(klass),
            G_SIGNAL_RUN_FIRST, 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
}

/*
 * Local Variables:
 * mode: C
 * c-basic-offset: 4
 * indent-tabs-mode: nil
 * End:
 */
