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
 * The HIDL interface tables. The expected codes are the transaction
 * numbers in MediaTek's vendor.mediatek.hardware.mtkradioex HIDL stubs,
 * written out here rather than taken from the headers under test.
 */

#include "mtk_radio_ext_priv.h"
#include "mtk_radio_ext_iface.h"
#include "mtk_radio_ext_2_0_types.h"
#include "mtk_radio_ext_3_0_types.h"
#include "mtk_radio_ext_types.h"
#include "binder_util.h"
#include "dbus_ext.h"
#include "mtk_util.h"

#include <ofono/log.h>
#include <ofono/misc.h>

#include <gbinder_writer.h>

#include <stdarg.h>
#include <string.h>

/*==========================================================================*
 * What an argument writer wrote
 *==========================================================================*/

typedef struct test_arg {
    char type;      /* 'i' int32, 's' string */
    gint32 i;
    char* s;
} TestArg;

static GArray* test_args;
static GSList* test_allocs;

static
void
test_args_reset(void)
{
    guint i;

    if (test_args) {
        for (i = 0; i < test_args->len; i++) {
            g_free(g_array_index(test_args, TestArg, i).s);
        }
        g_array_free(test_args, TRUE);
    }
    test_args = g_array_new(FALSE, TRUE, sizeof(TestArg));
    g_slist_free_full(test_allocs, g_free);
    test_allocs = NULL;
}

static
void
test_args_free(void)
{
    test_args_reset();
    g_array_free(test_args, TRUE);
    test_args = NULL;
}

static
void
test_add_string(
    const char* str)
{
    TestArg arg = { 's', 0, g_strdup(str ? str : "(null)") };

    g_array_append_val(test_args, arg);
}

void
gbinder_writer_append_int32(
    GBinderWriter* writer,
    guint32 value)
{
    TestArg arg = { 'i', (gint32)value, NULL };

    g_array_append_val(test_args, arg);
}

void
gbinder_writer_append_hidl_string_copy(
    GBinderWriter* writer,
    const char* str)
{
    test_add_string(str);
}

void
gbinder_writer_append_hidl_string_vec(
    GBinderWriter* writer,
    const char* data[],
    gssize count)
{
    gssize i;

    /* A vector shows as its count, then the strings */
    gbinder_writer_append_int32(writer, (guint32)count);
    for (i = 0; i < count; i++) {
        test_add_string(data[i]);
    }
}

void*
gbinder_writer_malloc(
    GBinderWriter* writer,
    gsize size)
{
    void* ptr = g_malloc(size);

    test_allocs = g_slist_prepend(test_allocs, ptr);
    return ptr;
}

char*
gbinder_writer_strdup(
    GBinderWriter* writer,
    const char* str)
{
    char* copy = g_strdup(str);

    test_allocs = g_slist_prepend(test_allocs, copy);
    return copy;
}

static
void
test_write(
    MtkRadioExtArgWriteFunc write,
    ...)
{
    va_list va;

    test_args_reset();
    va_start(va, write);
    write(NULL, va);
    va_end(va);
}

static
void
test_assert_int(
    guint i,
    gint32 value)
{
    const TestArg* arg;

    g_assert_cmpuint(i, < ,test_args->len);
    arg = &g_array_index(test_args, TestArg, i);
    g_assert_cmpint(arg->type, == ,'i');
    g_assert_cmpint(arg->i, == ,value);
}

static
void
test_assert_string(
    guint i,
    const char* value)
{
    const TestArg* arg;

    g_assert_cmpuint(i, < ,test_args->len);
    arg = &g_array_index(test_args, TestArg, i);
    g_assert_cmpint(arg->type, == ,'s');
    g_assert_cmpstr(arg->s, == ,value);
}

/*==========================================================================*
 * Stubs, never called by these tests
 *==========================================================================*/

void ofono_debug(const char* format, ...) {}
void ofono_warn(const char* format, ...) {}
void ofono_encode_hex(const void* in, unsigned int n, char out[]) {}

void binder_copy_hidl_string(GBinderWriter* writer, GBinderHidlString* dest,
    const char* src) {}
