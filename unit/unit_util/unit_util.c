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

#include <arpa/inet.h>
#include <string.h>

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

    g_assert_cmpstr(dns, == ,"8.8.8.8, 1.1.1.1");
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
    g_test_add_func("/util/status_report_ref", test_status_report_ref);
    g_test_add_func("/util/emergency_number", test_emergency_number);
    return g_test_run();
}
