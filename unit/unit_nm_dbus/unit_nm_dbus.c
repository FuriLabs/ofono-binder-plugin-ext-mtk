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

/*
 * The NetworkManager backend against a fake NetworkManager on a private
 * bus. The fake has its own thread, as the backend's calls block.
 */

#include "nm_dbus.h"

#include <ofono/log.h>

#include <gio/gio.h>
#include <string.h>

#define WAIT_MS 5000
#define QUIET_MS 200

#define NM_PATH "/org/freedesktop/NetworkManager"
#define DEV_WLAN NM_PATH "/Devices/1"
#define DEV_ETH NM_PATH "/Devices/2"
#define AP1 NM_PATH "/AccessPoint/1"
#define AP2 NM_PATH "/AccessPoint/2"
#define IP4 NM_PATH "/IP4Config/1"
#define DEV_IFACE "org.freedesktop.NetworkManager.Device"
#define WIFI_IFACE DEV_IFACE ".Wireless"
#define AP_IFACE "org.freedesktop.NetworkManager.AccessPoint"

void
ofono_debug(
    const char* format,
    ...)
{
}

/*==========================================================================*
 * Fake NetworkManager
 *==========================================================================*/

typedef struct fake_ap {
    const char* path;
    const char* ssid;
    gsize ssid_len;
    const char* bssid;
    guint8 strength;
} FakeAp;

/* Read by the fake's thread, written by the test under the lock */
static GMutex nm_lock;
static char* nm_active_ap;
static char* nm_mac;
static guint nm_mtu;
static FakeAp nm_aps[2];

static GTestDBus* test_bus;
static const char* bus_address;
static GThread* nm_thread;
static GMainContext* nm_context;
static GMainLoop* nm_loop;
static GDBusConnection* nm_conn;
static GAsyncQueue* nm_ready;

static const char nm_xml[] =
    "<node>"
    "<interface name='org.freedesktop.NetworkManager'>"
    "<method name='GetAllDevices'><arg type='ao' direction='out'/></method>"
    "</interface>"
    "<interface name='" DEV_IFACE "'>"
    "<property name='Interface' type='s' access='read'/>"
    "<property name='Ip4Config' type='o' access='read'/>"
    "<property name='HwAddress' type='s' access='read'/>"
    "<property name='Mtu' type='u' access='read'/>"
    "</interface>"
    "<interface name='" WIFI_IFACE "'>"
    "<property name='ActiveAccessPoint' type='o' access='read'/>"
    "</interface>"
    "<interface name='" AP_IFACE "'>"
    "<property name='Ssid' type='ay' access='read'/>"
    "<property name='HwAddress' type='s' access='read'/>"
    "<property name='Strength' type='y' access='read'/>"
    "</interface>"
    "<interface name='org.freedesktop.NetworkManager.IP4Config'>"
    "<property name='AddressData' type='aa{sv}' access='read'/>"
    "<property name='Gateway' type='s' access='read'/>"
    "<property name='Nameservers' type='au' access='read'/>"
    "</interface>"
    "</node>";

static
void
nm_method_call(
    GDBusConnection* conn,
    const char* sender,
    const char* path,
    const char* iface,
    const char* method,
    GVariant* args,
    GDBusMethodInvocation* call,
    gpointer user_data)
{
    static const char* const devices[] = { DEV_ETH, DEV_WLAN, NULL };

    g_dbus_method_invocation_return_value(call,
        g_variant_new("(@ao)", g_variant_new_objv(devices, -1)));
}

static
const FakeAp*
nm_ap(
    const char* path)
{
    guint i;

    for (i = 0; i < G_N_ELEMENTS(nm_aps); i++) {
        if (!g_strcmp0(nm_aps[i].path, path)) {
            return nm_aps + i;
        }
    }
    return NULL;
}

static
GVariant*
nm_ap_property(
    const FakeAp* ap,
    const char* name)
{
    if (!strcmp(name, "Ssid")) {
        return g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE, ap->ssid,
            ap->ssid_len, 1);
    } else if (!strcmp(name, "HwAddress")) {
        return g_variant_new_string(ap->bssid);
    } else {
        return g_variant_new_byte(ap->strength);
    }
}