void binder_append_hidl_string_with_parent(GBinderWriter* writer,
    const GBinderHidlString* str, guint32 index, guint32 offset) {}

DBusExt* dbus_ext_new(MtkRadioExt* radio, const char* slot,
    AtCommandDispatchFunc dispatch) { return NULL; }
gboolean dbus_ext_handle_atci_response(DBusExt* self, guint32 serial,
    gboolean ok, const void* response, gsize len) { return FALSE; }
void dbus_ext_handle_eireg(DBusExt* self, const gint32* info,
    gsize count) {}
void dbus_ext_handle_call_rat(DBusExt* self, int domain, int rat) {}

gboolean mtk_util_parse_call_info(char* const* data,
    MtkUtilCallInfo* info) { return FALSE; }

GBinderLocalReply* mtk_radio_ext_response(GBinderLocalObject* obj,
    GBinderRemoteRequest* req, guint code, guint flags, int* status,
    void* user_data) { return NULL; }
GBinderLocalReply* mtk_radio_ext_indication(GBinderLocalObject* obj,
    GBinderRemoteRequest* req, guint code, guint flags, int* status,
    void* user_data) { return NULL; }
gint32 mtk_radio_ext_req_code_for(MtkRadioExt* self,
    MTK_RADIO_REQ req_id) { return -1; }
void mtk_radio_ext_init_mwi(MtkRadioExt* self,
    GBinderServiceManager* sm) {}
void mtk_radio_ext_log_req(MtkRadioExt* self, MTK_AIDL_INTERFACE aidl_iface,
    guint32 code, guint32 serial) {}
void mtk_radio_ext_dump_request(GBinderLocalRequest* args) {}
void mtk_radio_ext_emit_call_info(MtkRadioExt* self, guint call_id,
    guint msg_type, guint call_mode, const char* number) {}
void mtk_radio_ext_emit_econf(MtkRadioExt* self, const char* conf_call_id,
    const char* op, const char* result, const char* joined_call_id) {}
void mtk_radio_ext_emit_conf_info(MtkRadioExt* self,
    const char* const* user_addrs, const char* const* statuses,
    guint count) {}
void mtk_radio_ext_emit_sms_status_report(MtkRadioExt* self,
    const void* pdu, guint pdu_len) {}
void mtk_radio_ext_emit_ims_reg_status(MtkRadioExt* self,
    guint report_type) {}
void mtk_radio_ext_emit_ims_registration_info(MtkRadioExt* self,
    gint register_state, gint capability) {}
void mtk_radio_ext_ims_bearer_state_confirm(MtkRadioExt* self, gint32 aid,
    gint32 action) {}
void mtk_radio_ext_handle_eireg(MtkRadioExt* self, const gint32* info,
    gsize count) {}
void mtk_radio_ext_handle_call_rat(MtkRadioExt* self, int domain,
    int rat) {}
void mtk_radio_ext_submit_call_indication(MtkRadioExt* self,
    const IncomingCallNotification* notification) {}

/*==========================================================================*
 * Tests
 *==========================================================================*/

typedef struct test_code {
    MTK_RADIO_REQ req;
    gint32 code;
    const char* name;
} TestCode;

/* IMtkRadioEx@2.0 proxy transact() numbers */
static const TestCode test_codes_2_0[] = {
    { MTK_RADIO_REQ_SET_RESPONSE_FUNCTIONS_MWI, 4, "setResponseFunctionsMwi" },
    { MTK_RADIO_REQ_SET_WFC_PROFILE, 20, "setWfcProfile" },
    { MTK_RADIO_REQ_SET_IMS_REGISTRATION_REPORT, 30,
        "setImsRegistrationReport" },
    { MTK_RADIO_REQ_ACKNOWLEDGE_LAST_INCOMING_GSM_SMS_EX, 101,
        "acknowledgeLastIncomingGsmSmsEx" },
    { MTK_RADIO_REQ_SET_RESPONSE_FUNCTIONS_FOR_ATCI, 134,
        "setResponseFunctionsForAtci" },
    { MTK_RADIO_REQ_SEND_ATCI_REQUEST, 135, "sendAtciRequest" },
    { MTK_RADIO_REQ_SET_WIFI_ENABLED, 141, "setWifiEnabled" },
    { MTK_RADIO_REQ_SET_WIFI_ASSOCIATED, 142, "setWifiAssociated" },
    { MTK_RADIO_REQ_SET_WIFI_SIGNAL_LEVEL, 143, "setWifiSignalLevel" },
    { MTK_RADIO_REQ_SET_WIFI_IP_ADDRESS, 144, "setWifiIpAddress" },
    { MTK_RADIO_REQ_SET_LOCATION_INFO, 147, "setLocationInfo" }
};

