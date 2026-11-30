/*
 *  Copyright (C) 2026 Herman van Hazendonk <github.com@herrie.org>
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

#include "test_radio_ext.h"
#include "mtk_ims.h"
#include "mtk_util.h"

#include <binder_ext_ims.h>
#include <binder_ext_ims_impl.h>

#include <ofono/modem.h>
#include <ofono/netreg.h>
#include <ofono/sim.h>
#include <ofono/watch.h>

#include <string.h>

/*==========================================================================*
 * oFono's watch and what the country comes from
 *==========================================================================*/

static int test_watch_live;
static char* test_watch_path;
static struct ofono_watch* test_watch;
static ofono_watch_cb_t test_online_cb;
static void* test_online_data;
static gboolean test_emergency;
static const char* test_net_mcc;
static const char* test_sim_mcc;
static gboolean test_no_netreg;
static char* test_database;

/* Never looked into, only compared */
#define TEST_NETREG ((struct ofono_netreg*)&test_net_mcc)
#define TEST_SIM ((struct ofono_sim*)&test_sim_mcc)

struct ofono_watch*
ofono_watch_new(
    const char* path)
{
    struct ofono_watch* watch = g_new0(struct ofono_watch, 1);

    test_watch_live++;
    g_free(test_watch_path);
    test_watch_path = g_strdup(path);
    watch->netreg = test_no_netreg ? NULL : TEST_NETREG;
    watch->sim = TEST_SIM;
    test_watch = watch;
    return watch;
}

void
ofono_watch_unref(
    struct ofono_watch* watch)
{
    g_assert(watch);
    test_watch_live--;
    if (test_watch == watch) {
        test_watch = NULL;
    }
    g_free(watch);
}

unsigned long
ofono_watch_add_online_changed_handler(
    struct ofono_watch* watch,
    ofono_watch_cb_t cb,
    void* user_data)
{
    g_assert(!test_online_cb);
    test_online_cb = cb;
    test_online_data = user_data;
    return 1;
}

void
ofono_watch_remove_handler(
    struct ofono_watch* watch,
    unsigned long id)
{
    g_assert_cmpuint(id, == ,1);
    test_online_cb = NULL;
}

ofono_bool_t
ofono_modem_get_emergency_mode(
    struct ofono_modem* modem)
{
    g_assert(modem);
    return test_emergency;
}

/* The modem goes online or offline, as airplane mode does */
static
void
test_set_online(
    gboolean online)
{
    g_assert(test_watch);
    test_watch->modem = (struct ofono_modem*)&test_watch_live;
    test_watch->online = online;
    if (test_online_cb) {
        test_online_cb(test_watch, test_online_data);
    }
}

const char*
ofono_netreg_get_mcc(
    struct ofono_netreg* netreg)
{
    g_assert(netreg == TEST_NETREG);
    return test_net_mcc;
}

const char*
ofono_sim_get_mcc(
    struct ofono_sim* sim)
{
    g_assert(sim == TEST_SIM);
    return test_sim_mcc;
}

char*
mtk_util_modem_path(
    const char* slot)
{
    return !g_strcmp0(slot, "imsSlot1") ? g_strdup("/ril_0") : NULL;
}

char*
mtk_util_country_for_mcc(
    const char* database,
    const char* mcc)
{
    g_free(test_database);
    test_database = g_strdup(database);
    if (!g_strcmp0(mcc, "204")) {
        return g_strdup("NL");
    } else if (!g_strcmp0(mcc, "262")) {
        return g_strdup("DE");
    }
    return NULL;
}

static int completed;
static int destroyed;
static int state_changes;
static BINDER_EXT_IMS_RESULT last_result;

static
void
on_complete(
    BinderExtIms* ext,
    BINDER_EXT_IMS_RESULT result,
    void* user_data)
{
    completed++;
    last_result = result;
}

static
void
on_destroy(
    void* user_data)
{
    destroyed++;
}

static
void
on_state(
    BinderExtIms* ext,
    void* user_data)
{
    state_changes++;
}