static
GVariant*
nm_ip4_property(
    const char* name)
{
    if (!strcmp(name, "AddressData")) {
        GVariantBuilder list, addr;

        g_variant_builder_init(&list, G_VARIANT_TYPE("aa{sv}"));
        g_variant_builder_init(&addr, G_VARIANT_TYPE_VARDICT);
        g_variant_builder_add(&addr, "{sv}", "address",
            g_variant_new_string("192.168.1.233"));
        g_variant_builder_add(&addr, "{sv}", "prefix",
            g_variant_new_uint32(24));
        g_variant_builder_add_value(&list, g_variant_builder_end(&addr));
        return g_variant_builder_end(&list);
    } else if (!strcmp(name, "Gateway")) {
        return g_variant_new_string("192.168.1.1");
    } else {
        static const guint32 dns[] = { 0x0101a8c0 }; /* 192.168.1.1 */

        return g_variant_new_fixed_array(G_VARIANT_TYPE_UINT32, dns,
            G_N_ELEMENTS(dns), sizeof(dns[0]));
    }
}

static
GVariant*
nm_get_property(
    GDBusConnection* conn,
    const char* sender,
    const char* path,
    const char* iface,
    const char* name,
    GError** error,
    gpointer user_data)
{
    const gboolean wlan = !strcmp(path, DEV_WLAN);
    GVariant* value = NULL;
    const FakeAp* ap;

    g_mutex_lock(&nm_lock);
    if (!strcmp(iface, AP_IFACE)) {
        if ((ap = nm_ap(path)) != NULL) {
            value = nm_ap_property(ap, name);
        }
    } else if (!strcmp(iface, WIFI_IFACE)) {
        value = g_variant_new_object_path(wlan && nm_active_ap ?
            nm_active_ap : "/");
    } else if (!strcmp(iface, DEV_IFACE)) {
        if (!strcmp(name, "Interface")) {
            value = g_variant_new_string(wlan ? "wlan0" : "eth0");
        } else if (!strcmp(name, "Ip4Config")) {
            value = g_variant_new_object_path(wlan ? IP4 : "/");
        } else if (!strcmp(name, "HwAddress")) {
            value = g_variant_new_string(nm_mac);
        } else {
            value = g_variant_new_uint32(nm_mtu);
        }
    } else {
        value = nm_ip4_property(name);
    }
    g_mutex_unlock(&nm_lock);
    if (!value) {
        g_set_error(error, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_OBJECT, "%s",
            path);
    }
    return value;
}

static const GDBusInterfaceVTable nm_vtable = { nm_method_call,
    nm_get_property };

static
gpointer
nm_thread_func(
    gpointer data)
{
    static const char* const ifaces[] = {
        DEV_IFACE, WIFI_IFACE, NULL
    };
    GDBusNodeInfo* info = g_dbus_node_info_new_for_xml(nm_xml, NULL);
    GVariant* reply;
    guint i;

    g_main_context_push_thread_default(nm_context);
    nm_conn = g_dbus_connection_new_for_address_sync(bus_address,
        G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT |
        G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION, NULL, NULL, NULL);
    g_assert(info && nm_conn);
    g_assert(g_dbus_connection_register_object(nm_conn, NM_PATH,
        info->interfaces[0], &nm_vtable, NULL, NULL, NULL));
    for (i = 0; ifaces[i]; i++) {
        GDBusInterfaceInfo* iface = g_dbus_node_info_lookup_interface(info,
            ifaces[i]);

        g_assert(g_dbus_connection_register_object(nm_conn, DEV_WLAN, iface,
            &nm_vtable, NULL, NULL, NULL));
        g_assert(g_dbus_connection_register_object(nm_conn, DEV_ETH, iface,
            &nm_vtable, NULL, NULL, NULL));
    }
    g_assert(g_dbus_connection_register_object(nm_conn, AP1,
        info->interfaces[3], &nm_vtable, NULL, NULL, NULL));
    g_assert(g_dbus_connection_register_object(nm_conn, AP2,
        info->interfaces[3], &nm_vtable, NULL, NULL, NULL));
    g_assert(g_dbus_connection_register_object(nm_conn, IP4,
        info->interfaces[4], &nm_vtable, NULL, NULL, NULL));
    g_dbus_node_info_unref(info);
    reply = g_dbus_connection_call_sync(nm_conn, "org.freedesktop.DBus",
        "/org/freedesktop/DBus", "org.freedesktop.DBus", "RequestName",
        g_variant_new("(su)", "org.freedesktop.NetworkManager", 0), NULL,
        G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL);
    g_assert(reply);
    g_variant_unref(reply);
    g_async_queue_push(nm_ready, GINT_TO_POINTER(1));
    g_main_loop_run(nm_loop);
    g_dbus_connection_close_sync(nm_conn, NULL, NULL);
    g_object_unref(nm_conn);
    g_main_context_pop_thread_default(nm_context);
    return NULL;
}

