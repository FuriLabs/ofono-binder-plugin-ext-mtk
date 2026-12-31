/*
 *  oFono - Open Source Telephony - binder based adaptation MTK plugin
 *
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

#include "cm_dbus.h"
#include "mtk_util.h"

#include <ofono/log.h>

#include <gio/gio.h>

#define CM_SERVICE "net.connman"
#define CM_MANAGER_PATH "/"
#define CM_MANAGER_INTERFACE "net.connman.Manager"
#define CM_SERVICE_INTERFACE "net.connman.Service"

/* GetServices in flight. Its watch is NULL once it's been superseded. */
typedef struct cm_watch_query {
    CmWatch* watch;
    GCancellable* cancel;
} CmWatchQuery;

const char* cm_watch_ipv6_routes = "/proc/net/ipv6_route";

struct cm_watch {
    GDBusConnection* bus;
    CmWatchQuery* query;
    char* ifname;
    char* owner;            /* ConnMan's unique name while it runs */
    guint name_watch;
    guint services_changed;
    guint property_changed;
    CmWatchFunc func;
    CmWifiFunc wifi_func;
    void* user_data;
    /* The service the interface is connected with, NULL if none */
    char* path;
    char* ssid;
    char* bssid;
    guint mtu;
    char* mac;
    guint strength;
    /* What the function was last told, all NULL and 0 before that */
    char* addr;
    guint32 prefix_len;
    char* gateway;
    char* addr6;            /* NULL without a usable IPv6 address */
    guint prefix_len6;
    char* gateway6;
    guint32 dns_count;
    char* dns;
};

static
char*
cm_watch_dict_string(
    GVariant* dict,
    const char* key)
{
    char* value = NULL;

    if (dict) {
        g_variant_lookup(dict, key, "s", &value);
    }
    return value;
}

/* The interface's default IPv6 route in the kernel, NULL if none */
static
char*
cm_watch_kernel_gateway6(
    CmWatch* self)
{
    char* routes = NULL;
    char* gateway = NULL;

    if (g_file_get_contents(cm_watch_ipv6_routes, &routes, NULL, NULL)) {
        gateway = mtk_util_ipv6_default_gateway(routes, self->ifname);
        g_free(routes);
    }
    return gateway;
}

static
void
cm_watch_report(
    CmWatch* self,
    char* addr,
    guint32 prefix_len,
    char* gateway,
    char* addr6,
    guint prefix_len6,
    char* gateway6,
    char* dns,
    guint32 dns_count)
{
    /* Takes the strings */
    if (g_strcmp0(addr, self->addr) || prefix_len != self->prefix_len ||
        g_strcmp0(gateway, self->gateway) || g_strcmp0(dns, self->dns) ||
        g_strcmp0(addr6, self->addr6) || prefix_len6 != self->prefix_len6 ||
        g_strcmp0(gateway6, self->gateway6)) {
        CmIpv6 ipv6;

        g_free(self->addr);
        g_free(self->gateway);
        g_free(self->addr6);
        g_free(self->gateway6);
        g_free(self->dns);
        self->addr = addr;
        self->prefix_len = prefix_len;
        self->gateway = gateway;
        self->addr6 = addr6;
        self->prefix_len6 = prefix_len6;
        self->gateway6 = gateway6;
        self->dns = dns;
        self->dns_count = dns_count;
        DBG("%s: %s/%u gateway %s, %s/%u gateway %s, dns %s", self->ifname,
            addr ? addr : "none", prefix_len, gateway ? gateway : "none",
            addr6 ? addr6 : "none", prefix_len6,
            gateway6 ? gateway6 : "none", dns ? dns : "none");
        ipv6.addr = addr6;
        ipv6.prefix_len = prefix_len6;
        ipv6.gateway = gateway6 ? gateway6 : "";
        self->func(addr, prefix_len, gateway, addr6 ? &ipv6 : NULL,
            dns_count, dns, self->user_data);
    } else {
        g_free(addr);
        g_free(gateway);
        g_free(addr6);
        g_free(gateway6);
        g_free(dns);
    }
}

static
void
cm_watch_report_none(
    CmWatch* self)
{
    cm_watch_report(self, NULL, 0, NULL, NULL, 0, NULL, NULL, 0);
}