static
BinderExtIms*
setup_with(
    const char* slot,
    const char* wifi,
    guint wfc_preference)
{
    completed = destroyed = state_changes = 0;
    test_nm_initialized = test_nm_freed = 0;
    test_nm_found = TRUE;
    test_cm_created = test_cm_live = 0;
    test_wifi_interface = wifi;
    test_wfc_enable = "";
    test_emergency = FALSE;
    test_net_mcc = test_sim_mcc = NULL;
    test_no_netreg = FALSE;
    return mtk_ims_new(slot, test_radio_new(), wfc_preference);
}

static
BinderExtIms*
setup(
    const char* wifi)
{
    return setup_with("imsSlot1", wifi, WFC_PREFERENCE_NONE);
}

static
void
teardown(
    BinderExtIms* ext)
{
    binder_ext_ims_unref(ext);
    g_assert_cmpint(test_radio.handlers, == ,0);
    g_assert_cmpint(test_radio.refs, == ,1);
    g_assert_cmpint(test_watch_live, == ,0);
    g_assert(!test_online_cb);
    g_clear_pointer(&test_watch_path, g_free);
    g_clear_pointer(&test_database, g_free);
}

static
guint
set_reg(
    BinderExtIms* ext,
    BINDER_EXT_IMS_REGISTRATION reg)
{
    return binder_ext_ims_set_registration(ext, reg, on_complete, on_destroy,
        NULL);
}

static
void
test_register(void)
{
    BinderExtIms* ext = setup("");

    /* No wifi.interface: Wi-Fi calling still goes on, over wlan0 */
    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON));
    g_assert_cmpint(test_radio.cfg_feature, == ,2);
    g_assert_cmpint(test_radio.wifi_enabled, == ,1);
    g_assert_cmpint(test_nm_initialized, == ,1);
    test_radio_complete(RADIO_ERROR_NONE, 0);
    g_assert_cmpint(completed, == ,1);
    g_assert_cmpint(last_result, == ,BINDER_EXT_IMS_RESULT_OK);
    g_assert_cmpint(destroyed, == ,1);

    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON));
    test_radio_complete(RADIO_ERROR_GENERIC_FAILURE, 0);
    g_assert_cmpint(last_result, == ,BINDER_EXT_IMS_RESULT_ERROR);
    teardown(ext);
}

/* Airplane mode keeps Wi-Fi calling, as MediaTek's WifiPdnHandler does */
static
void
test_airplane(void)
{
    BinderExtIms* ext = setup("");

    test_wfc_enable = "1";

    /* Nothing to tell before IMS is set up */
    test_set_online(FALSE);
    g_assert_cmpint(test_radio.wifi_enabled, == ,0);

    test_set_online(TRUE);
    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON));
    test_radio_complete(RADIO_ERROR_NONE, 0);
    g_assert_cmpint(test_radio.wifi_enabled, == ,1);
    g_assert(test_radio.last_wifi_on);
    g_assert(!test_radio.last_wfc_in_apm);

    test_set_online(FALSE);
    g_assert_cmpint(test_radio.wifi_enabled, == ,2);
    g_assert(test_radio.last_wifi_on);
    g_assert(test_radio.last_wfc_in_apm);
    g_assert_cmpstr(test_radio.last_wifi_ifname, == ,"wlan0");

    /* Back online, the airplane mode bits go */
    test_set_online(TRUE);
    g_assert_cmpint(test_radio.wifi_enabled, == ,3);
    g_assert(test_radio.last_wifi_on);
    g_assert(!test_radio.last_wfc_in_apm);

    /* IMS off stays off */
    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_OFF));
    test_radio_complete(RADIO_ERROR_NONE, 0);
    test_set_online(FALSE);
    g_assert(!test_radio.last_wifi_on);
    g_assert(test_radio.last_wfc_in_apm);
    teardown(ext);
}

/* IMS set up with the modem already offline tells it so at once */
static
void
test_airplane_at_start(void)
{
    BinderExtIms* ext = setup("");

    test_wfc_enable = "2";
    test_set_online(FALSE);
    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON));
    test_radio_complete(RADIO_ERROR_NONE, 0);
    g_assert_cmpint(test_radio.wifi_enabled, == ,1);
    g_assert(test_radio.last_wifi_on);
    g_assert(test_radio.last_wfc_in_apm);
    teardown(ext);
}