static
void
nm_start(void)
{
    nm_context = g_main_context_new();
    nm_loop = g_main_loop_new(nm_context, FALSE);
    nm_thread = g_thread_new("fake-nm", nm_thread_func, NULL);
    g_async_queue_pop(nm_ready);
}

static
gboolean
nm_quit(
    gpointer data)
{
    g_main_loop_quit(nm_loop);
    return G_SOURCE_REMOVE;
}

static
void
nm_stop(void)
{
    g_main_context_invoke(nm_context, nm_quit, NULL);
    g_thread_join(nm_thread);
    g_main_loop_unref(nm_loop);
    g_main_context_unref(nm_context);
    nm_thread = NULL;
}

/* PropertiesChanged with one property, the value being consumed */
static
void
nm_changed(
    const char* path,
    const char* iface,
    const char* name,
    GVariant* value)
{
    GVariantBuilder props;

    g_variant_builder_init(&props, G_VARIANT_TYPE_VARDICT);
    g_variant_builder_add(&props, "{sv}", name, value);
    g_assert(g_dbus_connection_emit_signal(nm_conn, NULL, path,
        "org.freedesktop.DBus.Properties", "PropertiesChanged",
        g_variant_new("(s@a{sv}@as)", iface, g_variant_builder_end(&props),
            g_variant_new_strv(NULL, 0)), NULL));
}

static
void
nm_set_strength(
    guint8 strength)
{
    g_mutex_lock(&nm_lock);
    nm_aps[0].strength = strength;
    g_mutex_unlock(&nm_lock);
    nm_changed(AP1, AP_IFACE, "Strength", g_variant_new_byte(strength));
}

static
void
nm_set_active_ap(
    const char* path)
{
    g_mutex_lock(&nm_lock);
    g_free(nm_active_ap);
    nm_active_ap = g_strdup(path);
    g_mutex_unlock(&nm_lock);
    nm_changed(DEV_WLAN, WIFI_IFACE, "ActiveAccessPoint",
        g_variant_new_object_path(path ? path : "/"));
}

/*==========================================================================*
 * What the backend reports
 *==========================================================================*/

static int calls;
static int wifi_calls;
static GString* order;      /* "a" for an address, "w" for Wi-Fi */
static gboolean last_wifi;
static char* last_ssid;
static char* last_bssid;
static char* last_mac;
static guint last_mtu;
static guint last_strength;
static char* last_addr;
static char* last_dns;

static
void
on_address(
    const char* addr,
    guint32 prefix,
    const char* gateway,
    guint32 dns_count,
    const char* dns,
    void* user_data)
{
    g_assert(user_data == &calls);
    calls++;
    g_string_append_c(order, 'a');
    g_free(last_addr);
    g_free(last_dns);
    last_addr = g_strdup_printf("%s/%u %s", addr, prefix, gateway);
    last_dns = g_strdup_printf("%u %s", dns_count, dns);
}

static
void
on_wifi(
    const CmWifi* wifi,
    void* user_data)
{
    g_assert(user_data == &calls);
    wifi_calls++;
    g_string_append_c(order, 'w');
    g_clear_pointer(&last_ssid, g_free);
    g_clear_pointer(&last_bssid, g_free);
    g_clear_pointer(&last_mac, g_free);
    last_wifi = wifi != NULL;
    if (wifi) {
        last_ssid = g_strdup(wifi->ssid);
        last_bssid = g_strdup(wifi->bssid);
        last_mac = g_strdup(wifi->mac);
        last_mtu = wifi->mtu;
        last_strength = wifi->strength;
    }
}

static
gboolean
timeout_cb(
    gpointer data)
{
    *(gboolean*)data = TRUE;
    return G_SOURCE_REMOVE;
}

/* Runs the main loop until there are this many Wi-Fi reports */
static
void
wait_wifi(
    int count)
{
    gboolean timeout = FALSE;
    guint id = g_timeout_add(WAIT_MS, timeout_cb, &timeout);

    while (wifi_calls < count && !timeout) {
        g_main_context_iteration(NULL, TRUE);
    }
    g_assert(!timeout);
    g_source_remove(id);
}

