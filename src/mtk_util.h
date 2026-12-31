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
 * The 0-based index of "imsSlotN" (HIDL) or "slotN" (AIDL), -1 if slot
 * isn't one of them.
 */
int
mtk_util_slot_index(
    const char* slot)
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
 * Addresses joined by "," (no space), from an "au" (NetworkManager, IPv4
 * only) or "as" (ConnMan) variant. ConnMan's list has the IPv6 servers in
 * it too, which are left out unless ipv6 is set. Free with g_free.
 */
char*
mtk_util_dns_servers(
    GVariant* nameservers,
    gboolean ipv6,
    guint32* count)
    G_GNUC_INTERNAL;

/*
 * Whether the modem is to be told of this IPv6 address of the Wi-Fi
 * interface: MediaTek's WifiPdnHandler passes on neither link-local nor
 * unique local (fc00::/7) addresses, and nothing that isn't an address
 * of a host at all.
 */
gboolean
mtk_util_ipv6_usable(
    const char* addr)
    G_GNUC_INTERNAL;

/*
 * The IPv6 gateway of ifname: the next hop of its default route in
 * routes, which is the text of /proc/net/ipv6_route, that of the lowest
 * metric if there are several. NULL if there is none. Free with g_free.
 */
char*
mtk_util_ipv6_default_gateway(
    const char* routes,
    const char* ifname)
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

/* Which access network IMS is registered over */
typedef enum mtk_ims_bearer {
    MTK_IMS_BEARER_UNKNOWN,
    MTK_IMS_BEARER_CELLULAR,
    MTK_IMS_BEARER_WIFI
} MTK_IMS_BEARER;

/*
 * The IMS bearer: unknown when not registered, else Wi-Fi with bit 0x10
 * of the imsRegistrationInfo capability and cellular without. The RIL
 * adds the bit, as the modem's +CIREG has no such bit, and MediaTek's
 * ImsService takes it the same way: with it set IMS is on WLAN, without
 * on LTE (where the modem sets IMS up itself). Since the RIL sends
 * imsRegistrationInfo only when IMS (re)registers and on AT+CIREG=2, the
 * reports below set or clear the bit in between: see
 * MtkUtilImsBearerState.
 */
MTK_IMS_BEARER
mtk_util_ims_bearer(
    int register_state,
    int capability)
    G_GNUC_INTERNAL;

/*
 * The capability with bit 0x10 brought up to date by a +EIREG that
 * reports a normal registration: set on Wi-Fi, cleared otherwise. The
 * RIL sends imsRegistrationInfo only when IMS (re)registers, not on a
 * handover between LTE and Wi-Fi that keeps the registration, so its
 * 0x10 can be older than the +EIREG. Any other +EIREG leaves it as is.
 */
int
mtk_util_ims_capability_eireg(
    int capability,
    const gint32* info,
    gsize count)
    G_GNUC_INTERNAL;

/*
 * What a callRatIndication says about the IMS bearer: 1 for a call over
 * IMS on Wi-Fi, 0 for one over IMS on LTE, -1 when it says nothing about
 * it (a circuit-switched call, an unknown domain or RAT). A call goes
 * over the bearer IMS is registered on, and after an oFono restart this
 * comes before the next +EIREG does.
 */
int
mtk_util_call_rat_wifi(
    int domain,
    int rat)
    G_GNUC_INTERNAL;

/*
 * What an MWI onWfcPdnStateChanged says about the IMS bearer of the slot
 * with this 0-based index: 1 when its Wi-Fi calling PDN is up, 0 when it
 * is down, -1 when it says nothing about it (another SIM, too short, or
 * an unknown state). The ints are { state, simIdx }, as MediaTek's
 * WfcHandler reads them, and IWlanNetworkService has state 1 for
 * registered on IWLAN, 2 for searching and anything else for not
 * registered. Some modems never send +EIREG, and this is all that tells
 * Wi-Fi from LTE there (MT6771T, HIDL 2.0, 28 Nov 2026).
 */
int
mtk_util_wfc_pdn_wifi(
    const gint32* values,
    gsize count,
    int slot_index)
    G_GNUC_INTERNAL;

/* The capability with bit 0x10 set (wifi) or cleared (not) */
int
mtk_util_ims_capability_wifi(
    int capability,
    gboolean wifi)
    G_GNUC_INTERNAL;

/*
 * What tells the IMS bearer, from the reports above as they come. Each
 * function takes one report and returns the bearer after it. The newest
 * report wins, as in MediaTek's ImsService: imsRegistrationInfo brings
 * the RIL's bit, and +EIREG, a call RAT or a Wi-Fi PDN report set or
 * clear it until the next one.
 */
typedef struct mtk_util_ims_bearer_state {
    int reg_state; /* the last imsRegistrationInfo */
    int capability; /* its capability, 0x10 as the last report left it */
} MtkUtilImsBearerState;

void
mtk_util_ims_bearer_state_init(
    MtkUtilImsBearerState* state)
    G_GNUC_INTERNAL;

/* imsRegistrationInfo */
MTK_IMS_BEARER
mtk_util_ims_bearer_registration(
    MtkUtilImsBearerState* state,
    int register_state,
    int capability)
    G_GNUC_INTERNAL;

/* +EIREG (imsRegInfoInd) */
MTK_IMS_BEARER
mtk_util_ims_bearer_eireg(
    MtkUtilImsBearerState* state,
    const gint32* info,
    gsize count)
    G_GNUC_INTERNAL;

/*
 * A call RAT or Wi-Fi PDN report, as mtk_util_call_rat_wifi() or
 * mtk_util_wfc_pdn_wifi() reads it: -1 changes nothing.
 */
MTK_IMS_BEARER
mtk_util_ims_bearer_wifi(
    MtkUtilImsBearerState* state,
    int wifi)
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
