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

#include "mtk_util.h"
#include "mtk_radio_ext.h"
#include "mtk_radio_ext_types.h"

#include <glib/gstdio.h>

#include <arpa/inet.h>
#include <string.h>
#include <unistd.h>

static
void
test_call_info_ok(void)
{
    char* data[] = { "1", "133", "0", "0", "1", "20", "+31612", "145", NULL };
    MtkUtilCallInfo info;

    g_assert(mtk_util_parse_call_info(data, &info));
    g_assert_cmpuint(info.call_id, == ,1);
    g_assert_cmpuint(info.msg_type, == ,133);
    g_assert_cmpuint(info.call_mode, == ,20);
    g_assert(info.number == data[6]);
}

static
void
test_call_info_short(void)
{
    /* Six entries: the number would be the terminating NULL */
    char* data[] = { "1", "133", "0", "0", "1", "20", NULL };
    MtkUtilCallInfo info;

    g_assert(!mtk_util_parse_call_info(NULL, &info));
    g_assert(!mtk_util_parse_call_info(data, &info));
}

static
void
test_call_info_bad_id(void)
{
    static const char* const bad[] = { "0", "32", "-1", "", "x", "1x",
        "99999999999999999999" };
    guint i;

    for (i = 0; i < G_N_ELEMENTS(bad); i++) {
        char* data[] = { (char*)bad[i], "0", "0", "0", "0", "0", "1", NULL };
        MtkUtilCallInfo info;

        g_assert(!mtk_util_parse_call_info(data, &info));
    }
}

static
void
test_call_info_max_id(void)
{
    char* data[] = { "31", "0", "0", "0", "0", "0", "", NULL };
    MtkUtilCallInfo info;

    g_assert(mtk_util_parse_call_info(data, &info));
    g_assert_cmpuint(info.call_id, == ,31);
}

static
void
test_modem_path(void)
{
    char* path = mtk_util_modem_path("imsSlot1");

    g_assert_cmpstr(path, == ,"/ril_0");
    g_free(path);
    path = mtk_util_modem_path("imsSlot12");
    g_assert_cmpstr(path, == ,"/ril_11");
    g_free(path);

    g_assert(!mtk_util_modem_path(NULL));
    g_assert(!mtk_util_modem_path("imsSlot"));
    g_assert(!mtk_util_modem_path("imsSlot0"));
    g_assert(!mtk_util_modem_path("imsSlotx"));

    /* AIDL names its slots slotN */
    path = mtk_util_modem_path("slot2");
    g_assert_cmpstr(path, == ,"/ril_1");
    g_free(path);
    g_assert(!mtk_util_modem_path("slot0"));
    g_assert(!mtk_util_modem_path("slot"));
    g_assert(!mtk_util_modem_path("Slot1"));
    g_assert(!mtk_util_modem_path("slot1x"));

    g_assert_cmpint(mtk_util_slot_index("imsSlot1"), == ,0);
    g_assert_cmpint(mtk_util_slot_index("imsSlot12"), == ,11);
    g_assert_cmpint(mtk_util_slot_index("slot2"), == ,1);
    g_assert_cmpint(mtk_util_slot_index(NULL), == ,-1);
    g_assert_cmpint(mtk_util_slot_index("imsSlot0"), == ,-1);
    g_assert_cmpint(mtk_util_slot_index("slot"), == ,-1);
    g_assert_cmpint(mtk_util_slot_index("imsAospSlot1"), == ,-1);
}

static
void
test_at_text(void)
{
    static const char invalid[] = { 'O', 'K', (char)0xff, '!' };
    static const char with_nul[] = { 'O', 'K', 0, 'X' };
    char* text = mtk_util_at_response_text("OK", 2);

    g_assert_cmpstr(text, == ,"OK");
    g_free(text);

    text = mtk_util_at_response_text(with_nul, sizeof(with_nul));
    g_assert_cmpstr(text, == ,"OK");
    g_free(text);

    text = mtk_util_at_response_text(invalid, sizeof(invalid));
    g_assert(g_utf8_validate(text, -1, NULL));
    g_assert(g_str_has_prefix(text, "OK"));
    g_assert(g_str_has_suffix(text, "!"));
    g_free(text);

    text = mtk_util_at_response_text(NULL, 0);
    g_assert_cmpstr(text, == ,"");
    g_free(text);
}