/* Without persist.vendor.mtk.wfc.enable 1 or more, no Wi-Fi calling there */
static
void
test_airplane_wfc_disabled(void)
{
    static const char* values[] = { "", "0", "-1", "on", "1x" };
    guint i;

    for (i = 0; i < G_N_ELEMENTS(values); i++) {
        BinderExtIms* ext = setup("");

        test_wfc_enable = values[i];
        g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON));
        test_radio_complete(RADIO_ERROR_NONE, 0);
        test_set_online(FALSE);
        g_assert_cmpint(test_radio.wifi_enabled, == ,2);
        g_assert(test_radio.last_wifi_on);
        g_assert(!test_radio.last_wfc_in_apm);
        teardown(ext);
    }
}

/* Not while an emergency call is up */
static
void
test_airplane_emergency(void)
{
    BinderExtIms* ext = setup("");

    test_wfc_enable = "1";
    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON));
    test_radio_complete(RADIO_ERROR_NONE, 0);
    test_emergency = TRUE;
    test_set_online(FALSE);
    g_assert_cmpint(test_radio.wifi_enabled, == ,2);
    g_assert(!test_radio.last_wfc_in_apm);

    /* Once it is over, the next change brings it back */
    test_emergency = FALSE;
    test_set_online(FALSE);
    g_assert_cmpint(test_radio.wifi_enabled, == ,3);
    g_assert(test_radio.last_wfc_in_apm);
    teardown(ext);
}

/* No modem yet is not airplane mode */
static
void
test_airplane_no_modem(void)
{
    BinderExtIms* ext = setup("");

    test_wfc_enable = "1";
    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON));
    test_radio_complete(RADIO_ERROR_NONE, 0);
    g_assert_cmpint(test_radio.wifi_enabled, == ,1);
    g_assert(!test_radio.last_wfc_in_apm);
    teardown(ext);
}

/* wifi.interface wins when the vendor sets it, wlan0 otherwise */
static
void
test_default_interface(void)
{
    BinderExtIms* ext = setup("");

    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON));
    test_radio_complete(RADIO_ERROR_NONE, 0);
    g_assert_cmpint(test_radio.wifi_enabled, == ,1);
    g_assert_cmpstr(test_radio.last_wifi_ifname, == ,"wlan0");
    teardown(ext);

    ext = setup("wlan1");
    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON));
    test_radio_complete(RADIO_ERROR_NONE, 0);
    g_assert_cmpstr(test_radio.last_wifi_ifname, == ,"wlan1");
    teardown(ext);
}

static
void
test_submit_failure(void)
{
    BinderExtIms* ext = setup("");

    test_radio.fail_submit = TRUE;
    g_assert_cmpuint(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON), == ,0);
    g_assert_cmpint(completed, == ,0);
    g_assert_cmpint(destroyed, == ,0);
    teardown(ext);
}

static
void
test_cancel(void)
{
    BinderExtIms* ext = setup("");
    const guint id = set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON);

    binder_ext_ims_cancel(ext, id);
    g_assert_cmpint(test_radio.cancelled, == ,1);
    g_assert_cmpint(completed, == ,0);
    g_assert_cmpint(destroyed, == ,1);
    teardown(ext);
}

static
void
test_network_manager(void)
{
    BinderExtIms* ext = setup("wlan0");

    /* Every registration must drop the previous watch first */
    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON));
    test_radio_complete(RADIO_ERROR_NONE, 0);
    g_assert_cmpint(test_nm_initialized, == ,1);
    g_assert_cmpint(test_nm_freed, == ,1);
    g_assert_cmpint(test_radio.cfg_feature, == ,2);
    g_assert_cmpint(test_radio.wifi_enabled, == ,1);
    g_assert(test_radio.last_wifi_on);

    /* It tells of the access point, as ConnMan does */
    test_cm_wifi("Home", "34:97:f6:01:b9:fc", 70);
    g_assert_cmpint(test_radio.wifi_associated, == ,1);
    g_assert(test_radio.last_associated);

    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON));
    test_radio_complete(RADIO_ERROR_NONE, 0);
    g_assert_cmpint(test_nm_initialized, == ,2);
    g_assert_cmpint(test_nm_freed, == ,2);

    /* Nothing to watch when IMS is being turned off */
    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_OFF));
    g_assert_cmpint(test_radio.wifi_enabled, == ,3);
    g_assert(!test_radio.last_wifi_on);
    test_radio_complete(RADIO_ERROR_NONE, 0);
    g_assert_cmpint(test_nm_initialized, == ,2);
    g_assert_cmpint(test_nm_freed, == ,3);
    teardown(ext);
}