/* Runs the main loop for a while, for things that must not happen */
static
void
run_quiet(void)
{
    gboolean done = FALSE;

    g_timeout_add(QUIET_MS, timeout_cb, &done);
    while (!done) {
        g_main_context_iteration(NULL, TRUE);
    }
}

static
void
setup(
    const char* active_ap)
{
    static const char hidden[] = "";

    calls = wifi_calls = 0;
    g_string_truncate(order, 0);
    g_mutex_lock(&nm_lock);
    g_free(nm_active_ap);
    g_free(nm_mac);
    nm_active_ap = g_strdup(active_ap);
    nm_mac = g_strdup("BC:38:98:A8:38:60");
    nm_mtu = 1500;
    nm_aps[0].path = AP1;
    nm_aps[0].ssid = "Home";
    nm_aps[0].ssid_len = 4;
    nm_aps[0].bssid = "34:97:F6:01:B9:FC";
    nm_aps[0].strength = 62;
    nm_aps[1].path = AP2;
    nm_aps[1].ssid = hidden;
    nm_aps[1].ssid_len = 0;
    nm_aps[1].bssid = "34:97:F6:01:B9:FD";
    nm_aps[1].strength = 40;
    g_mutex_unlock(&nm_lock);
}

/*==========================================================================*
 * Tests
 *==========================================================================*/

static
void
test_wifi(void)
{
    NMInfo nm;

    memset(&nm, 0, sizeof(nm));
    setup(AP1);
    g_assert(nm_initialize(&nm, "wlan0", on_address, on_wifi, &calls));

    /* The access point first, our BSSID in ConnMan's case */
    g_assert_cmpstr(order->str, == ,"wa");
    g_assert(last_wifi);
    g_assert_cmpstr(last_ssid, == ,"Home");
    g_assert_cmpstr(last_bssid, == ,"34:97:f6:01:b9:fc");
    g_assert_cmpstr(last_mac, == ,"BC:38:98:A8:38:60");
    g_assert_cmpuint(last_mtu, == ,1500);
    /* 62 % is -62.8 dBm, ConnMan's 57 */
    g_assert_cmpuint(last_strength, == ,57);
    g_assert_cmpstr(last_addr, == ,"192.168.1.233/24 192.168.1.1");
    g_assert_cmpstr(last_dns, == ,"1 192.168.1.1");

    /* A new strength is reported, the same one isn't */
    nm_set_strength(70);
    wait_wifi(2);
    g_assert_cmpuint(last_strength, == ,62);
    nm_set_strength(70);
    run_quiet();
    g_assert_cmpint(wifi_calls, == ,2);

    /* NetworkManager's 100 % is -40 dBm and above, its 0 -100 and below */
    nm_set_strength(100);
    wait_wifi(3);
    g_assert_cmpuint(last_strength, == ,80);
    nm_set_strength(0);
    wait_wifi(4);
    g_assert_cmpuint(last_strength, == ,20);

    /* Roaming to a hidden network */
    nm_set_active_ap(AP2);
    wait_wifi(5);
    g_assert(last_wifi);
    g_assert_cmpstr(last_ssid, == ,"");
    g_assert_cmpstr(last_bssid, == ,"34:97:f6:01:b9:fd");
    g_assert_cmpuint(last_strength, == ,44);

    /* The other access point's changes don't count any more */
    nm_set_strength(80);
    run_quiet();
    g_assert_cmpint(wifi_calls, == ,5);

    /* A new MTU on the device */
    g_mutex_lock(&nm_lock);
    nm_mtu = 1400;
    g_mutex_unlock(&nm_lock);
    nm_changed(DEV_WLAN, DEV_IFACE, "Mtu", g_variant_new_uint32(1400));
    wait_wifi(6);
    g_assert_cmpuint(last_mtu, == ,1400);

    /* Gone */
    nm_set_active_ap(NULL);
    wait_wifi(7);
    g_assert(!last_wifi);
    nm_set_active_ap(NULL);
    run_quiet();
    g_assert_cmpint(wifi_calls, == ,7);
    g_assert_cmpint(calls, == ,1);
    nm_info_free(&nm);
}

