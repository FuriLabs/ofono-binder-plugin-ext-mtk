/*
 *  oFono - Open Source Telephony - binder based adaptation MTK plugin
 *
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

#include "nm_dbus.h"
#include "mtk_util.h"
#include <gio/gio.h>
#include <ofono/log.h>
#include <string.h>

#define NM_DBUS_SERVICE "org.freedesktop.NetworkManager"
#define NM_DBUS_PATH "/org/freedesktop/NetworkManager"
#define NM_DBUS_INTERFACE "org.freedesktop.NetworkManager"
#define NM_DEVICE_INTERFACE "org.freedesktop.NetworkManager.Device"
#define NM_WIRELESS_INTERFACE NM_DEVICE_INTERFACE ".Wireless"
#define NM_AP_INTERFACE "org.freedesktop.NetworkManager.AccessPoint"
#define NM_IP4CONFIG_INTERFACE "org.freedesktop.NetworkManager.IP4Config"

/* Someone else may hold the proxy, it must not call us after this */
static
void
nm_info_release_proxy(
    GDBusProxy** proxy,
    NMInfo* nm_info)
{
    if (*proxy) {
        g_signal_handlers_disconnect_by_data(*proxy, nm_info);
        g_object_unref(*proxy);
        *proxy = NULL;
    }
}

void
nm_info_free(
    NMInfo* nm_info)
{
    if (!nm_info) {
        return;
    }
    g_free(nm_info->ipv4_addr);
    g_free(nm_info->ipv4_gateway);
    g_free(nm_info->dns_servers);
    g_free(nm_info->ssid);
    g_free(nm_info->bssid);
    g_free(nm_info->mac);
    nm_info_release_proxy(&nm_info->iface_proxy, nm_info);
    nm_info_release_proxy(&nm_info->wireless_proxy, nm_info);
    nm_info_release_proxy(&nm_info->ap_proxy, nm_info);
    nm_info_release_proxy(&nm_info->ip4config_proxy, nm_info);
    if (nm_info->connection) {
        g_object_unref(nm_info->connection);
    }
    memset(nm_info, 0, sizeof(NMInfo));
}

static
void
update_ip4_info(
    NMInfo* nm_info,
    GDBusProxy* proxy)
{
    GVariant* addresses, * gateway, * nameservers;
    GVariantIter iter;
    GVariant* child;

    g_free(nm_info->ipv4_addr);
    g_free(nm_info->ipv4_gateway);
    g_free(nm_info->dns_servers);
    nm_info->ipv4_addr = NULL;
    nm_info->ipv4_gateway = NULL;
    nm_info->dns_servers = NULL;
    nm_info->ipv4_prefix_len = 0;
    nm_info->dns_count = 0;

    addresses = g_dbus_proxy_get_cached_property(proxy, "AddressData");
    if (addresses) {
        g_variant_iter_init(&iter, addresses);
        if ((child = g_variant_iter_next_value(&iter))) {
            GVariant* address_variant, * prefix_variant;

            address_variant = g_variant_lookup_value(child, "address", G_VARIANT_TYPE_STRING);
            if (address_variant) {
                nm_info->ipv4_addr = g_variant_dup_string(address_variant, NULL);
                g_variant_unref(address_variant);
            }

            prefix_variant = g_variant_lookup_value(child, "prefix", G_VARIANT_TYPE_UINT32);
            if (prefix_variant) {
                nm_info->ipv4_prefix_len = g_variant_get_uint32(prefix_variant);
                g_variant_unref(prefix_variant);
            }

            g_variant_unref(child);
        }
        g_variant_unref(addresses);
    }

    gateway = g_dbus_proxy_get_cached_property(proxy, "Gateway");
    if (gateway) {
        nm_info->ipv4_gateway = g_variant_dup_string(gateway, NULL);
        g_variant_unref(gateway);
    }

    nameservers = g_dbus_proxy_get_cached_property(proxy, "Nameservers");
    if (nameservers) {
        nm_info->dns_servers = mtk_util_dns_servers(nameservers,
            &nm_info->dns_count);
        g_variant_unref(nameservers);
    }

    if (nm_info->callback) {
        nm_info->callback(nm_info->ipv4_addr, nm_info->ipv4_prefix_len, nm_info->ipv4_gateway, nm_info->dns_count, nm_info->dns_servers, nm_info->user_data);
    }
}