static
void
test_dns(void)
{
    const guint32 addrs[] = { inet_addr("8.8.8.8"), inet_addr("1.1.1.1") };
    GVariant* v = g_variant_ref_sink(g_variant_new_fixed_array(
        G_VARIANT_TYPE_UINT32, addrs, G_N_ELEMENTS(addrs), sizeof(addrs[0])));
    GVariant* wrong = g_variant_ref_sink(g_variant_new_string("x"));
    guint32 count = 0;
    char* dns = mtk_util_dns_servers(v, &count);

    g_assert_cmpstr(dns, == ,"8.8.8.8,1.1.1.1");
    g_assert_cmpuint(count, == ,2);
    g_free(dns);

    dns = mtk_util_dns_servers(wrong, &count);
    g_assert_cmpstr(dns, == ,"");
    g_assert_cmpuint(count, == ,0);
    g_free(dns);

    dns = mtk_util_dns_servers(NULL, &count);
    g_assert_cmpstr(dns, == ,"");
    g_free(dns);

    g_variant_unref(v);
    g_variant_unref(wrong);
}

static
void
test_quote_dns(void)
{
    static const struct {
        const char* in;
        const char* out;
    } tests[] = {
        { "192.168.1.1", "\"192.168.1.1\"" },
        { "192.168.1.1,9.9.9.9", "\"192.168.1.1\",\"9.9.9.9\"" },
        { " 8.8.8.8 ,, 1.1.1.1,", "\"8.8.8.8\",\"1.1.1.1\"" },
        { "", "\"\"" },
        { ",", "\"\"" },
        { NULL, "\"\"" }
    };
    guint i;

    for (i = 0; i < G_N_ELEMENTS(tests); i++) {
        char* quoted = mtk_util_quote_dns_servers(tests[i].in);

        g_assert_cmpstr(quoted, == ,tests[i].out);
        g_free(quoted);
    }
}

static
void
test_dns_connman(void)
{
    /* ConnMan's strings, IPv6 and all; the modem takes IPv4 */
    static const char* servers[] = { "192.168.1.1", "fd00::1", "9.9.9.9",
        "not an address" };
    GVariant* v = g_variant_ref_sink(g_variant_new_strv(servers,
        G_N_ELEMENTS(servers)));
    GVariant* none = g_variant_ref_sink(g_variant_new_strv(servers + 1, 1));
    guint32 count = 0;
    char* dns = mtk_util_dns_servers(v, &count);

    g_assert_cmpstr(dns, == ,"192.168.1.1,9.9.9.9");
    g_assert_cmpuint(count, == ,2);
    g_free(dns);

    count = 7;
    dns = mtk_util_dns_servers(none, &count);
    g_assert_cmpstr(dns, == ,"");
    g_assert_cmpuint(count, == ,0);
    g_free(dns);

    g_variant_unref(v);
    g_variant_unref(none);
}

static
void
test_prefix_len(void)
{
    g_assert_cmpuint(mtk_util_ipv4_prefix_len("255.255.255.0"), == ,24);
    g_assert_cmpuint(mtk_util_ipv4_prefix_len("255.255.240.0"), == ,20);
    g_assert_cmpuint(mtk_util_ipv4_prefix_len("255.255.255.255"), == ,32);
    g_assert_cmpuint(mtk_util_ipv4_prefix_len("128.0.0.0"), == ,1);
    g_assert_cmpuint(mtk_util_ipv4_prefix_len("0.0.0.0"), == ,0);

    /* Not netmasks */
    g_assert_cmpuint(mtk_util_ipv4_prefix_len("255.0.255.0"), == ,0);
    g_assert_cmpuint(mtk_util_ipv4_prefix_len("255.255.255.1"), == ,0);
    g_assert_cmpuint(mtk_util_ipv4_prefix_len("24"), == ,0);
    g_assert_cmpuint(mtk_util_ipv4_prefix_len(""), == ,0);
    g_assert_cmpuint(mtk_util_ipv4_prefix_len(NULL), == ,0);
}

/*
 * setWifiEnabled's cause, against MediaTek's generateWifiEnableCause:
 * 16 SEND_APM, 8 APM_ON, 4 SEND_WIFI, 2 WIFI_ON, 1 WFC_IN_APM
 */