static
void
test_connman(void)
{
    BinderExtIms* ext = setup("wlan0");

    /* NetworkManager is there: no ConnMan */
    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON));
    test_radio_complete(RADIO_ERROR_NONE, 0);
    g_assert_cmpint(test_cm_created, == ,0);

    /* It's not: ConnMan gives the modem the address */
    test_nm_found = FALSE;
    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON));
    test_radio_complete(RADIO_ERROR_NONE, 0);
    g_assert_cmpint(test_cm_created, == ,1);
    g_assert_cmpint(test_cm_live, == ,1);
    test_radio.wifi_ip = 0;
    test_cm_address("192.168.1.244");
    g_assert_cmpint(test_radio.wifi_ip, == ,1);

    /* Each registration replaces the watch */
    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON));
    test_radio_complete(RADIO_ERROR_NONE, 0);
    g_assert_cmpint(test_cm_created, == ,2);
    g_assert_cmpint(test_cm_live, == ,1);

    /* None when IMS is being turned off */
    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_OFF));
    test_radio_complete(RADIO_ERROR_NONE, 0);
    g_assert_cmpint(test_cm_created, == ,2);
    g_assert_cmpint(test_cm_live, == ,0);

    /* And none left behind */
    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON));
    test_radio_complete(RADIO_ERROR_NONE, 0);
    g_assert_cmpint(test_cm_live, == ,1);
    teardown(ext);
    g_assert_cmpint(test_cm_live, == ,0);
}

static
void
test_long_interface(void)
{
    /* Valid for the property, too long for a 32 byte buffer */
    char name[92]; /* PROP_VALUE_MAX */
    BinderExtIms* ext;

    memset(name, 'w', sizeof(name) - 1);
    name[sizeof(name) - 1] = 0;
    ext = setup(name);
    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON));
    test_radio_complete(RADIO_ERROR_NONE, 0);
    teardown(ext);
}

static
void
test_state(void)
{
    BinderExtIms* ext = setup("");

    binder_ext_ims_add_state_handler(ext, on_state, NULL);
    g_assert_cmpint(binder_ext_ims_get_state(ext), == ,
        BINDER_EXT_IMS_STATE_NOT_REGISTERED);

    test_radio_ims_reg_status(IMS_REGISTERING);
    g_assert_cmpint(binder_ext_ims_get_state(ext), == ,
        BINDER_EXT_IMS_STATE_REGISTERING);
    test_radio_ims_reg_status(IMS_REGISTERED);
    g_assert_cmpint(binder_ext_ims_get_state(ext), == ,
        BINDER_EXT_IMS_STATE_REGISTERED);
    g_assert_cmpint(state_changes, == ,2);

    /* No change, no signal */
    test_radio_ims_reg_status(IMS_REGISTERED);
    g_assert_cmpint(state_changes, == ,2);

    test_radio_ims_reg_status(IMS_REGISTER_FAIL);
    g_assert_cmpint(binder_ext_ims_get_state(ext), == ,
        BINDER_EXT_IMS_STATE_NOT_REGISTERED);
    teardown(ext);
}

#if BINDER_EXT_IMS_INTERFACE_VERSION >= 2
static
BINDER_EXT_IMS_REGISTRATION_TECHNOLOGY
test_get_technology(
    BinderExtIms* ext)
{
    /* Through the vtable: the library under test may be the old one */
    return G_TYPE_INSTANCE_GET_INTERFACE(ext, BINDER_EXT_TYPE_IMS,
        BinderExtImsInterface)->get_registration_technology(ext);
}
#endif