/*
 * IMtkRadioEx@1.0 proxy transact() numbers, as read from an MT6771's
 * vendor.mediatek.hardware.mtkradioex@1.0.so
 */
static const TestCode test_codes_1_0[] = {
    { MTK_RADIO_REQ_SET_RESPONSE_FUNCTIONS_MTK, 2, "setResponseFunctionsMtk" },
    { MTK_RADIO_REQ_SET_RESPONSE_FUNCTIONS_IMS, 3, "setResponseFunctionsIms" },
    { MTK_RADIO_REQ_SET_RESPONSE_FUNCTIONS_MWI, 4, "setResponseFunctionsMwi" },
    { MTK_RADIO_REQ_SET_IMS_ENABLED, 13, "setImsEnabled" },
    { MTK_RADIO_REQ_SET_IMS_CFG, 15, "setImsCfg" },
    { MTK_RADIO_REQ_CONTROL_IMS_CONFERENCE_CALL_MEMBER, 18,
        "controlImsConferenceCallMember" },
    { MTK_RADIO_REQ_SET_WFC_PROFILE, 19, "setWfcProfile" },
    { MTK_RADIO_REQ_IMS_BEARER_STATE_CONFIRM, 26, "imsBearerStateConfirm" },
    { MTK_RADIO_REQ_SET_IMS_REGISTRATION_REPORT, 29,
        "setImsRegistrationReport" },
    { MTK_RADIO_REQ_HANGUP_ALL, 48, "hangupAll" },
    { MTK_RADIO_REQ_SET_CALL_INDICATION, 49, "setCallIndication" },
    { MTK_RADIO_REQ_SEND_IMS_SMS_EX, 97, "sendImsSmsEx" },
    { MTK_RADIO_REQ_ACKNOWLEDGE_LAST_INCOMING_GSM_SMS_EX, 98,
        "acknowledgeLastIncomingGsmSmsEx" },
    { MTK_RADIO_REQ_SET_RESPONSE_FUNCTIONS_FOR_ATCI, 131,
        "setResponseFunctionsForAtci" },
    { MTK_RADIO_REQ_SEND_ATCI_REQUEST, 132, "sendAtciRequest" },
    { MTK_RADIO_REQ_SET_WIFI_ENABLED, 140, "setWifiEnabled" },
    { MTK_RADIO_REQ_SET_WIFI_ASSOCIATED, 141, "setWifiAssociated" },
    { MTK_RADIO_REQ_SET_WIFI_SIGNAL_LEVEL, 142, "setWifiSignalLevel" },
    { MTK_RADIO_REQ_SET_WIFI_IP_ADDRESS, 143, "setWifiIpAddress" },
    { MTK_RADIO_REQ_SET_LOCATION_INFO, 146, "setLocationInfo" },
    { MTK_RADIO_REQ_SET_IMS_CFG_FEATURE_VALUE, 153, "setImsCfgFeatureValue" }
};

/* IMtkRadioEx@3.0, which must stay as it was */
static const TestCode test_codes_3_0[] = {
    { MTK_RADIO_REQ_SET_RESPONSE_FUNCTIONS_MWI, 4, "setResponseFunctionsMwi" },
    { MTK_RADIO_REQ_SET_WFC_PROFILE, 19, "setWfcProfile" },
    { MTK_RADIO_REQ_SET_RESPONSE_FUNCTIONS_FOR_ATCI, 130,
        "setResponseFunctionsForAtci" },
    { MTK_RADIO_REQ_SEND_ATCI_REQUEST, 131, "sendAtciRequest" },
    { MTK_RADIO_REQ_SET_WIFI_ENABLED, 137, "setWifiEnabled" },
    { MTK_RADIO_REQ_SET_WIFI_ASSOCIATED, 138, "setWifiAssociated" },
    { MTK_RADIO_REQ_SET_WIFI_SIGNAL_LEVEL, 139, "setWifiSignalLevel" },
    { MTK_RADIO_REQ_SET_WIFI_IP_ADDRESS, 140, "setWifiIpAddress" },
    { MTK_RADIO_REQ_SET_LOCATION_INFO, 144, "setLocationInfo" }
};