static
void
test_wifi_enable_cause(void)
{
    /* Airplane mode with Wi-Fi calling, Wi-Fi on and off */
    g_assert_cmpuint(mtk_util_wifi_enable_cause(TRUE, TRUE), == ,31);
    g_assert_cmpuint(mtk_util_wifi_enable_cause(FALSE, TRUE), == ,29);
    /* Online, or no Wi-Fi calling in airplane mode */
    g_assert_cmpuint(mtk_util_wifi_enable_cause(TRUE, FALSE), == ,22);
    g_assert_cmpuint(mtk_util_wifi_enable_cause(FALSE, FALSE), == ,20);
}

static
void
test_status_report_ref(void)
{
    static const guint8 report[] = { 2, 0x91, 0x13, 0x06, 0x2a };
    static const guint8 no_smsc[] = { 0, 0x02, 0xff };
    static const guint8 deliver[] = { 0, 0x04, 0x2a };
    static const guint8 cut_off[] = { 2, 0x91, 0x13, 0x06 };
    static const guint8 only_smsc[] = { 2, 0x91, 0x13 };
    guint ref = 0;

    g_assert(mtk_util_status_report_ref(report, sizeof(report), &ref));
    g_assert_cmpuint(ref, == ,0x2a);
    g_assert(mtk_util_status_report_ref(no_smsc, sizeof(no_smsc), &ref));
    g_assert_cmpuint(ref, == ,0xff);

    ref = 7;
    g_assert(!mtk_util_status_report_ref(deliver, sizeof(deliver), &ref));
    g_assert(!mtk_util_status_report_ref(cut_off, sizeof(cut_off), &ref));
    g_assert(!mtk_util_status_report_ref(only_smsc, sizeof(only_smsc), &ref));
    g_assert(!mtk_util_status_report_ref(report, 0, &ref));
    g_assert(!mtk_util_status_report_ref(NULL, 5, &ref));
    g_assert_cmpuint(ref, == ,7);
}

static
void
test_emergency_number(void)
{
    g_assert(mtk_util_is_emergency_number("112"));
    g_assert(mtk_util_is_emergency_number("911"));
    g_assert(mtk_util_is_emergency_number("08"));
    g_assert(!mtk_util_is_emergency_number("1120"));
    g_assert(!mtk_util_is_emergency_number("+31112"));
    g_assert(!mtk_util_is_emergency_number("11"));
    g_assert(!mtk_util_is_emergency_number(""));
    g_assert(!mtk_util_is_emergency_number(NULL));
}

/* Laid out like the real thing, DOCTYPE and comments and all */
static const char test_mbpi[] =
    "<?xml version=\"1.0\"?>\n"
    "<!-- -*- Mode: XML -*- -->\n"
    "<!DOCTYPE serviceproviders SYSTEM \"serviceproviders.2.dtd\">\n"
    "<serviceproviders format=\"2.0\">\n"
    "<!-- Germany -->\n"
    "<country code=\"de\">\n"
    "\t<provider><name>D1</name><gsm>\n"
    "\t\t<network-id mcc=\"262\" mnc=\"01\"/>\n"
    "\t\t<apn value=\"internet.t-mobile\"><usage type=\"internet\"/></apn>\n"
    "\t</gsm></provider>\n"
    "</country>\n"
    "<!-- Netherlands -->\n"
    "<country code=\"nl\">\n"
    "\t<provider><name>Example</name><gsm>\n"
    "\t\t<network-id mcc=\"204\" mnc=\"16\"/>\n"
    "\t\t<network-id mcc=\"204\" mnc=\"20\"/>\n"
    "\t</gsm></provider>\n"
    "</country>\n"
    "<network-id mcc=\"901\" mnc=\"01\"/>\n"
    "<!-- Not a country code -->\n"
    "<country code=\"xyz\">\n"
    "\t<provider><gsm><network-id mcc=\"999\" mnc=\"01\"/></gsm>"
    "</provider>\n"
    "</country>\n"
    "</serviceproviders>\n";

