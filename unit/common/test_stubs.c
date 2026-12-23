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

/* Stand-ins for what the tested sources get from oFono and the radio libs */

#include "test_radio_ext.h"
#include "binder_util.h"
#include "cm_dbus.h"
#include "nm_dbus.h"

#include <ofono/log.h>

#include <gbinder_writer.h>
#include <radio_client.h>
#include <radio_request.h>

#include <hybris/properties/properties.h>

#include <stdarg.h>
#include <string.h>

TestRequestState test_request;
const char* test_wifi_interface = "";
const char* test_wfc_enable = "";
int test_nm_initialized;
int test_nm_freed;
gboolean test_nm_found = TRUE;
int test_cm_created;
int test_cm_live;

static CmWatchFunc test_cm_func;
static CmWifiFunc test_cm_wifi_func;
static void* test_cm_data;

void
ofono_debug(
    const char* format,
    ...)
{
}

void
ofono_warn(
    const char* format,
    ...)
{
}

int
property_get(
    const char* key,
    char* value,
    const char* default_value)
{
    /* Like the real thing: the default when empty, at most PROP_VALUE_MAX */
    const char* set = !strcmp(key, "persist.vendor.mtk.wfc.enable") ?
        test_wfc_enable : test_wifi_interface;
    const char* str = set[0] ? set : default_value ? default_value : "";
    const size_t len = MIN(strlen(str), PROP_VALUE_MAX - 1);

    /* memcpy, because the sanitizers see through it */
    memcpy(value, str, len);
    value[len] = 0;
    return (int)len;
}

gboolean
nm_initialize(
    NMInfo* nm_info,
    const char* iface_name,
    void (*callback)(const char* ipv4_addr, guint32 ipv4_prefix_len,
        const char* ipv4_gateway, guint32 dns_count, const char* dns_servers,
        void* user_data),
    CmWifiFunc wifi_callback,
    void* user_data)
{
    test_nm_initialized++;
    if (test_nm_found) {
        test_cm_func = callback;
        test_cm_wifi_func = wifi_callback;
        test_cm_data = user_data;
    }
    return test_nm_found;
}

void
nm_info_free(
    NMInfo* nm_info)
{
    test_nm_freed++;
    test_cm_func = NULL;
    test_cm_wifi_func = NULL;
}

/* A watch is a copy of its interface name */
CmWatch*
cm_watch_new(
    const char* ifname,
    CmWatchFunc func,
    CmWifiFunc wifi_func,
    void* user_data)
{
    test_cm_created++;
    test_cm_live++;
    test_cm_func = func;
    test_cm_wifi_func = wifi_func;
    test_cm_data = user_data;
    return (CmWatch*)g_strdup(ifname);
}

void
cm_watch_free(
    CmWatch* watch)
{
    if (watch) {
        test_cm_live--;
        test_cm_func = NULL;
        test_cm_wifi_func = NULL;
        g_free(watch);
    }
}

void
test_cm_address(
    const char* addr)
{
    g_assert(test_cm_func);
    test_cm_func(addr, 24, "192.168.1.1", 1, "192.168.1.1", test_cm_data);
}

void
test_cm_wifi(
    const char* ssid,
    const char* bssid,
    guint strength)
{
    g_assert(test_cm_wifi_func);
    if (ssid) {
        CmWifi wifi;

        wifi.ssid = ssid;
        wifi.bssid = bssid;
        wifi.mtu = 1500;
        wifi.mac = "a2:37:5a:4d:cd:76";
        wifi.strength = strength;
        test_cm_wifi_func(&wifi, test_cm_data);
    } else {
        test_cm_wifi_func(NULL, test_cm_data);
    }
}

/*==========================================================================*
 * RadioClient and RadioRequest
 *==========================================================================*/

typedef struct test_radio_request {
    int refs;
    gboolean in_client;
    RadioRequestCompleteFunc complete;
    GDestroyNotify destroy;
    gpointer user_data;
} TestRadioRequest;

static TestRadioRequest* last_request;
static GSList* test_allocs;