/* Whether this is the connected service of our interface */
static
gboolean
cm_watch_is_ours(
    CmWatch* self,
    GVariant* props)
{
    GVariant* ethernet = g_variant_lookup_value(props, "Ethernet",
        G_VARIANT_TYPE_VARDICT);
    char* iface = cm_watch_dict_string(ethernet, "Interface");
    char* state = cm_watch_dict_string(props, "State");
    const gboolean ours = !g_strcmp0(iface, self->ifname) &&
        (!g_strcmp0(state, "ready") || !g_strcmp0(state, "online"));

    g_free(state);
    g_free(iface);
    if (ethernet) {
        g_variant_unref(ethernet);
    }
    return ours;
}

static
void
cm_watch_notify_wifi(
    CmWatch* self)
{
    if (self->wifi_func) {
        if (self->path) {
            CmWifi wifi;

            wifi.ssid = self->ssid ? self->ssid : "";
            wifi.bssid = self->bssid ? self->bssid : "";
            wifi.mtu = self->mtu;
            wifi.mac = self->mac ? self->mac : "";
            wifi.strength = self->strength;
            self->wifi_func(&wifi, self->user_data);
        } else {
            self->wifi_func(NULL, self->user_data);
        }
    }
}

static
void
cm_watch_report_wifi(
    CmWatch* self,
    char* path,
    char* ssid,
    char* bssid,
    guint mtu,
    char* mac,
    guint strength)
{
    /* Takes the strings */
    if (g_strcmp0(path, self->path) || g_strcmp0(ssid, self->ssid) ||
        g_strcmp0(bssid, self->bssid) || mtu != self->mtu ||
        g_strcmp0(mac, self->mac) || strength != self->strength) {
        g_free(self->path);
        g_free(self->ssid);
        g_free(self->bssid);
        g_free(self->mac);
        self->path = path;
        self->ssid = ssid;
        self->bssid = bssid;
        self->mtu = mtu;
        self->mac = mac;
        self->strength = strength;
        DBG("%s: %s %s, strength %u", self->ifname, path ? path : "none",
            bssid ? bssid : "", strength);
        cm_watch_notify_wifi(self);
    } else {
        g_free(path);
        g_free(ssid);
        g_free(bssid);
        g_free(mac);
    }
}

static
void
cm_watch_report_wifi_none(
    CmWatch* self)
{
    cm_watch_report_wifi(self, NULL, NULL, NULL, 0, NULL, 0);
}

/* What the modem needs to know of our connected service */
static
void
cm_watch_service(
    CmWatch* self,
    const char* path,
    GVariant* props)
{
    GVariant* ethernet = g_variant_lookup_value(props, "Ethernet",
        G_VARIANT_TYPE_VARDICT);
    GVariant* ipv4 = g_variant_lookup_value(props, "IPv4",
        G_VARIANT_TYPE_VARDICT);
    GVariant* ipv6 = g_variant_lookup_value(props, "IPv6",
        G_VARIANT_TYPE_VARDICT);
    GVariant* ns = g_variant_lookup_value(props, "Nameservers",
        G_VARIANT_TYPE_STRING_ARRAY);
    char* addr = cm_watch_dict_string(ipv4, "Address");
    guint16 mtu = 0;
    guint8 strength = 0;

    g_variant_lookup(props, "Strength", "y", &strength);
    if (ethernet) {
        g_variant_lookup(ethernet, "MTU", "q", &mtu);
    }
    cm_watch_report_wifi(self, g_strdup(path),
        cm_watch_dict_string(props, "Name"),
        cm_watch_dict_string(props, "BSSID"), mtu,
        cm_watch_dict_string(ethernet, "Address"), strength);

    if (addr) {
        char* netmask = cm_watch_dict_string(ipv4, "Netmask");
        char* addr6 = cm_watch_dict_string(ipv6, "Address");
        char* gateway6 = NULL;
        guint8 prefix_len6 = 0;
        guint32 dns_count = 0;
        char* dns;

        /* The modem gets the IPv6 address along with the IPv4 one */
        if (mtk_util_ipv6_usable(addr6)) {
            g_variant_lookup(ipv6, "PrefixLength", "y", &prefix_len6);
            gateway6 = cm_watch_dict_string(ipv6, "Gateway");
            if (!gateway6) {
                /*
                 * MediaTek's WifiPdnHandler takes the gateway from the
                 * interface's routes, link-local as it usually is.
                 */
                gateway6 = cm_watch_kernel_gateway6(self);
            }
        } else {
            g_free(addr6);
            addr6 = NULL;
        }
        dns = mtk_util_dns_servers(ns, addr6 != NULL, &dns_count);
        cm_watch_report(self, addr, mtk_util_ipv4_prefix_len(netmask),
            cm_watch_dict_string(ipv4, "Gateway"), addr6, prefix_len6,
            gateway6, dns, dns_count);
        g_free(netmask);
    } else {
        /* No IPv4 address yet */
        cm_watch_report_none(self);
    }

    if (ns) {
        g_variant_unref(ns);
    }
    if (ipv6) {
        g_variant_unref(ipv6);
    }
    if (ipv4) {
        g_variant_unref(ipv4);
    }
    if (ethernet) {
        g_variant_unref(ethernet);
    }
}