/* A change of bearer is a change of state */
static
void
test_bearer(void)
{
    BinderExtIms* ext = setup("");

    binder_ext_ims_add_state_handler(ext, on_state, NULL);
#if BINDER_EXT_IMS_INTERFACE_VERSION >= 2
    g_assert_cmpint(test_get_technology(ext), == ,
        BINDER_EXT_IMS_REGISTRATION_TECHNOLOGY_UNKNOWN);
#endif

    test_radio_ims_bearer(MTK_IMS_BEARER_CELLULAR);
    g_assert_cmpint(state_changes, == ,1);
#if BINDER_EXT_IMS_INTERFACE_VERSION >= 2
    g_assert_cmpint(test_get_technology(ext), == ,
        BINDER_EXT_IMS_REGISTRATION_TECHNOLOGY_CELLULAR);
#endif

    test_radio_ims_bearer(MTK_IMS_BEARER_WIFI);
    g_assert_cmpint(state_changes, == ,2);
#if BINDER_EXT_IMS_INTERFACE_VERSION >= 2
    g_assert_cmpint(test_get_technology(ext), == ,
        BINDER_EXT_IMS_REGISTRATION_TECHNOLOGY_IWLAN);
#endif

    test_radio_ims_bearer(MTK_IMS_BEARER_UNKNOWN);
    g_assert_cmpint(state_changes, == ,3);
#if BINDER_EXT_IMS_INTERFACE_VERSION >= 2
    g_assert_cmpint(test_get_technology(ext), == ,
        BINDER_EXT_IMS_REGISTRATION_TECHNOLOGY_UNKNOWN);
#endif

    /* The registration state is left as it was */
    g_assert_cmpint(binder_ext_ims_get_state(ext), == ,
        BINDER_EXT_IMS_STATE_NOT_REGISTERED);
    teardown(ext);
}

/* The configured Wi-Fi calling preference, none included */
static
void
test_wfc_preference_reported(void)
{
#if BINDER_EXT_IMS_INTERFACE_VERSION >= 3
    static const struct {
        guint config;
        BINDER_EXT_IMS_WFC_PREFERENCE expected;
    } tests[] = {
        { WFC_PREFERENCE_NONE, BINDER_EXT_IMS_WFC_PREFERENCE_UNKNOWN },
        { WFC_PREFERENCE_WIFI_PREFERRED,
          BINDER_EXT_IMS_WFC_PREFERENCE_WLAN_PREFERRED },
        { WFC_PREFERENCE_CELLULAR_PREFERRED,
          BINDER_EXT_IMS_WFC_PREFERENCE_CELLULAR_PREFERRED },
        { WFC_PREFERENCE_WIFI_ONLY, BINDER_EXT_IMS_WFC_PREFERENCE_WLAN_ONLY },
        { 42, BINDER_EXT_IMS_WFC_PREFERENCE_UNKNOWN }
    };
    guint i;

    for (i = 0; i < G_N_ELEMENTS(tests); i++) {
        BinderExtIms* ext = setup_with("imsSlot1", "", tests[i].config);
        BinderExtImsInterface* iface = G_TYPE_INSTANCE_GET_INTERFACE(ext,
            BINDER_EXT_TYPE_IMS, BinderExtImsInterface);

        g_assert(binder_ext_ims_get_interface_flags(ext) &
            BINDER_EXT_IMS_INTERFACE_FLAG_WFC_PREFERENCE_SUPPORT);
        /* Through the vtable: the library under test may be the old one */
        g_assert_cmpint(iface->get_wfc_preference(ext), == ,
            tests[i].expected);
        teardown(ext);
    }
#else
    g_test_skip("built for IMS extension interface version < 3");
#endif
}

/* An IMS registration made before we started is found out about */
static
void
test_registered_before_start(void)
{
    BinderExtIms* ext = setup("");

    /* Asked once, with every handler there to hear the answer */
    g_assert_cmpint(test_radio.reg_queries, == ,1);
    g_assert_cmpint(test_radio.handlers_at_query, == ,test_radio.handlers);
    g_assert_cmpint(test_radio.handlers, > ,0);

    binder_ext_ims_add_state_handler(ext, on_state, NULL);
    g_assert_cmpint(binder_ext_ims_get_state(ext), == ,
        BINDER_EXT_IMS_STATE_NOT_REGISTERED);

    /* The answer, as imsRegistrationInfo */
    test_radio_ims_registration_info(1, 5);
    g_assert_cmpint(binder_ext_ims_get_state(ext), == ,
        BINDER_EXT_IMS_STATE_REGISTERED);
    g_assert_cmpint(state_changes, == ,1);

    test_radio_ims_registration_info(0, 0);
    g_assert_cmpint(binder_ext_ims_get_state(ext), == ,
        BINDER_EXT_IMS_STATE_NOT_REGISTERED);
    g_assert_cmpint(state_changes, == ,2);

    /* Asked at start only */
    g_assert_cmpint(test_radio.reg_queries, == ,1);
    teardown(ext);
}

