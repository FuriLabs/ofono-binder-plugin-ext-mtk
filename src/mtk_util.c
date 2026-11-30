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

#include "mtk_util.h"

#include <arpa/inet.h>
#include <string.h>

/* oFono keeps call ids in a 32-bit mask */
#define MTK_UTIL_MAX_CALL_ID (31)

/* +ECPI:<call_id>, <msg_type>, <is_ibt>, <is_tch>,
 *       <dir>, <call_mode>, <number>, <toa>, [<cause>] */
#define ECPI_CALL_ID   (0)
#define ECPI_MSG_TYPE  (1)
#define ECPI_CALL_MODE (5)
#define ECPI_NUMBER    (6)

static
gboolean
mtk_util_parse_uint(
    const char* str,
    guint64 max,
    guint* value)
{
    guint64 parsed;

    if (str && g_ascii_string_to_unsigned(str, 10, 0, max, &parsed, NULL)) {
        *value = (guint)parsed;
        return TRUE;
    }
    return FALSE;
}

gboolean
mtk_util_parse_call_info(
    char* const* data,
    MtkUtilCallInfo* info)
{
    if (data && g_strv_length((char**)data) > ECPI_NUMBER &&
        mtk_util_parse_uint(data[ECPI_CALL_ID], MTK_UTIL_MAX_CALL_ID,
            &info->call_id) && info->call_id &&
        mtk_util_parse_uint(data[ECPI_MSG_TYPE], G_MAXUINT,
            &info->msg_type) &&
        mtk_util_parse_uint(data[ECPI_CALL_MODE], G_MAXUINT,
            &info->call_mode)) {
        info->number = data[ECPI_NUMBER];
        return TRUE;
    }
    return FALSE;
}

char*
mtk_util_modem_path(
    const char* slot)
{
    /* imsSlotN over HIDL, slotN over AIDL */
    static const char* const prefixes[] = { "imsSlot", "slot" };
    guint i, index;

    for (i = 0; slot && i < G_N_ELEMENTS(prefixes); i++) {
        if (g_str_has_prefix(slot, prefixes[i]) &&
            mtk_util_parse_uint(slot + strlen(prefixes[i]), G_MAXINT,
                &index) && index) {
            return g_strdup_printf("/ril_%u", index - 1);
        }
    }
    return NULL;
}

char*
mtk_util_at_response_text(
    const void* data,
    gsize len)
{
    const char* text = data;

    /* D-Bus strings can't have NULs in them and must be valid UTF-8 */
    if (text && len) {
        const char* end = memchr(text, 0, len);

        return g_utf8_make_valid(text, end ? end - text : (gssize)len);
    }
    return g_strdup("");
}

gboolean
mtk_util_status_report_ref(
    const guint8* pdu,
    gsize len,
    guint* msg_ref)
{
    /* SMSC length and address, first octet, TP-MR */
    if (pdu && len) {
        const gsize first = (gsize)pdu[0] + 1;

        if (len > first + 1 && (pdu[first] & 0x03) == 0x02) {
            *msg_ref = pdu[first + 1];
            return TRUE;
        }
    }
    return FALSE;
}

gboolean
mtk_util_is_emergency_number(
    const char* number)
{
    static const char* const numbers[] = {
        "112", "911", "000", "08", "110", "118", "119", "999"
    };
    guint i;

    if (number) {
        for (i = 0; i < G_N_ELEMENTS(numbers); i++) {
            if (!strcmp(number, numbers[i])) {
                return TRUE;
            }
        }
    }
    return FALSE;
}

char*
mtk_util_dns_servers(
    GVariant* nameservers,
    guint32* count)
{
    GString* dns = g_string_new(NULL);
    guint32 n = 0;

    if (nameservers && g_variant_is_of_type(nameservers,
        G_VARIANT_TYPE_STRING_ARRAY)) {
        /* ConnMan's list, which has the IPv6 servers in it too */
        GVariantIter iter;
        const char* server;

        g_variant_iter_init(&iter, nameservers);
        while (g_variant_iter_next(&iter, "&s", &server)) {
            struct in_addr addr;

            if (inet_pton(AF_INET, server, &addr) == 1) {
                g_string_append_printf(dns, "%s%s", n ? "," : "", server);
                n++;
            }
        }
    } else if (nameservers && g_variant_is_of_type(nameservers,
        G_VARIANT_TYPE("au"))) {
        const gsize length = g_variant_n_children(nameservers);
        gsize i;

        for (i = 0; i < length; i++) {
            char ip[INET_ADDRSTRLEN];
            guint32 addr;

            g_variant_get_child(nameservers, i, "u", &addr);
            if (inet_ntop(AF_INET, &addr, ip, sizeof(ip))) {
                g_string_append_printf(dns, "%s%s", n ? "," : "", ip);
                n++;
            }
        }
    }
    *count = n;
    return g_string_free(dns, FALSE);
}

char*
mtk_util_quote_dns_servers(
    const char* servers)
{
    GString* quoted = g_string_new(NULL);
    char** list = g_strsplit(servers ? servers : "", ",", -1);
    char** ptr;

    for (ptr = list; *ptr; ptr++) {
        const char* server = g_strstrip(*ptr);

        if (*server) {
            g_string_append_printf(quoted, "%s\"%s\"", quoted->len ?
                "," : "", server);
        }
    }
    g_strfreev(list);
    if (!quoted->len) {
        g_string_append(quoted, "\"\"");
    }
    return g_string_free(quoted, FALSE);
}

guint32
mtk_util_ipv4_prefix_len(
    const char* netmask)
{
    struct in_addr addr;

    if (netmask && inet_pton(AF_INET, netmask, &addr) == 1) {
        const guint32 mask = ntohl(addr.s_addr);
        guint32 len = 0;

        while (len < 32 && (mask & (0x80000000u >> len))) {
            len++;
        }
        /* Anything after the first zero bit makes it no netmask */
        if (len == 32 || !(mask << len)) {
            return len;
        }
    }
    return 0;
}

/*
 * Local Variables:
 * mode: C
 * c-basic-offset: 4
 * indent-tabs-mode: nil
 * End:
 */