static
void
test_check_codes(
    const MtkRadioExtIface* iface,
    const TestCode* codes,
    guint n)
{
    guint i;

    for (i = 0; i < n; i++) {
        const gint32 code = iface->req_codes[codes[i].req];

        g_assert_cmpint(code, == ,codes[i].code);
        g_assert_cmpstr(iface->req_name(code, MTK_AIDL_NONE), == ,
            codes[i].name);
    }
}

static
void
test_check_mwi_ind_codes(
    const MtkRadioExtIface* iface)
{
    /* IMwiRadioIndication: onWifiMonitoringThreshouldChanged = 1 ... */
    static const gint32 expect[MTK_RADIO_MWI_IND_COUNT] = {
        [MTK_RADIO_MWI_IND_ON_WIFI_MONITORING_THRESHOULD_CHANGED] = 1,
        [MTK_RADIO_MWI_IND_ON_WIFI_PDN_ACTIVATE] = 2,
        [MTK_RADIO_MWI_IND_ON_WFC_PDN_ERROR] = 3,
        [MTK_RADIO_MWI_IND_ON_PDN_HANDOVER] = 4,
        [MTK_RADIO_MWI_IND_ON_WIFI_ROVEOUT] = 5,
        [MTK_RADIO_MWI_IND_ON_LOCATION_REQUEST] = 6,
        [MTK_RADIO_MWI_IND_ON_WFC_PDN_STATE_CHANGED] = 7,
        [MTK_RADIO_MWI_IND_ON_NATT_KEEP_ALIVE_CHANGED] = 8,
        [MTK_RADIO_MWI_IND_ON_WIFI_PING_REQUEST] = 9,
        [MTK_RADIO_MWI_IND_ON_WIFI_PDN_OOS] = 10,
        [MTK_RADIO_MWI_IND_ON_WIFI_LOCK] = 11
    };
    guint i;

    for (i = 0; i < MTK_RADIO_MWI_IND_COUNT; i++) {
        g_assert_cmpint(iface->mwi_ind_codes[i], == ,expect[i]);
    }
}

static
void
test_hidl_2_0_codes(void)
{
    const MtkRadioExtIface* iface = &mtk_radio_ext_iface_hidl_2_0;

    test_check_codes(iface, test_codes_2_0, G_N_ELEMENTS(test_codes_2_0));
    /* IImsRadioResponse@2.0 setImsRegistrationReportResponse */
    g_assert_cmpint(iface->resp_codes[IMS_RADIO_RESP_SET_IMS_REGISTRATION_REPORT],
        == ,29);
    test_check_mwi_ind_codes(iface);
    g_assert_cmpstr(iface->mwi_response_iface, == ,
        "vendor.mediatek.hardware.mtkradioex@2.0::IMwiRadioResponse");
    g_assert_cmpstr(iface->mwi_indication_iface, == ,
        "vendor.mediatek.hardware.mtkradioex@2.0::IMwiRadioIndication");
    g_assert_cmpstr(iface->atci_response_iface, == ,
        "vendor.mediatek.hardware.mtkradioex@2.0::IAtciResponse");
    g_assert_cmpstr(iface->atci_indication_iface, == ,
        "vendor.mediatek.hardware.mtkradioex@2.0::IAtciIndication");
}