static
void
on_ip4config_properties_changed(
    GDBusProxy* proxy,
    GVariant* changed_properties,
    GStrv invalidated_properties,
    gpointer user_data)
{
    NMInfo* nm_info = (NMInfo*)user_data;
    GVariantIter iter;
    const gchar* key;
    GVariant* value;

    g_variant_iter_init(&iter, changed_properties);
    while (g_variant_iter_loop(&iter, "{&sv}", &key, &value)) {
        if (g_strcmp0(key, "AddressData") == 0 ||
            g_strcmp0(key, "Gateway") == 0 ||
            g_strcmp0(key, "Nameservers") == 0) {
            update_ip4_info(nm_info, proxy);

            /* The loop only frees the value if it runs to the end */
            g_variant_unref(value);
            break;
        }
    }
}

static
void
setup_ip4config_proxy(
    NMInfo* nm_info,
    const gchar* ip4config_path)
{
    GError* error = NULL;

    nm_info_release_proxy(&nm_info->ip4config_proxy, nm_info);

    /* "/" means that the device has no IPv4 configuration */
    if (!g_strcmp0(ip4config_path, "/")) {
        DBG("The device has no IPv4 configuration");
        return;
    }

    nm_info->ip4config_proxy = g_dbus_proxy_new_sync(nm_info->connection,
                                            G_DBUS_PROXY_FLAGS_NONE,
                                            NULL,
                                            NM_DBUS_SERVICE,
                                            ip4config_path,
                                            NM_IP4CONFIG_INTERFACE,
                                            NULL,
                                            &error);
    if (error) {
        g_error_free(error);
    } else {
        g_signal_connect(nm_info->ip4config_proxy, "g-properties-changed",
                         G_CALLBACK(on_ip4config_properties_changed), nm_info);
        update_ip4_info(nm_info, nm_info->ip4config_proxy);
    }
}

static
char*
nm_info_string(
    GDBusProxy* proxy,
    const char* name)
{
    GVariant* value = proxy ? g_dbus_proxy_get_cached_property(proxy, name) :
        NULL;
    char* str = NULL;

    if (value) {
        if (g_variant_is_of_type(value, G_VARIANT_TYPE_STRING)) {
            str = g_variant_dup_string(value, NULL);
        }
        g_variant_unref(value);
    }
    return str;
}

static
guint
nm_info_uint(
    GDBusProxy* proxy,
    const char* name)
{
    GVariant* value = proxy ? g_dbus_proxy_get_cached_property(proxy, name) :
        NULL;
    guint n = 0;

    if (value) {
        if (g_variant_is_of_type(value, G_VARIANT_TYPE_UINT32)) {
            n = g_variant_get_uint32(value);
        } else if (g_variant_is_of_type(value, G_VARIANT_TYPE_BYTE)) {
            n = g_variant_get_byte(value);
        }
        g_variant_unref(value);
    }
    return n;
}

/* The SSID is bytes, "" for a hidden network */
static
char*
nm_info_ssid(
    GDBusProxy* proxy)
{
    GVariant* value = g_dbus_proxy_get_cached_property(proxy, "Ssid");
    char* ssid = NULL;

    if (value) {
        if (g_variant_is_of_type(value, G_VARIANT_TYPE_BYTESTRING)) {
            gsize len = 0;
            const char* bytes = g_variant_get_fixed_array(value, &len, 1);

            ssid = g_utf8_make_valid(bytes ? bytes : "", (gssize)len);
        }
        g_variant_unref(value);
    }
    return ssid ? ssid : g_strdup("");
}

/*
 * NetworkManager's Strength is a quality in percent, which it makes from
 * the dBm as 0 at -100 and below, 100 at -40 and above, linear between
 * (nm_wifi_utils_level_to_quality). CmWifi has ConnMan's scale, the RSSI
 * plus 120, so turn it back into dBm first: dBm = quality * 0.6 - 100.
 */
static
guint
nm_info_strength(
    guint quality)
{
    return 20 + (MIN(quality, 100) * 3 + 2) / 5;
}