static
void
cm_watch_services(
    CmWatch* self,
    GVariant* services)
{
    GVariantIter iter;
    const char* path;
    GVariant* props;

    /* ConnMan lists the services best first */
    g_variant_iter_init(&iter, services);
    while (g_variant_iter_next(&iter, "(&o@a{sv})", &path, &props)) {
        const gboolean ours = cm_watch_is_ours(self, props);

        if (ours) {
            cm_watch_service(self, path, props);
        }
        g_variant_unref(props);
        if (ours) {
            return;
        }
    }

    /* Not connected */
    cm_watch_report_wifi_none(self);
    cm_watch_report_none(self);
}

static
void
cm_watch_services_reply(
    GObject* bus,
    GAsyncResult* result,
    gpointer user_data)
{
    CmWatchQuery* query = user_data;
    CmWatch* self = query->watch;
    GError* error = NULL;
    GVariant* reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(bus),
        result, &error);

    /* A cancelled query's reply can still come: only the current one counts */
    if (self) {
        self->query = NULL;
        if (reply) {
            GVariant* services = g_variant_get_child_value(reply, 0);

            cm_watch_services(self, services);
            g_variant_unref(services);
        } else {
            DBG("GetServices: %s", error->message);
        }
    }
    if (reply) {
        g_variant_unref(reply);
    } else {
        g_error_free(error);
    }
    g_object_unref(query->cancel);
    g_free(query);
}

static
void
cm_watch_cancel_query(
    CmWatch* self)
{
    CmWatchQuery* query = self->query;

    /* The reply still comes, and frees the query */
    if (query) {
        self->query = NULL;
        query->watch = NULL;
        g_cancellable_cancel(query->cancel);
    }
}

static
void
cm_watch_query(
    CmWatch* self)
{
    /* The newest answer wins, an older one is of no use */
    CmWatchQuery* query = g_new(CmWatchQuery, 1);

    cm_watch_cancel_query(self);
    query->watch = self;
    query->cancel = g_cancellable_new();
    self->query = query;
    g_dbus_connection_call(self->bus, self->owner, CM_MANAGER_PATH,
        CM_MANAGER_INTERFACE, "GetServices", NULL,
        G_VARIANT_TYPE("(a(oa{sv}))"), G_DBUS_CALL_FLAGS_NONE, -1,
        query->cancel, cm_watch_services_reply, query);
}

static
void
cm_watch_services_changed(
    GDBusConnection* bus,
    const char* sender,
    const char* path,
    const char* iface,
    const char* signal,
    GVariant* args,
    gpointer user_data)
{
    CmWatch* self = user_data;

    if (self->owner && !g_strcmp0(sender, self->owner)) {
        cm_watch_query(self);
    }
}