RadioClient*
radio_client_ref(
    RadioClient* client)
{
    return client;
}

void
radio_client_unref(
    RadioClient* client)
{
}

RADIO_AIDL_INTERFACE
radio_client_aidl_interface(
    RadioClient* client)
{
    return test_request.aidl ? RADIO_VOICE_INTERFACE :
        RADIO_AIDL_INTERFACE_NONE;
}

RadioRequest*
radio_request_new(
    RadioClient* client,
    RADIO_REQ code,
    GBinderWriter* writer,
    RadioRequestCompleteFunc complete,
    GDestroyNotify destroy,
    void* user_data)
{
    TestRadioRequest* r = g_new0(TestRadioRequest, 1);

    r->refs = 1;
    r->complete = complete;
    r->destroy = destroy;
    r->user_data = user_data;
    test_request.code = code;
    test_request.live++;
    last_request = r;
    return (RadioRequest*)r;
}

void
radio_request_unref(
    RadioRequest* req)
{
    TestRadioRequest* r = (TestRadioRequest*)req;

    if (!--r->refs) {
        if (last_request == r) {
            last_request = NULL;
        }
        if (r->destroy) {
            r->destroy(r->user_data);
        }
        test_request.live--;
        g_free(r);

        /* What the writer allocated lives as long as the request */
        g_slist_free_full(test_allocs, g_free);
        test_allocs = NULL;
    }
}

gboolean
radio_request_submit(
    RadioRequest* req)
{
    TestRadioRequest* r = (TestRadioRequest*)req;

    if (test_request.fail_submit) {
        return FALSE;
    }
    r->refs++;
    r->in_client = TRUE;
    test_request.submitted = TRUE;
    return TRUE;
}

void
radio_request_cancel(
    RadioRequest* req)
{
    TestRadioRequest* r = (TestRadioRequest*)req;

    test_request.cancelled++;
    r->complete = NULL;
    if (r->in_client) {
        r->in_client = FALSE;
        radio_request_unref(req);
    }
}

void
test_request_complete(
    int tx_status,
    int error)
{
    TestRadioRequest* r = last_request;

    g_assert(r);
    g_assert(r->in_client);
    if (r->complete) {
        r->complete((RadioRequest*)r, tx_status, 0, error, NULL, r->user_data);
    }
    r->in_client = FALSE;
    radio_request_unref((RadioRequest*)r);
}

/*==========================================================================*
 * What the dial request writes, the contents don't matter here
 *==========================================================================*/

void*
gbinder_writer_malloc0(
    GBinderWriter* writer,
    gsize size)
{
    void* ptr = g_malloc0(size);

    test_allocs = g_slist_prepend(test_allocs, ptr);
    return ptr;
}

guint
gbinder_writer_append_buffer_object(
    GBinderWriter* writer,
    const void* buf,
    gsize len)
{
    return 0;
}

guint
gbinder_writer_append_buffer_object_with_parent(
    GBinderWriter* writer,
    const void* buf,
    gsize len,
    const GBinderParent* parent)
{
    return 0;
}

/* What AIDL requests write after the serial */
void
gbinder_writer_append_int32(
    GBinderWriter* writer,
    guint32 value)
{
    test_request.ints++;
    test_request.last_int = (gint32)value;
}

void
gbinder_writer_append_string16(
    GBinderWriter* writer,
    const char* str)
{
    g_strlcpy(test_request.last_string, str ? str : "(null)",
        sizeof(test_request.last_string));
}

gsize
gbinder_writer_bytes_written(
    GBinderWriter* writer)
{
    return 0;
}

void
gbinder_writer_overwrite_int32(
    GBinderWriter* writer,
    gsize offset,
    gint32 value)
{
}

void
binder_copy_hidl_string(
    GBinderWriter* writer,
    GBinderHidlString* dest,
    const char* src)
{
}

void
binder_append_hidl_string_with_parent(
    GBinderWriter* writer,
    const GBinderHidlString* str,
    guint32 index,
    guint32 offset)
{
}