static
char*
write_mbpi(
    const char* text,
    gssize len)
{
    GError* error = NULL;
    char* path = NULL;
    const int fd = g_file_open_tmp("unit_util_mbpi_XXXXXX.xml", &path,
        &error);

    g_assert_no_error(error);
    g_assert_cmpint(fd, >= ,0);
    close(fd);
    g_assert(g_file_set_contents(path, text, len, &error));
    g_assert_no_error(error);
    return path;
}

static
void
assert_country(
    const char* database,
    const char* mcc,
    const char* expected)
{
    char* country = mtk_util_country_for_mcc(database, mcc);

    g_assert_cmpstr(country, == ,expected);
    g_free(country);
}

static
void
test_country(void)
{
    char* path = write_mbpi(test_mbpi, -1);
    const char* cut;

    /* In upper case, from wherever the network is listed */
    assert_country(path, "204", "NL");
    assert_country(path, "262", "DE");

    /* Not listed, not under a country, under no proper one */
    assert_country(path, "310", NULL);
    assert_country(path, "901", NULL);
    assert_country(path, "999", NULL);

    /* Not an MCC */
    assert_country(path, NULL, NULL);
    assert_country(path, "", NULL);
    assert_country(path, "20", NULL);
    assert_country(path, "2041", NULL);
    assert_country(path, "2a4", NULL);

    /* No database */
    assert_country(NULL, "204", NULL);
    assert_country("/nonexistent/serviceproviders.xml", "204", NULL);
    g_unlink(path);
    g_free(path);

    /* Cut off inside the Netherlands: found, and nothing after it */
    cut = strstr(test_mbpi, "mcc=\"204\" mnc=\"20\"");
    g_assert(cut);
    path = write_mbpi(test_mbpi, cut - test_mbpi);
    assert_country(path, "204", "NL");
    assert_country(path, "999", NULL);
    g_unlink(path);
    g_free(path);
}

static
void
test_wfc_preference(void)
{
    g_assert_cmpuint(mtk_util_wfc_preference("wifi"), == ,
        WFC_PREFERENCE_WIFI_PREFERRED);
    g_assert_cmpuint(mtk_util_wfc_preference("cellular"), == ,
        WFC_PREFERENCE_CELLULAR_PREFERRED);
    g_assert_cmpuint(mtk_util_wfc_preference("wifi-only"), == ,
        WFC_PREFERENCE_WIFI_ONLY);
    g_assert_cmpuint(mtk_util_wfc_preference(NULL), == ,WFC_PREFERENCE_NONE);
    g_assert_cmpuint(mtk_util_wfc_preference(""), == ,WFC_PREFERENCE_NONE);
    g_assert_cmpuint(mtk_util_wfc_preference("WiFi"), == ,
        WFC_PREFERENCE_NONE);
}