static
void
test_associates_later(void)
{
    NMInfo nm;

    memset(&nm, 0, sizeof(nm));
    setup(NULL);
    g_assert(nm_initialize(&nm, "wlan0", on_address, on_wifi, &calls));
    g_assert_cmpint(wifi_calls, == ,0);
    nm_set_active_ap(AP1);
    wait_wifi(1);
    g_assert(last_wifi);
    g_assert_cmpstr(last_ssid, == ,"Home");
    nm_info_free(&nm);
}

static
void
test_invalid_ssid(void)
{
    static const char latin1[] = "Caf\xe9";
    NMInfo nm;

    memset(&nm, 0, sizeof(nm));
    setup(AP1);
    g_mutex_lock(&nm_lock);
    nm_aps[0].ssid = latin1;
    nm_aps[0].ssid_len = 4;
    g_mutex_unlock(&nm_lock);
    g_assert(nm_initialize(&nm, "wlan0", on_address, on_wifi, &calls));
    g_assert(last_wifi);
    g_assert(g_utf8_validate(last_ssid, -1, NULL));
    g_assert(g_str_has_prefix(last_ssid, "Caf"));
    nm_info_free(&nm);
}

static
void
test_no_wifi_func(void)
{
    NMInfo nm;

    memset(&nm, 0, sizeof(nm));
    setup(AP1);
    g_assert(nm_initialize(&nm, "wlan0", on_address, NULL, &calls));
    g_assert_cmpstr(order->str, == ,"a");
    nm_set_strength(70);
    run_quiet();
    g_assert_cmpint(wifi_calls, == ,0);
    nm_info_free(&nm);
}

static
void
test_not_ours(void)
{
    NMInfo nm;

    memset(&nm, 0, sizeof(nm));
    setup(AP1);
    g_assert(!nm_initialize(&nm, "wlan1", on_address, on_wifi, &calls));
    g_assert_cmpint(calls + wifi_calls, == ,0);
    nm_info_free(&nm);
}

static
void
test_free(void)
{
    NMInfo* nm = g_new0(NMInfo, 1);

    setup(AP1);
    g_assert(nm_initialize(nm, "wlan0", on_address, on_wifi, &calls));
    g_assert_cmpint(wifi_calls, == ,1);
    nm_info_free(nm);

    /* Nothing may touch it after this, even reused */
    memset(nm, 0x55, sizeof(*nm));
    nm_set_strength(70);
    nm_set_active_ap(AP2);
    run_quiet();
    g_assert_cmpint(wifi_calls, == ,1);
    g_free(nm);
}

static
void
test_no_networkmanager(void)
{
    NMInfo nm;

    nm_stop();
    memset(&nm, 0, sizeof(nm));
    setup(AP1);
    g_assert(!nm_initialize(&nm, "wlan0", on_address, on_wifi, &calls));
    g_assert_cmpint(calls + wifi_calls, == ,0);
    nm_info_free(&nm);
    nm_start();
}

int
main(
    int argc,
    char* argv[])
{
    int ret;

    g_test_init(&argc, &argv, NULL);

    /* The backend is on the system bus: make that a private one */
    test_bus = g_test_dbus_new(G_TEST_DBUS_NONE);
    g_test_dbus_up(test_bus);
    bus_address = g_test_dbus_get_bus_address(test_bus);
    g_setenv("DBUS_SYSTEM_BUS_ADDRESS", bus_address, TRUE);
    nm_ready = g_async_queue_new();
    order = g_string_new(NULL);
    nm_start();

    g_test_add_func("/nm_dbus/wifi", test_wifi);
    g_test_add_func("/nm_dbus/associates_later", test_associates_later);
    g_test_add_func("/nm_dbus/invalid_ssid", test_invalid_ssid);
    g_test_add_func("/nm_dbus/no_wifi_func", test_no_wifi_func);
    g_test_add_func("/nm_dbus/not_ours", test_not_ours);
    g_test_add_func("/nm_dbus/free", test_free);
    g_test_add_func("/nm_dbus/no_networkmanager", test_no_networkmanager);
    ret = g_test_run();

    nm_stop();
    g_string_free(order, TRUE);
    g_async_queue_unref(nm_ready);
    g_free(nm_active_ap);
    g_free(nm_mac);
    g_free(last_ssid);
    g_free(last_bssid);
    g_free(last_mac);
    g_free(last_addr);
    g_free(last_dns);
    g_test_dbus_down(test_bus);
    g_object_unref(test_bus);
    return ret;
}

/*
 * Local Variables:
 * mode: C
 * c-basic-offset: 4
 * indent-tabs-mode: nil
 * End:
 */