static
void
cm_watch_property_changed(
    GDBusConnection* bus,
    const char* sender,
    const char* path,
    const char* iface,
    const char* signal,
    GVariant* args,
    gpointer user_data)
{
    CmWatch* self = user_data;
    const char* name;
    GVariant* value;

    if (self->owner && !g_strcmp0(sender, self->owner) &&
        g_variant_is_of_type(args, G_VARIANT_TYPE("(sv)"))) {
        g_variant_get(args, "(&sv)", &name, &value);
        if (!g_strcmp0(name, "State") || !g_strcmp0(name, "IPv4") ||
            !g_strcmp0(name, "IPv6") ||
            !g_strcmp0(name, "Nameservers") ||
            !g_strcmp0(name, "Ethernet") || !g_strcmp0(name, "BSSID")) {
            cm_watch_query(self);
        } else if (!g_strcmp0(name, "Strength") && self->path &&
            !g_strcmp0(path, self->path) &&
            g_variant_is_of_type(value, G_VARIANT_TYPE_BYTE)) {
            /* Changes all the time, and it's all there is to know */
            const guint strength = g_variant_get_byte(value);

            if (strength != self->strength) {
                self->strength = strength;
                cm_watch_notify_wifi(self);
            }
        }
        g_variant_unref(value);
    }
}

static
void
cm_watch_appeared(
    GDBusConnection* bus,
    const char* name,
    const char* owner,
    gpointer user_data)
{
    CmWatch* self = user_data;

    DBG("%s is %s", name, owner);
    g_free(self->owner);
    self->owner = g_strdup(owner);
    cm_watch_query(self);
}

static
void
cm_watch_vanished(
    GDBusConnection* bus,
    const char* name,
    gpointer user_data)
{
    CmWatch* self = user_data;

    DBG("%s is not running", name);
    g_free(self->owner);
    self->owner = NULL;
    cm_watch_cancel_query(self);
    cm_watch_report_wifi_none(self);
    cm_watch_report_none(self);
}

CmWatch*
cm_watch_new(
    const char* ifname,
    CmWatchFunc func,
    CmWifiFunc wifi_func,
    void* user_data)
{
    GError* error = NULL;
    GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, &error);
    CmWatch* self;

    if (!bus) {
        DBG("no system bus: %s", error->message);
        g_error_free(error);
        return NULL;
    }

    self = g_new0(CmWatch, 1);
    self->bus = bus;
    self->ifname = g_strdup(ifname);
    self->func = func;
    self->wifi_func = wifi_func;
    self->user_data = user_data;

    /*
     * Any sender, as GLib before 2.80 doesn't follow the owner of a
     * well-known name; the handlers compare it with ConnMan's own.
     */
    self->services_changed = g_dbus_connection_signal_subscribe(bus, NULL,
        CM_MANAGER_INTERFACE, "ServicesChanged", CM_MANAGER_PATH, NULL,
        G_DBUS_SIGNAL_FLAGS_NONE, cm_watch_services_changed, self, NULL);
    self->property_changed = g_dbus_connection_signal_subscribe(bus, NULL,
        CM_SERVICE_INTERFACE, "PropertyChanged", NULL, NULL,
        G_DBUS_SIGNAL_FLAGS_NONE, cm_watch_property_changed, self, NULL);
    self->name_watch = g_bus_watch_name_on_connection(bus, CM_SERVICE,
        G_BUS_NAME_WATCHER_FLAGS_NONE, cm_watch_appeared, cm_watch_vanished,
        self, NULL);
    return self;
}

void
cm_watch_free(
    CmWatch* self)
{
    if (self) {
        /* None of these call back once they're gone */
        g_bus_unwatch_name(self->name_watch);
        g_dbus_connection_signal_unsubscribe(self->bus,
            self->services_changed);
        g_dbus_connection_signal_unsubscribe(self->bus,
            self->property_changed);
        cm_watch_cancel_query(self);
        g_object_unref(self->bus);
        g_free(self->ifname);
        g_free(self->owner);
        g_free(self->addr);
        g_free(self->gateway);
        g_free(self->addr6);
        g_free(self->gateway6);
        g_free(self->dns);
        g_free(self->path);
        g_free(self->ssid);
        g_free(self->bssid);
        g_free(self->mac);
        g_free(self);
    }
}

/*
 * Local Variables:
 * mode: C
 * c-basic-offset: 4
 * indent-tabs-mode: nil
 * End:
 */