static
void
nm_info_update_wifi(
    NMInfo* nm_info)
{
    const gboolean have_ap = nm_info->ap_proxy != NULL;
    char* ssid = have_ap ? nm_info_ssid(nm_info->ap_proxy) : NULL;
    char* bssid = have_ap ? nm_info_string(nm_info->ap_proxy, "HwAddress") :
        NULL;
    char* mac = have_ap ? nm_info_string(nm_info->iface_proxy, "HwAddress") :
        NULL;
    const guint mtu = have_ap ? nm_info_uint(nm_info->iface_proxy, "Mtu") : 0;
    const guint strength = have_ap ?
        nm_info_strength(nm_info_uint(nm_info->ap_proxy, "Strength")) : 0;

    /* ConnMan's BSSID, which the modem took, is lower case */
    if (bssid) {
        char* lower = g_ascii_strdown(bssid, -1);

        g_free(bssid);
        bssid = lower;
    }

    if (have_ap != nm_info->have_ap || g_strcmp0(ssid, nm_info->ssid) ||
        g_strcmp0(bssid, nm_info->bssid) || mtu != nm_info->mtu ||
        g_strcmp0(mac, nm_info->mac) || strength != nm_info->strength) {
        g_free(nm_info->ssid);
        g_free(nm_info->bssid);
        g_free(nm_info->mac);
        nm_info->have_ap = have_ap;
        nm_info->ssid = ssid;
        nm_info->bssid = bssid;
        nm_info->mtu = mtu;
        nm_info->mac = mac;
        nm_info->strength = strength;
        if (!nm_info->wifi_callback) {
            return;
        } else if (have_ap) {
            CmWifi wifi;

            wifi.ssid = ssid;
            wifi.bssid = bssid ? bssid : "";
            wifi.mtu = mtu;
            wifi.mac = mac ? mac : "";
            wifi.strength = strength;
            nm_info->wifi_callback(&wifi, nm_info->user_data);
        } else {
            nm_info->wifi_callback(NULL, nm_info->user_data);
        }
    } else {
        g_free(ssid);
        g_free(bssid);
        g_free(mac);
    }
}

static
gboolean
nm_info_changed(
    GVariant* changed_properties,
    const char* const* names)
{
    guint i;

    for (i = 0; names[i]; i++) {
        GVariant* value = g_variant_lookup_value(changed_properties,
            names[i], NULL);

        if (value) {
            g_variant_unref(value);
            return TRUE;
        }
    }
    return FALSE;
}

static
void
on_ap_properties_changed(
    GDBusProxy* proxy,
    GVariant* changed_properties,
    GStrv invalidated_properties,
    gpointer user_data)
{
    static const char* const names[] = {
        "Ssid", "HwAddress", "Strength", NULL
    };

    if (nm_info_changed(changed_properties, names)) {
        nm_info_update_wifi((NMInfo*)user_data);
    }
}

static
void
setup_ap_proxy(
    NMInfo* nm_info,
    const gchar* ap_path)
{
    nm_info_release_proxy(&nm_info->ap_proxy, nm_info);

    /* "/" means that the device isn't associated */
    if (ap_path && g_strcmp0(ap_path, "/")) {
        nm_info->ap_proxy = g_dbus_proxy_new_sync(nm_info->connection,
            G_DBUS_PROXY_FLAGS_NONE, NULL, NM_DBUS_SERVICE, ap_path,
            NM_AP_INTERFACE, NULL, NULL);
        if (nm_info->ap_proxy) {
            g_signal_connect(nm_info->ap_proxy, "g-properties-changed",
                G_CALLBACK(on_ap_properties_changed), nm_info);
        }
    }
    nm_info_update_wifi(nm_info);
}

static
void
setup_active_ap(
    NMInfo* nm_info)
{
    GVariant* ap = g_dbus_proxy_get_cached_property(nm_info->wireless_proxy,
        "ActiveAccessPoint");

    if (ap && g_variant_is_of_type(ap, G_VARIANT_TYPE_OBJECT_PATH)) {
        setup_ap_proxy(nm_info, g_variant_get_string(ap, NULL));
    } else {
        setup_ap_proxy(nm_info, NULL);
    }
    if (ap) {
        g_variant_unref(ap);
    }
}

static
void
on_wireless_properties_changed(
    GDBusProxy* proxy,
    GVariant* changed_properties,
    GStrv invalidated_properties,
    gpointer user_data)
{
    static const char* const names[] = { "ActiveAccessPoint", NULL };

    if (nm_info_changed(changed_properties, names)) {
        setup_active_ap((NMInfo*)user_data);
    }
}

static
void
setup_wireless_proxy(
    NMInfo* nm_info,
    const gchar* device_path)
{
    nm_info->wireless_proxy = g_dbus_proxy_new_sync(nm_info->connection,
        G_DBUS_PROXY_FLAGS_NONE, NULL, NM_DBUS_SERVICE, device_path,
        NM_WIRELESS_INTERFACE, NULL, NULL);
    if (nm_info->wireless_proxy) {
        g_signal_connect(nm_info->wireless_proxy, "g-properties-changed",
            G_CALLBACK(on_wireless_properties_changed), nm_info);
        setup_active_ap(nm_info);
    }
}