static
void
test_ims_bearer(void)
{
    static const gint32 wifi[] = { 1, 0, 5, 0, 0, 1, 0 };
    static const gint32 lte[] = { 1, 0, 5, 0, 0, 0, 0 };
    static const gint32 nr[] = { 1, 0, 5, 0, 0, 5, 0 };
    static const gint32 sos[] = { 1, 1, 5, 0, 0, 1, 0 };
    static const gint32 dereg[] = { 0, 0, 0, 0, 0, 1, 0 };

    g_assert_cmpint(mtk_util_ims_bearer(0, 0x11), == ,MTK_IMS_BEARER_UNKNOWN);
    g_assert_cmpint(mtk_util_ims_bearer(2, 0x10), == ,MTK_IMS_BEARER_UNKNOWN);
    g_assert_cmpint(mtk_util_ims_bearer(1, 0x01), == ,MTK_IMS_BEARER_CELLULAR);
    g_assert_cmpint(mtk_util_ims_bearer(1, 0x11), == ,MTK_IMS_BEARER_WIFI);
    g_assert_cmpint(mtk_util_ims_bearer(1, 0x10), == ,MTK_IMS_BEARER_WIFI);
    /* MT6835 (AIDL): 21 on Wi-Fi, 5 on LTE, also as answers to
     * AT+CIREG=2 right after an oFono restart */
    g_assert_cmpint(mtk_util_ims_bearer(1, 21), == ,MTK_IMS_BEARER_WIFI);
    g_assert_cmpint(mtk_util_ims_bearer(1, 5), == ,MTK_IMS_BEARER_CELLULAR);

    /* MT6877: registered on LTE (5), then moved to Wi-Fi without a new
     * imsRegistrationInfo, and back */
    g_assert_cmpint(mtk_util_ims_capability_eireg(0x05, wifi,
        G_N_ELEMENTS(wifi)), == ,0x15);
    g_assert_cmpint(mtk_util_ims_bearer(1, mtk_util_ims_capability_eireg(
        0x05, wifi, G_N_ELEMENTS(wifi))), == ,MTK_IMS_BEARER_WIFI);
    g_assert_cmpint(mtk_util_ims_capability_eireg(0x15, lte,
        G_N_ELEMENTS(lte)), == ,0x05);
    g_assert_cmpint(mtk_util_ims_capability_eireg(0x15, nr,
        G_N_ELEMENTS(nr)), == ,0x05);
    /* Not a normal registration, or too short: left alone */
    g_assert_cmpint(mtk_util_ims_capability_eireg(0x05, sos,
        G_N_ELEMENTS(sos)), == ,0x05);
    g_assert_cmpint(mtk_util_ims_capability_eireg(0x15, dereg,
        G_N_ELEMENTS(dereg)), == ,0x15);
    g_assert_cmpint(mtk_util_ims_capability_eireg(0x05, wifi, 5), == ,0x05);
    g_assert_cmpint(mtk_util_ims_capability_eireg(0x05, NULL, 7), == ,0x05);

    /* callRatIndication: IMS on Wi-Fi, IMS on LTE, and nothing to say */
    g_assert_cmpint(mtk_util_call_rat_wifi(1, 2), == ,1);
    g_assert_cmpint(mtk_util_call_rat_wifi(1, 1), == ,0);
    g_assert_cmpint(mtk_util_call_rat_wifi(0, 2), == ,-1);
    g_assert_cmpint(mtk_util_call_rat_wifi(0, 1), == ,-1);
    g_assert_cmpint(mtk_util_call_rat_wifi(1, 0), == ,-1);
    g_assert_cmpint(mtk_util_call_rat_wifi(1, 3), == ,-1);
    g_assert_cmpint(mtk_util_call_rat_wifi(2, 2), == ,-1);
    /* A call over Wi-Fi, then one over LTE */
    g_assert_cmpint(mtk_util_ims_bearer(1, mtk_util_ims_capability_wifi(5,
        mtk_util_call_rat_wifi(1, 2) == 1)), == ,MTK_IMS_BEARER_WIFI);
    g_assert_cmpint(mtk_util_ims_bearer(1, mtk_util_ims_capability_wifi(21,
        mtk_util_call_rat_wifi(1, 1) == 1)), == ,MTK_IMS_BEARER_CELLULAR);
    g_assert_cmpint(mtk_util_ims_capability_wifi(0x05, TRUE), == ,0x15);
    g_assert_cmpint(mtk_util_ims_capability_wifi(0x15, FALSE), == ,0x05);
    g_assert_cmpint(mtk_util_ims_capability_wifi(0x15, TRUE), == ,0x15);
}

