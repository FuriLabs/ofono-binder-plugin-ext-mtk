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
#include "mtk_radio_ext.h"
#include "mtk_radio_ext_types.h"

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

int
mtk_util_slot_index(
    const char* slot)
{
    /* imsSlotN over HIDL, slotN over AIDL */
    static const char* const prefixes[] = { "imsSlot", "slot" };
    guint i, index;

    for (i = 0; slot && i < G_N_ELEMENTS(prefixes); i++) {
        if (g_str_has_prefix(slot, prefixes[i]) &&
            mtk_util_parse_uint(slot + strlen(prefixes[i]), G_MAXINT,
                &index) && index) {
            return (int)(index - 1);
        }
    }
    return -1;
}

char*
mtk_util_modem_path(
    const char* slot)
{
    const int index = mtk_util_slot_index(slot);

    return (index >= 0) ? g_strdup_printf("/ril_%d", index) : NULL;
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
    gboolean ipv6,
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

            if (inet_pton(AF_INET, server, &addr) == 1 ||
                (ipv6 && mtk_util_ipv6_usable(server))) {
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

gboolean
mtk_util_ipv6_usable(
    const char* addr)
{
    struct in6_addr in6;

    return addr && inet_pton(AF_INET6, addr, &in6) == 1 &&
        !IN6_IS_ADDR_UNSPECIFIED(&in6) && !IN6_IS_ADDR_LOOPBACK(&in6) &&
        !IN6_IS_ADDR_MULTICAST(&in6) && !IN6_IS_ADDR_LINKLOCAL(&in6) &&
        !IN6_IS_ADDR_V4MAPPED(&in6) &&
        (in6.s6_addr[0] & 0xfe) != 0xfc; /* unique local, fc00::/7 */
}

/* 32 hex digits, as /proc/net/ipv6_route writes an address */
static
gboolean
mtk_util_ipv6_from_hex(
    const char* hex,
    struct in6_addr* in6)
{
    gsize i;

    if (strlen(hex) != 2 * sizeof(in6->s6_addr)) {
        return FALSE;
    }
    for (i = 0; i < sizeof(in6->s6_addr); i++) {
        const int hi = g_ascii_xdigit_value(hex[2 * i]);
        const int lo = g_ascii_xdigit_value(hex[2 * i + 1]);

        if (hi < 0 || lo < 0) {
            return FALSE;
        }
        in6->s6_addr[i] = (guint8)((hi << 4) | lo);
    }
    return TRUE;
}

char*
mtk_util_ipv6_default_gateway(
    const char* routes,
    const char* ifname)
{
    /* RTF_UP and RTF_GATEWAY of linux/route.h */
    const guint64 flags_gateway = 0x0001 | 0x0002;
    /* destination, its length, source, its length, next hop, metric,
     * reference count, use count, flags, interface */
    enum { DST, DST_LEN, SRC, SRC_LEN, NEXT_HOP, METRIC, REFCNT, USE,
        FLAGS, IFNAME, FIELDS };
    char** lines = g_strsplit(routes ? routes : "", "\n", -1);
    char** line;
    struct in6_addr best;
    guint64 best_metric = 0;
    gboolean found = FALSE;
    char* gateway = NULL;

    for (line = lines; ifname && *line; line++) {
        char** all = g_strsplit_set(*line, " \t", -1);
        const char* field[FIELDS];
        guint n = 0;
        char** ptr;

        /* The columns are padded with spaces */
        for (ptr = all; *ptr; ptr++) {
            if (**ptr) {
                if (n < FIELDS) {
                    field[n] = *ptr;
                }
                n++;
            }
        }
        if (n == FIELDS && !strcmp(field[IFNAME], ifname)) {
            struct in6_addr dst, next_hop;
            guint64 dst_len, metric, flags;

            if (mtk_util_ipv6_from_hex(field[DST], &dst) &&
                mtk_util_ipv6_from_hex(field[NEXT_HOP], &next_hop) &&
                g_ascii_string_to_unsigned(field[DST_LEN], 16, 0, 128,
                    &dst_len, NULL) &&
                g_ascii_string_to_unsigned(field[METRIC], 16, 0,
                    G_MAXUINT32, &metric, NULL) &&
                g_ascii_string_to_unsigned(field[FLAGS], 16, 0,
                    G_MAXUINT32, &flags, NULL) &&
                !dst_len && IN6_IS_ADDR_UNSPECIFIED(&dst) &&
                !IN6_IS_ADDR_UNSPECIFIED(&next_hop) &&
                (flags & flags_gateway) == flags_gateway &&
                (!found || metric < best_metric)) {
                best = next_hop;
                best_metric = metric;
                found = TRUE;
            }
        }
        g_strfreev(all);
    }
    g_strfreev(lines);
    if (found) {
        char str[INET6_ADDRSTRLEN];

        if (inet_ntop(AF_INET6, &best, str, sizeof(str))) {
            gateway = g_strdup(str);
        }
    }
    return gateway;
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

typedef struct mtk_util_country_parse {
    const char* mcc;
    char* country;      /* the <country> we're in */
    char* found;
} MtkUtilCountryParse;

static
const char*
mtk_util_attribute(
    const char** names,
    const char** values,
    const char* name)
{
    guint i;

    for (i = 0; names[i]; i++) {
        if (!strcmp(names[i], name)) {
            return values[i];
        }
    }
    return NULL;
}

static
void
mtk_util_country_start(
    GMarkupParseContext* context,
    const char* element,
    const char** names,
    const char** values,
    gpointer user_data,
    GError** error)
{
    MtkUtilCountryParse* parse = user_data;

    if (!strcmp(element, "country")) {
        const char* code = mtk_util_attribute(names, values, "code");

        g_free(parse->country);
        /* Two letters, or it's not a country */
        parse->country = (code && g_ascii_isalpha(code[0]) &&
            g_ascii_isalpha(code[1]) && !code[2]) ?
            g_ascii_strup(code, -1) : NULL;
    } else if (!strcmp(element, "network-id") && parse->country &&
        !g_strcmp0(mtk_util_attribute(names, values, "mcc"), parse->mcc)) {
        parse->found = g_strdup(parse->country);
        /* That's all we wanted, the rest needn't be read */
        g_set_error_literal(error, G_MARKUP_ERROR,
            G_MARKUP_ERROR_INVALID_CONTENT, "found");
    }
}

static
void
mtk_util_country_end(
    GMarkupParseContext* context,
    const char* element,
    gpointer user_data,
    GError** error)
{
    MtkUtilCountryParse* parse = user_data;

    if (!strcmp(element, "country")) {
        g_free(parse->country);
        parse->country = NULL;
    }
}

char*
mtk_util_country_for_mcc(
    const char* database,
    const char* mcc)
{
    static const GMarkupParser parser = {
        mtk_util_country_start, mtk_util_country_end, NULL, NULL, NULL
    };
    char* text = NULL;
    gsize len = 0;
    guint i;
    MtkUtilCountryParse parse;

    /* Three digits, or it's not one (a NUL is no digit) */
    if (!mcc) {
        return NULL;
    }
    for (i = 0; i < 3; i++) {
        if (!g_ascii_isdigit(mcc[i])) {
            return NULL;
        }
    }
    if (mcc[3]) {
        return NULL;
    }

    memset(&parse, 0, sizeof(parse));
    parse.mcc = mcc;
    if (database && g_file_get_contents(database, &text, &len, NULL) &&
        len <= G_MAXSSIZE) {
        GMarkupParseContext* context = g_markup_parse_context_new(&parser,
            0, &parse, NULL);

        g_markup_parse_context_parse(context, text, (gssize)len, NULL);
        g_markup_parse_context_free(context);
        g_free(parse.country);
    }
    g_free(text);
    return parse.found;
}

guint
mtk_util_wfc_preference(
    const char* name)
{
    if (!g_strcmp0(name, "wifi")) {
        return WFC_PREFERENCE_WIFI_PREFERRED;
    } else if (!g_strcmp0(name, "cellular")) {
        return WFC_PREFERENCE_CELLULAR_PREFERRED;
    } else if (!g_strcmp0(name, "wifi-only")) {
        return WFC_PREFERENCE_WIFI_ONLY;
    }
    return WFC_PREFERENCE_NONE;
}

guint32
mtk_util_wifi_enable_cause(
    gboolean wifi_on,
    gboolean wfc_in_apm)
{
    return WIFI_ENABLE_CAUSE_SEND_APM | WIFI_ENABLE_CAUSE_SEND_WIFI |
        (wifi_on ? WIFI_ENABLE_CAUSE_WIFI_ON : 0) |
        (wfc_in_apm ? (WIFI_ENABLE_CAUSE_APM_ON |
            WIFI_ENABLE_CAUSE_WFC_IN_APM) : 0);
}

gboolean
mtk_util_parse_econf(
    const char* conf_call_id,
    const char* op,
    const char* result,
    const char* joined_call_id,
    guint* conf_id,
    guint* call_id,
    gboolean* added)
{
    guint64 conf, call;

    /* op 0 adds, 1 removes; result 0 is success */
    if (g_strcmp0(result, "0") || (g_strcmp0(op, "0") && g_strcmp0(op, "1")) ||
        !conf_call_id || !joined_call_id ||
        !g_ascii_string_to_unsigned(conf_call_id, 10, 1, G_MAXUINT, &conf,
            NULL) ||
        !g_ascii_string_to_unsigned(joined_call_id, 10, 1, G_MAXUINT, &call,
            NULL)) {
        return FALSE;
    }
    *conf_id = (guint)conf;
    *call_id = (guint)call;
    *added = !strcmp(op, "0");
    return TRUE;
}

gboolean
mtk_util_conf_party_gone(
    const char* status)
{
    return status && (!g_ascii_strcasecmp(status, "disconnected") ||
        !g_ascii_strcasecmp(status, "connect-fail"));
}

/* The digits of a number or of a sip:/tel: URI's user part, 0 if none */
#define CONF_DIGITS_MAX 32
static
gsize
mtk_util_conf_digits(
    const char* s,
    char* out)
{
    static const char* schemes[] = { "sip:", "sips:", "tel:" };
    gsize n = 0;

    for (guint i = 0; i < G_N_ELEMENTS(schemes); i++) {
        const gsize len = strlen(schemes[i]);

        if (!g_ascii_strncasecmp(s, schemes[i], len)) {
            s += len;
            break;
        }
    }
    for (; *s && *s != '@' && *s != ';'; s++) {
        if (g_ascii_isdigit(*s)) {
            if (n == CONF_DIGITS_MAX) {
                return 0;
            }
            out[n++] = *s;
        } else if (!strchr("+-.() ", *s)) {
            /* A name, not a number */
            return 0;
        }
    }
    out[n] = 0;
    return n;
}

gboolean
mtk_util_conf_party_is(
    const char* user_addr,
    const char* number)
{
    char a[CONF_DIGITS_MAX + 1], b[CONF_DIGITS_MAX + 1];
    gsize alen, blen;

    if (!user_addr || !number) {
        return FALSE;
    }
    alen = mtk_util_conf_digits(user_addr, a);
    blen = mtk_util_conf_digits(number, b);
    if (!alen || !blen) {
        return FALSE;
    }
    if (alen == blen) {
        return !strcmp(a, b);
    }
    /* 0612345678 and +31612345678 */
    return alen >= 9 && blen >= 9 && !strcmp(a + alen - 9, b + blen - 9);
}

gboolean
mtk_util_conf_number_known(
    const char* number)
{
    char digits[CONF_DIGITS_MAX + 1];

    return number && mtk_util_conf_digits(number, digits) > 0;
}

MTK_IMS_BEARER
mtk_util_ims_bearer(
    int register_state,
    int capability)
{
    if (register_state != 1) {
        return MTK_IMS_BEARER_UNKNOWN;
    }
    return (capability & 0x10) ? MTK_IMS_BEARER_WIFI :
        MTK_IMS_BEARER_CELLULAR;
}

int
mtk_util_ims_capability_eireg(
    int capability,
    const gint32* info,
    gsize count)
{
    /* reg_state, reg_type, ext_info, dereg_cause, ims_retry, rat... */
    if (!info || count < 6 || info[0] != 1 || info[1] != 0) {
        return capability;
    }
    return mtk_util_ims_capability_wifi(capability, info[5] == 1);
}

int
mtk_util_ims_capability_wifi(
    int capability,
    gboolean wifi)
{
    return wifi ? (capability | 0x10) : (capability & ~0x10);
}

int
mtk_util_call_rat_wifi(
    int domain,
    int rat)
{
    /* domain: 0 CS, 1 IMS; rat: 1 LTE, 2 Wi-Fi */
    if (domain != 1) {
        return -1;
    }
    return (rat == 2) ? 1 : (rat == 1) ? 0 : -1;
}

int
mtk_util_wfc_pdn_wifi(
    const gint32* values,
    gsize count,
    int slot_index)
{
    /* state, simIdx: see mtk_util.h */
    if (!values || count < 2 || slot_index < 0 || values[1] != slot_index) {
        return -1;
    }
    return (values[0] == 1) ? 1 : (values[0] == 0 || values[0] == 2) ? 0 : -1;
}

void
mtk_util_ims_bearer_state_init(
    MtkUtilImsBearerState* state)
{
    state->reg_state = 0;
    state->capability = 0;
}

static
MTK_IMS_BEARER
mtk_util_ims_bearer_state(
    const MtkUtilImsBearerState* state)
{
    return mtk_util_ims_bearer(state->reg_state, state->capability);
}

MTK_IMS_BEARER
mtk_util_ims_bearer_registration(
    MtkUtilImsBearerState* state,
    int register_state,
    int capability)
{
    state->reg_state = register_state;
    state->capability = capability;
    return mtk_util_ims_bearer_state(state);
}

MTK_IMS_BEARER
mtk_util_ims_bearer_eireg(
    MtkUtilImsBearerState* state,
    const gint32* info,
    gsize count)
{
    state->capability = mtk_util_ims_capability_eireg(state->capability,
        info, count);
    return mtk_util_ims_bearer_state(state);
}

/*
 * A call over IMS says which bearer IMS is on, as +EIREG does, and is
 * the newer report when it comes. The Wi-Fi calling PDN coming up or
 * going down says the same, and is the only report of a handover where
 * the modem never sends +EIREG (MT6771T, HIDL 2.0, 28 Nov 2026).
 */
MTK_IMS_BEARER
mtk_util_ims_bearer_wifi(
    MtkUtilImsBearerState* state,
    int wifi)
{
    if (wifi >= 0) {
        state->capability = mtk_util_ims_capability_wifi(state->capability,
            wifi);
    }
    return mtk_util_ims_bearer_state(state);
}

/*
 * Local Variables:
 * mode: C
 * c-basic-offset: 4
 * indent-tabs-mode: nil
 * End:
 */