static
void
test_hidl_3_0_codes(void)
{
    const MtkRadioExtIface* iface = &mtk_radio_ext_iface_hidl_3_0;

    test_check_codes(iface, test_codes_3_0, G_N_ELEMENTS(test_codes_3_0));
    /* MediaTek's 3.0 Java proxy and stub */
    g_assert_cmpint(iface->req_codes[MTK_RADIO_REQ_SET_IMS_REGISTRATION_REPORT],
        == ,29);
    g_assert_cmpstr(iface->req_name(29, MTK_AIDL_NONE), == ,
        "setImsRegistrationReport");
    g_assert_cmpint(iface->resp_codes[IMS_RADIO_RESP_SET_IMS_REGISTRATION_REPORT],
        == ,28);
    /* IMtkRadioExResponse@3.0 sendWifiEnabledResponse, sendWifiIpAddressResponse */
    g_assert_cmpint(iface->mtk_resp_codes[MTK_RADIO_RESP_SET_WIFI_ENABLED],
        == ,123);
    g_assert_cmpint(iface->mtk_resp_codes[MTK_RADIO_RESP_SET_WIFI_IP_ADDRESS],
        == ,125);
    test_check_mwi_ind_codes(iface);
    /* 3.0 takes vec<string>s, as the generic code writes them */
    g_assert(!iface->wifi_associated_args);
    g_assert(!iface->location_info_args);
}

static
void
test_hidl_1_0_codes(void)
{
    const MtkRadioExtIface* iface = &mtk_radio_ext_iface_hidl_1_0;

    test_check_codes(iface, test_codes_1_0, G_N_ELEMENTS(test_codes_1_0));
    /* IImsRadioResponse@1.0 */
    g_assert_cmpint(iface->resp_codes[IMS_RADIO_RESP_SET_IMS_REGISTRATION_REPORT],
        == ,29);
    g_assert_cmpint(
        iface->resp_codes[IMS_RADIO_RESP_CONTROL_IMS_CONFERENCE_CALL_MEMBER],
        == ,12);
    test_check_mwi_ind_codes(iface);
    g_assert_cmpstr(iface->mwi_response_iface, == ,
        "vendor.mediatek.hardware.mtkradioex@1.0::IMwiRadioResponse");
    g_assert_cmpstr(iface->mwi_indication_iface, == ,
        "vendor.mediatek.hardware.mtkradioex@1.0::IMwiRadioIndication");
    g_assert_cmpstr(iface->atci_response_iface, == ,
        "vendor.mediatek.hardware.mtkradioex@1.0::IAtciResponse");
    g_assert_cmpstr(iface->atci_indication_iface, == ,
        "vendor.mediatek.hardware.mtkradioex@1.0::IAtciIndication");
    /* The same separate arguments as 2.0 */
    g_assert(iface->wifi_associated_args ==
        mtk_radio_ext_iface_hidl_2_0.wifi_associated_args);
    g_assert(iface->location_info_args ==
        mtk_radio_ext_iface_hidl_2_0.location_info_args);
}

static
void
test_hidl_2_0_wifi_associated(void)
{
    /* As mtk_radio_ext_set_wifi_associated() fills them */
    static const char* data[] = { "wlan0", "1", "4c756e654f53",
        "aa:bb:cc:dd:ee:ff", "1500", "11:22:33:44:55:66", "1" };

    test_write(mtk_radio_ext_iface_hidl_2_0.wifi_associated_args,
        data, (guint)G_N_ELEMENTS(data));

    /* ifName, associated, ssid, apMac, mtuSize, ueMac, no state */
    g_assert_cmpuint(test_args->len, == ,6);
    test_assert_string(0, "wlan0");
    test_assert_int(1, 1);
    test_assert_string(2, "4c756e654f53");
    test_assert_string(3, "aa:bb:cc:dd:ee:ff");
    test_assert_int(4, 1500);
    test_assert_string(5, "11:22:33:44:55:66");
}

static
void
test_hidl_2_0_wifi_not_associated(void)
{
    static const char* data[] = { "wlan0", "0", "", "", "0", "", "0" };

    test_write(mtk_radio_ext_iface_hidl_2_0.wifi_associated_args,
        data, (guint)G_N_ELEMENTS(data));
    g_assert_cmpuint(test_args->len, == ,6);
    test_assert_string(0, "wlan0");
    test_assert_int(1, 0);
    test_assert_string(2, "");
    test_assert_string(3, "");
    test_assert_int(4, 0);
    test_assert_string(5, "");
}