static
void
test_wfc_preference(void)
{
    BinderExtIms* ext = setup_with("imsSlot1", "wlan0",
        WFC_PREFERENCE_WIFI_PREFERRED);

    /* Along with Wi-Fi itself, each time IMS is turned on */
    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON));
    test_radio_complete(RADIO_ERROR_NONE, 0);
    g_assert_cmpint(test_radio.wfc_profiles, == ,1);
    g_assert_cmpuint(test_radio.last_wfc, == ,WFC_PREFERENCE_WIFI_PREFERRED);
    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON));
    test_radio_complete(RADIO_ERROR_NONE, 0);
    g_assert_cmpint(test_radio.wfc_profiles, == ,2);
    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_OFF));
    test_radio_complete(RADIO_ERROR_NONE, 0);
    g_assert_cmpint(test_radio.wfc_profiles, == ,2);
    teardown(ext);

    /* Left to the modem */
    ext = setup("wlan0");
    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON));
    test_radio_complete(RADIO_ERROR_NONE, 0);
    g_assert_cmpint(test_radio.wfc_profiles, == ,0);
    teardown(ext);
}

/* Registered, with the access point coming from ConnMan */
static
BinderExtIms*
setup_connman_with(
    guint wfc_preference)
{
    BinderExtIms* ext = setup_with("imsSlot1", "wlan0", wfc_preference);

    test_nm_found = FALSE;
    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON));
    test_radio_complete(RADIO_ERROR_NONE, 0);
    g_assert_cmpint(test_cm_live, == ,1);
    return ext;
}

static
BinderExtIms*
setup_connman(void)
{
    return setup_connman_with(WFC_PREFERENCE_NONE);
}

static
void
test_wfc_preference_association(void)
{
    static const gint32 levels[] = { -75 };
    BinderExtIms* ext = setup_connman_with(WFC_PREFERENCE_WIFI_PREFERRED);

    /* Once on registration, again for each access point */
    g_assert_cmpint(test_radio.wfc_profiles, == ,1);
    test_cm_wifi("Home", "34:97:f6:01:b9:fc", 70);
    g_assert_cmpint(test_radio.wfc_profiles, == ,2);
    g_assert_cmpuint(test_radio.last_wfc, == ,WFC_PREFERENCE_WIFI_PREFERRED);

    /* Not for the strength alone, even past a level the modem asked for */
    test_cm_wifi("Home", "34:97:f6:01:b9:fc", 20);
    g_assert_cmpint(test_radio.wfc_profiles, == ,2);
    test_radio_rssi_thresholds(TRUE, levels, G_N_ELEMENTS(levels));
    test_cm_wifi("Home", "34:97:f6:01:b9:fc", 70);
    g_assert_cmpint(test_radio.signal_levels, == ,3);
    g_assert_cmpint(test_radio.wfc_profiles, == ,2);

    /* Nor for Wi-Fi going away */
    test_cm_wifi(NULL, NULL, 0);
    g_assert_cmpint(test_radio.wfc_profiles, == ,2);

    /* Back */
    test_cm_wifi("Home", "34:97:f6:01:b9:fd", 70);
    g_assert_cmpint(test_radio.wfc_profiles, == ,3);
    teardown(ext);

    /* Left to the modem: never */
    ext = setup_connman();
    test_cm_wifi("Home", "34:97:f6:01:b9:fc", 70);
    g_assert_cmpint(test_radio.wfc_profiles, == ,0);
    teardown(ext);
}