static
void
on_interface_properties_changed(
    GDBusProxy* proxy,
    GVariant* changed_properties,
    GStrv invalidated_properties,
    gpointer user_data)
{
    static const char* const names[] = { "HwAddress", "Mtu", NULL };
    NMInfo* nm_info = (NMInfo*)user_data;
    GVariantIter iter;
    const gchar* key;
    GVariant* value;

    if (nm_info_changed(changed_properties, names)) {
        nm_info_update_wifi(nm_info);
    }
    g_variant_iter_init(&iter, changed_properties);
    while (g_variant_iter_loop(&iter, "{&sv}", &key, &value)) {
        if (g_strcmp0(key, "Ip4Config") == 0) {
            if (g_variant_is_of_type(value, G_VARIANT_TYPE_OBJECT_PATH)) {
                setup_ip4config_proxy(nm_info,
                    g_variant_get_string(value, NULL));
            }
        }
    }
}

static
gboolean
find_iface(
    NMInfo* nm_info,
    const char* iface_name)
{
    GDBusProxy* nm_proxy;
    GError* error = NULL;
    GVariant* result;
    GVariantIter* iter;
    const gchar* object_path;
    gboolean found = FALSE;

    nm_proxy = g_dbus_proxy_new_sync(nm_info->connection,
                                     G_DBUS_PROXY_FLAGS_NONE,
                                     NULL,
                                     NM_DBUS_SERVICE,
                                     NM_DBUS_PATH,
                                     NM_DBUS_INTERFACE,
                                     NULL,
                                     &error);
    if (error) {
        g_error_free(error);
        return FALSE;
    }

    result = g_dbus_proxy_call_sync(nm_proxy,
                                    "GetAllDevices",
                                    NULL,
                                    G_DBUS_CALL_FLAGS_NONE,
                                    -1,
                                    NULL,
                                    &error);
    if (error) {
        g_error_free(error);
        g_object_unref(nm_proxy);
        return FALSE;
    }

    g_variant_get(result, "(ao)", &iter);
    while (g_variant_iter_next(iter, "&o", &object_path)) {
        GDBusProxy* device_proxy;

        device_proxy = g_dbus_proxy_new_sync(nm_info->connection,
                                             G_DBUS_PROXY_FLAGS_NONE,
                                             NULL,
                                             NM_DBUS_SERVICE,
                                             object_path,
                                             NM_DEVICE_INTERFACE,
                                             NULL,
                                             &error);
        if (error) {
            g_error_free(error);
            error = NULL;
            continue;
        }

        GVariant* interface = g_dbus_proxy_get_cached_property(device_proxy, "Interface");
        if (interface) {
            const gchar* iface = g_variant_get_string(interface, NULL);
            if (g_strcmp0(iface, iface_name) == 0) {
                nm_info->iface_proxy = device_proxy;
                g_signal_connect(nm_info->iface_proxy, "g-properties-changed",
                                 G_CALLBACK(on_interface_properties_changed), nm_info);

                /* The modem wants the access point before the address */
                if (nm_info->wifi_callback) {
                    setup_wireless_proxy(nm_info, object_path);
                }
                GVariant* ip4config = g_dbus_proxy_get_cached_property(nm_info->iface_proxy, "Ip4Config");
                if (ip4config) {
                    const gchar* ip4config_path = g_variant_get_string(ip4config, NULL);
                    setup_ip4config_proxy(nm_info, ip4config_path);
                    g_variant_unref(ip4config);
                }
                found = TRUE;
            } else {
                g_object_unref(device_proxy);
            }
            g_variant_unref(interface);
        } else {
            g_object_unref(device_proxy);
        }

        if (found) {
            break;
        }
    }

    g_variant_iter_free(iter);
    g_variant_unref(result);
    g_object_unref(nm_proxy);

    return found;
}

gboolean
nm_initialize(
    NMInfo* nm_info,
    const char* iface_name,
    void (*callback)(const char* ipv4_addr, guint32 ipv4_prefix_len, const char* ipv4_gateway, guint32 dns_count, const char* dns_servers, void* user_data),
    CmWifiFunc wifi_callback,
    void* user_data)
{
    GError* error = NULL;

    nm_info_free(nm_info);
    nm_info->connection = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, &error);
    if (error) {
        g_error_free(error);
        return FALSE;
    }

    nm_info->callback = callback;
    nm_info->wifi_callback = wifi_callback;
    nm_info->user_data = user_data;

    return find_iface(nm_info, iface_name);
}

/*
 * Local Variables:
 * mode: C
 * c-basic-offset: 4
 * indent-tabs-mode: nil
 * End:
 */
