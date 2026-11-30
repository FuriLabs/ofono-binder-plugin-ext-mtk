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

/*
 * Local Variables:
 * mode: C
 * c-basic-offset: 4
 * indent-tabs-mode: nil
 * End:
 */