static
void
test_wifi_association(void)
{
    BinderExtIms* ext = setup_connman();

    /* The access point, then the signal level that goes with it */
    test_cm_wifi("Home", "34:97:f6:01:b9:fc", 70);
    g_assert_cmpint(test_radio.wifi_associated, == ,1);
    g_assert(test_radio.last_associated);
    g_assert_cmpstr(test_radio.last_ssid, == ,"Home");
    g_assert_cmpstr(test_radio.last_bssid, == ,"34:97:f6:01:b9:fc");
    g_assert_cmpuint(test_radio.last_mtu, == ,1500);
    g_assert_cmpstr(test_radio.last_mac, == ,"a2:37:5a:4d:cd:76");
    g_assert_cmpint(test_radio.signal_levels, == ,1);
    g_assert_cmpint(test_radio.last_rssi, == ,-50);

    /* Only the strength: nothing, as long as the modem asks for nothing */
    test_cm_wifi("Home", "34:97:f6:01:b9:fc", 20);
    g_assert_cmpint(test_radio.wifi_associated, == ,1);
    g_assert_cmpint(test_radio.signal_levels, == ,1);

    /* Another access point */
    test_cm_wifi("Home", "34:97:f6:01:b9:fd", 70);
    g_assert_cmpint(test_radio.wifi_associated, == ,2);
    g_assert_cmpstr(test_radio.last_bssid, == ,"34:97:f6:01:b9:fd");
    g_assert_cmpint(test_radio.signal_levels, == ,2);

    /* None: our own address still goes along, once */
    test_cm_wifi(NULL, NULL, 0);
    g_assert_cmpint(test_radio.wifi_associated, == ,3);
    g_assert(!test_radio.last_associated);
    g_assert_cmpstr(test_radio.last_mac, == ,"a2:37:5a:4d:cd:76");
    test_cm_wifi(NULL, NULL, 0);
    g_assert_cmpint(test_radio.wifi_associated, == ,3);
    g_assert_cmpint(test_radio.signal_levels, == ,2);

    /* Back, and once more after IMS is registered again: a new watch */
    test_cm_wifi("Home", "34:97:f6:01:b9:fc", 70);
    g_assert_cmpint(test_radio.wifi_associated, == ,4);
    g_assert(set_reg(ext, BINDER_EXT_IMS_REGISTRATION_ON));
    test_radio_complete(RADIO_ERROR_NONE, 0);
    test_cm_wifi("Home", "34:97:f6:01:b9:fc", 70);
    g_assert_cmpint(test_radio.wifi_associated, == ,5);
    g_assert(test_radio.last_associated);
    teardown(ext);
}

static
void
test_signal_level(void)
{
    static const gint32 levels[] = { -90, -75, -85 };
    BinderExtIms* ext = setup_connman();

    /* Asked before there's an access point: nothing to say yet */
    test_radio_rssi_thresholds(TRUE, levels, G_N_ELEMENTS(levels));
    g_assert_cmpint(test_radio.signal_levels, == ,0);

    test_cm_wifi("Home", "34:97:f6:01:b9:fc", 65);
    g_assert_cmpint(test_radio.signal_levels, == ,1);
    g_assert_cmpint(test_radio.last_rssi, == ,-55);

    /* Past -75 and -85, as asked: said. Not past any: not. */
    test_cm_wifi("Home", "34:97:f6:01:b9:fc", 40);
    g_assert_cmpint(test_radio.signal_levels, == ,2);
    g_assert_cmpint(test_radio.last_rssi, == ,-80);
    test_cm_wifi("Home", "34:97:f6:01:b9:fc", 38);
    g_assert_cmpint(test_radio.signal_levels, == ,2);
    test_cm_wifi("Home", "34:97:f6:01:b9:fc", 33);
    g_assert_cmpint(test_radio.signal_levels, == ,3);
    g_assert_cmpint(test_radio.last_rssi, == ,-87);
    test_cm_wifi("Home", "34:97:f6:01:b9:fc", 25);
    g_assert_cmpint(test_radio.signal_levels, == ,4);
    g_assert_cmpint(test_radio.last_rssi, == ,-95);

    /* New levels: where the signal is against them, at once */
    test_radio_rssi_thresholds(TRUE, levels, 1);
    g_assert_cmpint(test_radio.signal_levels, == ,5);
    test_cm_wifi("Home", "34:97:f6:01:b9:fc", 31);
    g_assert_cmpint(test_radio.signal_levels, == ,6);
    g_assert_cmpint(test_radio.last_rssi, == ,-89);
    test_cm_wifi("Home", "34:97:f6:01:b9:fc", 70);
    g_assert_cmpint(test_radio.signal_levels, == ,6);

    /* Not wanted any more */
    test_radio_rssi_thresholds(FALSE, NULL, 0);
    test_cm_wifi("Home", "34:97:f6:01:b9:fc", 10);
    g_assert_cmpint(test_radio.signal_levels, == ,6);
    teardown(ext);
}