static
void
test_wfc_pdn_wifi(void)
{
    /* { state, simIdx }, as an MT6771T sent them */
    static const gint32 up0[] = { 1, 0 };
    static const gint32 up1[] = { 1, 1 };
    static const gint32 down0[] = { 0, 0 };
    static const gint32 searching0[] = { 2, 0 };
    static const gint32 unknown0[] = { 255, 0 };
    static const gint32 neg0[] = { -1, 0 };
    static const gint32 extra0[] = { 1, 0, 7 };
    static const gint32 up_none[] = { 1, -1 };

    g_assert_cmpint(mtk_util_wfc_pdn_wifi(up0, 2, 0), == ,1);
    g_assert_cmpint(mtk_util_wfc_pdn_wifi(up1, 2, 1), == ,1);
    g_assert_cmpint(mtk_util_wfc_pdn_wifi(down0, 2, 0), == ,0);
    g_assert_cmpint(mtk_util_wfc_pdn_wifi(searching0, 2, 0), == ,0);
    g_assert_cmpint(mtk_util_wfc_pdn_wifi(extra0, 3, 0), == ,1);
    /* Another SIM's PDN says nothing about this one */
    g_assert_cmpint(mtk_util_wfc_pdn_wifi(up1, 2, 0), == ,-1);
    g_assert_cmpint(mtk_util_wfc_pdn_wifi(up0, 2, 1), == ,-1);
    g_assert_cmpint(mtk_util_wfc_pdn_wifi(down0, 2, 1), == ,-1);
    g_assert_cmpint(mtk_util_wfc_pdn_wifi(up0, 2, -1), == ,-1);
    /* A slot name with no index matches no SIM, not even "-1" */
    g_assert_cmpint(mtk_util_wfc_pdn_wifi(up_none, 2, -1), == ,-1);
    /* Unknown states, too short, nothing */
    g_assert_cmpint(mtk_util_wfc_pdn_wifi(unknown0, 2, 0), == ,-1);
    g_assert_cmpint(mtk_util_wfc_pdn_wifi(neg0, 2, 0), == ,-1);
    g_assert_cmpint(mtk_util_wfc_pdn_wifi(up0, 1, 0), == ,-1);
    g_assert_cmpint(mtk_util_wfc_pdn_wifi(up0, 0, 0), == ,-1);
    g_assert_cmpint(mtk_util_wfc_pdn_wifi(NULL, 2, 0), == ,-1);

    /* MT6771T: no +EIREG ever, the Wi-Fi PDN going down and up */
    g_assert_cmpint(mtk_util_ims_bearer(1, mtk_util_ims_capability_wifi(21,
        mtk_util_wfc_pdn_wifi(down0, 2, mtk_util_slot_index("imsSlot1")) ==
        1)), == ,MTK_IMS_BEARER_CELLULAR);
    g_assert_cmpint(mtk_util_ims_bearer(1, mtk_util_ims_capability_wifi(5,
        mtk_util_wfc_pdn_wifi(up0, 2, mtk_util_slot_index("imsSlot1")) ==
        1)), == ,MTK_IMS_BEARER_WIFI);
}

