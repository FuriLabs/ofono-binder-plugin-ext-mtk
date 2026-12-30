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

#ifndef MTK_UTIL_H
#define MTK_UTIL_H

#include <glib.h>

/* Decoded callInfoIndication (+ECPI). number points into the input. */
typedef struct mtk_util_call_info {
    guint call_id;
    guint msg_type;
    guint call_mode;
    const char* number;
} MtkUtilCallInfo;

/*
 * FALSE unless data has the number and the call id, message type and
 * call mode are numbers, the call id one that oFono can keep.
 */
gboolean
mtk_util_parse_call_info(
    char* const* data,
    MtkUtilCallInfo* info)
    G_GNUC_INTERNAL;

/*
 * Modem path for "imsSlotN" (HIDL) or "slotN" (AIDL), NULL if slot isn't
 * one of them. Free with g_free.
 */
char*
mtk_util_modem_path(
    const char* slot)
    G_GNUC_INTERNAL;

/* Modem output as valid UTF-8, up to the first NUL. Free with g_free. */
char*
mtk_util_at_response_text(
    const void* data,
    gsize len)
    G_GNUC_INTERNAL;

/*
 * TP-MR of an SMS-STATUS-REPORT PDU that starts with the SMSC address.
 * FALSE if pdu isn't a complete status report.
 */
gboolean
mtk_util_status_report_ref(
    const guint8* pdu,
    gsize len,
    guint* msg_ref)
    G_GNUC_INTERNAL;

/*
 * Emergency numbers per 3GPP TS 22.101 10.1.1: 112 and 911 always, the
 * rest only without a SIM. We can't tell, so all of them.
 */
gboolean
mtk_util_is_emergency_number(
    const char* number)
    G_GNUC_INTERNAL;

/*
 * IPv4 addresses joined by "," (no space), from an "au" (NetworkManager)
 * or "as" (ConnMan, IPv6 skipped) variant. Free with g_free.
 */
char*
mtk_util_dns_servers(
    GVariant* nameservers,
    guint32* count)
    G_GNUC_INTERNAL;

/*
 * Comma separated list for setWifiIpAddress, each address in double
 * quotes (the RIL strips the first and last character), "\"\"" for
 * none. Free with g_free.
 */
char*
mtk_util_quote_dns_servers(
    const char* servers)
    G_GNUC_INTERNAL;

/*
 * ISO 3166 alpha-2 country (upper case) of a mobile country code, from
 * mobile-broadband-provider-info. NULL if unknown. Free with g_free.
 */
char*
mtk_util_country_for_mcc(
    const char* database,
    const char* mcc)
    G_GNUC_INTERNAL;

/*
 * The Wi-Fi calling preference by its name in the slot's configuration:
 * "wifi", "cellular" or "wifi-only". WFC_PREFERENCE_NONE for anything else.
 */
guint
mtk_util_wfc_preference(
    const char* name)
    G_GNUC_INTERNAL;

/*
 * The cause of setWifiEnabled, as MediaTek's WifiPdnHandler builds it when
 * it syncs airplane mode: SEND_APM and SEND_WIFI always, WIFI_ON when
 * Wi-Fi is on, APM_ON and WFC_IN_APM both when Wi-Fi calling is to go on
 * with the radio off.
 */
guint32
mtk_util_wifi_enable_cause(
    gboolean wifi_on,
    gboolean wfc_in_apm)
    G_GNUC_INTERNAL;

/* The prefix length of a dotted IPv4 netmask, 0 if it is not one */
guint32
mtk_util_ipv4_prefix_len(
    const char* netmask)
    G_GNUC_INTERNAL;

/*
 * A successful +ECONF (econfResultIndication) that added a call to the
 * conference, or removed one from it. FALSE for anything else.
 */
gboolean
mtk_util_parse_econf(
    const char* conf_call_id,
    const char* op,
    const char* result,
    const char* joined_call_id,
    guint* conf_id,
    guint* call_id,
    gboolean* added)
    G_GNUC_INTERNAL;

/*
 * Whether a party with this imsConferenceInfoIndication status has left
 * the conference ("disconnected", or "connect-fail" for one that never
 * got in). MediaTek's ImsService counts the others as still in it.
 */
gboolean
mtk_util_conf_party_gone(
    const char* status)
    G_GNUC_INTERNAL;

/*
 * Whether a conference party's user_addr ("+31612345678", or a sip: or
 * tel: URI) is the call with this number. Only the digits count, and a
 * national number matches its international form by the last 9 digits.
 * A SIP user name that isn't a number matches nothing.
 */
gboolean
mtk_util_conf_party_is(
    const char* user_addr,
    const char* number)
    G_GNUC_INTERNAL;

/* Whether a call's number has digits a conference list could name */
gboolean
mtk_util_conf_number_known(
    const char* number)
    G_GNUC_INTERNAL;

#endif /* MTK_UTIL_H */

/*
 * Local Variables:
 * mode: C
 * c-basic-offset: 4
 * indent-tabs-mode: nil
 * End:
 */