static
void
test_hidl_2_0_wifi_associated_short(void)
{
    /* Fewer strings than arguments: the rest go out empty, not garbage */
    static const char* data[] = { "wlan0", NULL };

    test_write(mtk_radio_ext_iface_hidl_2_0.wifi_associated_args,
        data, 2u);
    g_assert_cmpuint(test_args->len, == ,6);
    test_assert_string(0, "wlan0");
    test_assert_int(1, 0);
    test_assert_string(2, "");
    test_assert_string(5, "");
}

static
void
test_hidl_2_0_location_info(void)
{
    /* As mtk_radio_ext_set_location_info() fills them */
    static const char* info[MTK_LOCATION_INFO_COUNT] = {
        "7", "1", "0.0", "0.0", "0.0", "", "", "", "", "nl", "mac",
        "0", "0.0", "0.0", "0.0", "0.0"
    };
    guint i;

    test_write(mtk_radio_ext_iface_hidl_2_0.location_info_args,
        info, (guint)G_N_ELEMENTS(info));

    /* accountId ... countryCode, ueWlanMac: eleven strings, no vector */
    g_assert_cmpuint(test_args->len, == ,11);
    for (i = 0; i < 11; i++) {
        test_assert_string(i, info[i]);
    }
}

static
void
test_hidl_3_0_strings(void)
{
    /* What 3.0 sends setWifiAssociated and setLocationInfo as */
    static const char* data[] = { "wlan0", "1", "ab" };

    test_write(mtk_radio_ext_iface_hidl_3_0.strings_args, data, 3u);
    g_assert_cmpuint(test_args->len, == ,4);
    test_assert_int(0, 3);
    test_assert_string(1, "wlan0");
    test_assert_string(3, "ab");
}

static
void
test_hidl_3_0_wifi_ip_address(void)
{
    test_write(mtk_radio_ext_iface_hidl_3_0.set_wifi_ip_address_args,
        "wlan0", "192.168.1.2", "24", "192.168.1.1", "1", "192.168.1.1");

    /*
     * As MediaTek's MwiRIL fills it: ifName, ipv4Addr, ipv6Addr,
     * ipv4PrefixLen, ipv6PrefixLen, ipv4Gateway, ipv6Gateway, dnsCount,
     * dnsAddresses, the prefix lengths and the count as numbers
     */
    g_assert_cmpuint(test_args->len, == ,10);
    test_assert_int(0, 9);
    test_assert_string(1, "wlan0");
    test_assert_string(2, "192.168.1.2");
    test_assert_string(3, "");
    test_assert_string(4, "24");
    test_assert_string(5, "0");
    test_assert_string(6, "192.168.1.1");
    test_assert_string(7, "");
    test_assert_string(8, "1");
    test_assert_string(9, "192.168.1.1");
}

#define TEST_(name) "/iface/" name

int main(int argc, char* argv[])
{
    int ret;

    g_test_init(&argc, &argv, NULL);
    g_test_add_func(TEST_("hidl_2_0_codes"), test_hidl_2_0_codes);
    g_test_add_func(TEST_("hidl_3_0_codes"), test_hidl_3_0_codes);
    g_test_add_func(TEST_("hidl_1_0_codes"), test_hidl_1_0_codes);
    g_test_add_func(TEST_("hidl_2_0_wifi_associated"),
        test_hidl_2_0_wifi_associated);
    g_test_add_func(TEST_("hidl_2_0_wifi_not_associated"),
        test_hidl_2_0_wifi_not_associated);
    g_test_add_func(TEST_("hidl_2_0_wifi_associated_short"),
        test_hidl_2_0_wifi_associated_short);
    g_test_add_func(TEST_("hidl_2_0_location_info"),
        test_hidl_2_0_location_info);
    g_test_add_func(TEST_("hidl_3_0_strings"), test_hidl_3_0_strings);
    g_test_add_func(TEST_("hidl_3_0_wifi_ip_address"),
        test_hidl_3_0_wifi_ip_address);
    ret = g_test_run();
    test_args_free();
    return ret;
}