static
void
test_ims_bearer_state(void)
{
    static const gint32 wifi[] = { 1, 0, 5, 0, 0, 1, 0 };
    static const gint32 lte[] = { 1, 0, 5, 0, 0, 0, 0 };
    static const gint32 up0[] = { 1, 0 };
    static const gint32 down0[] = { 0, 0 };
    MtkUtilImsBearerState s;

    /* Registered on LTE, handed over to Wi-Fi and back with +EIREG only */
    mtk_util_ims_bearer_state_init(&s);
    g_assert_cmpint(mtk_util_ims_bearer_registration(&s, 1, 0x05), == ,
        MTK_IMS_BEARER_CELLULAR);
    g_assert_cmpint(mtk_util_ims_bearer_eireg(&s, wifi, G_N_ELEMENTS(wifi)),
        == ,MTK_IMS_BEARER_WIFI);
    g_assert_cmpint(mtk_util_ims_bearer_eireg(&s, lte, G_N_ELEMENTS(lte)),
        == ,MTK_IMS_BEARER_CELLULAR);
    /* A CS call or an unknown RAT leaves it */
    g_assert_cmpint(mtk_util_ims_bearer_wifi(&s, mtk_util_call_rat_wifi(0,
        2)), == ,MTK_IMS_BEARER_CELLULAR);
    g_assert_cmpint(mtk_util_ims_bearer_wifi(&s, -1), == ,
        MTK_IMS_BEARER_CELLULAR);
    /* Not registered: unknown, and a report then changes nothing */
    g_assert_cmpint(mtk_util_ims_bearer_registration(&s, 0, 0), == ,
        MTK_IMS_BEARER_UNKNOWN);
    g_assert_cmpint(mtk_util_ims_bearer_wifi(&s, 1), == ,
        MTK_IMS_BEARER_UNKNOWN);
    /* It is remembered for the next registration */
    g_assert_cmpint(mtk_util_ims_bearer_registration(&s, 1, 0x15), == ,
        MTK_IMS_BEARER_WIFI);

    /* After an oFono restart: registered with 0x10, no +EIREG yet. The
     * RIL's bit says Wi-Fi, as for MediaTek's ImsService */
    mtk_util_ims_bearer_state_init(&s);
    g_assert_cmpint(mtk_util_ims_bearer_registration(&s, 1, 21), == ,
        MTK_IMS_BEARER_WIFI);
    /* A CS call says nothing */
    g_assert_cmpint(mtk_util_ims_bearer_wifi(&s, mtk_util_call_rat_wifi(0,
        1)), == ,MTK_IMS_BEARER_WIFI);
    /* A call over IMS on Wi-Fi does, and one on LTE */
    g_assert_cmpint(mtk_util_ims_bearer_wifi(&s, mtk_util_call_rat_wifi(1,
        2)), == ,MTK_IMS_BEARER_WIFI);
    g_assert_cmpint(mtk_util_ims_bearer_wifi(&s, mtk_util_call_rat_wifi(1,
        1)), == ,MTK_IMS_BEARER_CELLULAR);

    /* No +EIREG ever: the Wi-Fi calling PDN of this slot tells, not
     * another slot's */
    mtk_util_ims_bearer_state_init(&s);
    g_assert_cmpint(mtk_util_ims_bearer_registration(&s, 1, 5), == ,
        MTK_IMS_BEARER_CELLULAR);
    g_assert_cmpint(mtk_util_ims_bearer_wifi(&s, mtk_util_wfc_pdn_wifi(up0,
        2, 1)), == ,MTK_IMS_BEARER_CELLULAR);
    g_assert_cmpint(mtk_util_ims_bearer_wifi(&s, mtk_util_wfc_pdn_wifi(up0,
        2, 0)), == ,MTK_IMS_BEARER_WIFI);
    g_assert_cmpint(mtk_util_ims_bearer_wifi(&s, mtk_util_wfc_pdn_wifi(down0,
        2, 0)), == ,MTK_IMS_BEARER_CELLULAR);

    /* The newest report wins: +EIREG on LTE, then a registration with
     * the bit, then +EIREG on Wi-Fi and a registration without */
    mtk_util_ims_bearer_state_init(&s);
    g_assert_cmpint(mtk_util_ims_bearer_registration(&s, 1, 5), == ,
        MTK_IMS_BEARER_CELLULAR);
    g_assert_cmpint(mtk_util_ims_bearer_eireg(&s, lte, G_N_ELEMENTS(lte)),
        == ,MTK_IMS_BEARER_CELLULAR);
    g_assert_cmpint(mtk_util_ims_bearer_registration(&s, 1, 21), == ,
        MTK_IMS_BEARER_WIFI);
    g_assert_cmpint(mtk_util_ims_bearer_eireg(&s, lte, G_N_ELEMENTS(lte)),
        == ,MTK_IMS_BEARER_CELLULAR);
    g_assert_cmpint(mtk_util_ims_bearer_eireg(&s, wifi, G_N_ELEMENTS(wifi)),
        == ,MTK_IMS_BEARER_WIFI);
    g_assert_cmpint(mtk_util_ims_bearer_registration(&s, 1, 5), == ,
        MTK_IMS_BEARER_CELLULAR);
}

static
void
test_econf(void)
{
    guint conf = 0, call = 0;
    gboolean added = FALSE;

    g_assert(mtk_util_parse_econf("3", "0", "0", "1", &conf, &call, &added));
    g_assert_cmpuint(conf, == ,3);
    g_assert_cmpuint(call, == ,1);
    g_assert(added);
    g_assert(mtk_util_parse_econf("3", "1", "0", "2", &conf, &call, &added));
    g_assert_cmpuint(call, == ,2);
    g_assert(!added);
    g_assert(!mtk_util_parse_econf("3", "0", "1", "1", &conf, &call, &added));
    g_assert(!mtk_util_parse_econf("3", "2", "0", "1", &conf, &call, &added));
    g_assert(!mtk_util_parse_econf("3", "0", "0", "", &conf, &call, &added));
    g_assert(!mtk_util_parse_econf("3", "0", "0", "0", &conf, &call, &added));
    g_assert(!mtk_util_parse_econf(NULL, "0", "0", "1", &conf, &call, &added));
    g_assert(!mtk_util_parse_econf("3", NULL, "0", "1", &conf, &call, &added));
}