static
void
test_location(void)
{
    BinderExtIms* ext = setup("");

    g_assert_cmpstr(test_watch_path, == ,"/ril_0");

    /* The country of the network we're on */
    test_net_mcc = "204";
    test_sim_mcc = "262";
    test_radio_location_request("100", "0");
    g_assert_cmpint(test_radio.locations, == ,1);
    g_assert_cmpstr(test_radio.last_account, == ,"100");
    g_assert_cmpstr(test_radio.last_flag, == ,"0");
    g_assert_cmpstr(test_radio.last_country, == ,"NL");
    g_assert_cmpstr(test_database, == ,
        "/usr/share/mobile-broadband-provider-info/serviceproviders.xml");

    /* Or else of the SIM's, or none: answered all the same */
    test_net_mcc = NULL;
    test_radio_location_request("1", "1");
    g_assert_cmpstr(test_radio.last_country, == ,"DE");
    test_sim_mcc = NULL;
    test_radio_location_request("1", "1");
    g_assert_cmpstr(test_radio.last_country, == ,"(null)");
    test_net_mcc = "310";
    test_radio_location_request("1", "1");
    g_assert_cmpstr(test_radio.last_country, == ,"(null)");
    g_assert_cmpint(test_radio.locations, == ,4);
    teardown(ext);

    /* No network registration at all: the SIM's */
    test_no_netreg = TRUE;
    ext = mtk_ims_new("imsSlot1", test_radio_new(), WFC_PREFERENCE_NONE);
    test_net_mcc = "204";
    test_sim_mcc = "262";
    test_radio_location_request("1", "1");
    g_assert_cmpstr(test_radio.last_country, == ,"DE");
    teardown(ext);
    test_no_netreg = FALSE;

    /* No modem to watch */
    ext = setup_with("bogus", "", WFC_PREFERENCE_NONE);
    g_assert_cmpint(test_watch_live, == ,0);
    test_net_mcc = "204";
    test_radio_location_request("1", "1");
    g_assert_cmpint(test_radio.locations, == ,1);
    g_assert_cmpstr(test_radio.last_country, == ,"(null)");
    teardown(ext);
}

int
main(
    int argc,
    char* argv[])
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/ims/register", test_register);
    g_test_add_func("/ims/default_interface", test_default_interface);
    g_test_add_func("/ims/submit_failure", test_submit_failure);
    g_test_add_func("/ims/cancel", test_cancel);
    g_test_add_func("/ims/network_manager", test_network_manager);
    g_test_add_func("/ims/connman", test_connman);
    g_test_add_func("/ims/long_interface", test_long_interface);
    g_test_add_func("/ims/state", test_state);
    g_test_add_func("/ims/bearer", test_bearer);
    g_test_add_func("/ims/wfc_preference_reported",
        test_wfc_preference_reported);
    g_test_add_func("/ims/registered_before_start",
        test_registered_before_start);
    g_test_add_func("/ims/wfc_preference", test_wfc_preference);
    g_test_add_func("/ims/wifi_association", test_wifi_association);
    g_test_add_func("/ims/wfc_preference_association",
        test_wfc_preference_association);
    g_test_add_func("/ims/signal_level", test_signal_level);
    g_test_add_func("/ims/location", test_location);
    g_test_add_func("/ims/airplane", test_airplane);
    g_test_add_func("/ims/airplane_at_start", test_airplane_at_start);
    g_test_add_func("/ims/airplane_wfc_disabled", test_airplane_wfc_disabled);
    g_test_add_func("/ims/airplane_emergency", test_airplane_emergency);
    g_test_add_func("/ims/airplane_no_modem", test_airplane_no_modem);
    return g_test_run();
}