static
void
test_conf_party(void)
{
    g_assert(mtk_util_conf_party_gone("disconnected"));
    g_assert(mtk_util_conf_party_gone("Disconnected"));
    g_assert(mtk_util_conf_party_gone("connect-fail"));
    g_assert(!mtk_util_conf_party_gone("connected"));
    g_assert(!mtk_util_conf_party_gone("on-hold"));
    g_assert(!mtk_util_conf_party_gone("disconnecting"));
    g_assert(!mtk_util_conf_party_gone(""));
    g_assert(!mtk_util_conf_party_gone(NULL));

    g_assert(mtk_util_conf_party_is("+31644753302", "+31644753302"));
    g_assert(mtk_util_conf_party_is("tel:+31644753302", "+31644753302"));
    g_assert(mtk_util_conf_party_is("TEL:+31644753302", "+31644753302"));
    g_assert(mtk_util_conf_party_is("sip:+31644753302@ims.example;user=phone",
        "+31644753302"));
    g_assert(mtk_util_conf_party_is("sips:+31644753302@x", "+31644753302"));
    g_assert(mtk_util_conf_party_is("tel:+31644753302;phone-context=x",
        "+31644753302"));
    g_assert(mtk_util_conf_party_is("+31 6-44.75(33)02", "+31644753302"));
    /* National and international */
    g_assert(mtk_util_conf_party_is("+31644753302", "0644753302"));
    g_assert(mtk_util_conf_party_is("0031644753302", "+31644753302"));
    g_assert(mtk_util_conf_party_is("644753302", "+31644753302"));

    g_assert(!mtk_util_conf_party_is("+31644753303", "+31644753302"));
    g_assert(!mtk_util_conf_party_is("44753302", "+31644753302"));
    g_assert(!mtk_util_conf_party_is("112", "1112"));
    g_assert(!mtk_util_conf_party_is("sip:alice@ims.example", "+31644753302"));
    g_assert(!mtk_util_conf_party_is("sip:bob644753302@x", "+31644753302"));
    g_assert(!mtk_util_conf_party_is("", "+31644753302"));
    g_assert(!mtk_util_conf_party_is("+31644753302", ""));
    g_assert(!mtk_util_conf_party_is("sip:@x", ""));
    g_assert(!mtk_util_conf_party_is(NULL, "+31644753302"));
    g_assert(!mtk_util_conf_party_is("+31644753302", NULL));
    g_assert(mtk_util_conf_number_known("+31644753302"));
    g_assert(!mtk_util_conf_number_known(""));
    g_assert(!mtk_util_conf_number_known("anonymous"));
    g_assert(!mtk_util_conf_number_known(NULL));
    /* Longer than any number: not one */
    g_assert(!mtk_util_conf_party_is("123456789012345678901234567890123",
        "123456789012345678901234567890123"));
    g_assert(mtk_util_conf_party_is("12345678901234567890123456789012",
        "12345678901234567890123456789012"));
}

int
main(
    int argc,
    char* argv[])
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/util/call_info/ok", test_call_info_ok);
    g_test_add_func("/util/call_info/short", test_call_info_short);
    g_test_add_func("/util/call_info/bad_id", test_call_info_bad_id);
    g_test_add_func("/util/call_info/max_id", test_call_info_max_id);
    g_test_add_func("/util/modem_path", test_modem_path);
    g_test_add_func("/util/at_text", test_at_text);
    g_test_add_func("/util/dns", test_dns);
    g_test_add_func("/util/dns_connman", test_dns_connman);
    g_test_add_func("/util/quote_dns", test_quote_dns);
    g_test_add_func("/util/prefix_len", test_prefix_len);
    g_test_add_func("/util/wifi_enable_cause", test_wifi_enable_cause);
    g_test_add_func("/util/status_report_ref", test_status_report_ref);
    g_test_add_func("/util/emergency_number", test_emergency_number);
    g_test_add_func("/util/country", test_country);
    g_test_add_func("/util/wfc_preference", test_wfc_preference);
    g_test_add_func("/util/ims_bearer", test_ims_bearer);
    g_test_add_func("/util/wfc_pdn_wifi", test_wfc_pdn_wifi);
    g_test_add_func("/util/ims_bearer_state", test_ims_bearer_state);
    g_test_add_func("/util/econf", test_econf);
    g_test_add_func("/util/conf_party", test_conf_party);
    return g_test_run();
}
