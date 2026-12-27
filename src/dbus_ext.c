/*
 *  oFono - Open Source Telephony - binder based adaptation MTK plugin
 *
 *  Copyright (C) 2025 Furi Labs
 *  Copyright (C) 2025 Jesus Higueras <jesus@furilabs.com>
 *  Copyright (C) 2025 Bardia Moshiri <bardia@furilabs.com>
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

#include <ofono/log.h>
#include <ofono/dbus.h>
#include <ofono/gdbus.h>
#include <ofono/modem.h>
#include <ofono/watch.h>

#include "dbus_ext.h"
#include "mtk_radio_ext.h"
#include "mtk_util.h"

#define AT_COMMAND_INTERFACE OFONO_SERVICE ".FuriLabs.AT"
#define AT_COMMAND_MAX_LEN (1024)

struct dbus_ext {
    MtkRadioExt* mtk_ext;
    struct ofono_watch* watch;
    struct ofono_modem* modem; /* the one that has our interface */
    gulong modem_watch_id;
    GHashTable* atci_requests;
    guint32 last_atci_serial;
    AtCommandDispatchFunc dispatch_func;
    char* ril_path;
};

static
DBusMessage*
dbus_ext_at_command_send(
    DBusConnection *conn,
    DBusMessage *msg,
    void *data)
{
    DBusExt *ext = data;
    const char *command;

    if (!ext || !ext->dispatch_func) {
        return dbus_message_new_error(msg, DBUS_ERROR_FAILED,
            "AT command interface not initialized");
    }

    guint32 serial = 0;
    if (!dbus_message_get_args(msg, NULL, DBUS_TYPE_STRING, &command, DBUS_TYPE_INVALID)) {
        return dbus_message_new_error(msg, DBUS_ERROR_INVALID_ARGS,
            "Failed to parse AT command");
    }

    if (!command[0] || strlen(command) > AT_COMMAND_MAX_LEN) {
        return dbus_message_new_error(msg, DBUS_ERROR_INVALID_ARGS,
            "Invalid AT command");
    }

    /* Never reuse the serial of a pending command */
    while (!serial || g_hash_table_contains(ext->atci_requests, GINT_TO_POINTER(serial))) {
        serial = ++ext->last_atci_serial;
    }

    g_hash_table_insert(ext->atci_requests, GINT_TO_POINTER(serial), dbus_message_ref(msg));
    if (!ext->dispatch_func(ext->mtk_ext, serial, command)) {
        g_hash_table_remove(ext->atci_requests, GINT_TO_POINTER(serial));
        return dbus_message_new_error(msg, DBUS_ERROR_FAILED,
            "Failed to send AT command");
    }

    return NULL;
}

static const GDBusMethodTable at_command_methods[] = {
    { GDBUS_ASYNC_METHOD("SendCommand",
        GDBUS_ARGS({ "command", "s" }),
        GDBUS_ARGS({ "response", "s" }),
        dbus_ext_at_command_send) },
    { }
};

static const GDBusSignalTable at_command_signals[] = {
    { }
};

static
void
dbus_ext_modem_update(
    DBusExt* ext)
{
    struct ofono_modem* modem = ext->watch->modem;

    if (ext->modem != modem) {
        DBusConnection *conn = ofono_dbus_get_connection();

        if (ext->modem) {
            /* The old modem may be gone, don't touch it */
            g_dbus_unregister_interface(conn, ext->ril_path,
                AT_COMMAND_INTERFACE);
            ext->modem = NULL;
        }

        if (modem) {
            if (!g_dbus_register_interface(conn, ext->ril_path, AT_COMMAND_INTERFACE,
                at_command_methods, at_command_signals, NULL, ext, NULL)) {
                DBG("Failed to register AT command interface");
                return;
            }

            ofono_modem_add_interface(modem, AT_COMMAND_INTERFACE);
            ext->modem = modem;
        }
    }
}

static
void
dbus_ext_modem_watch(
    struct ofono_watch *watch,
    void *data)
{
    dbus_ext_modem_update(data);
}

DBusExt*
dbus_ext_init(
    MtkRadioExt* self,
    const char* slot)
{
    DBusExt* ext;

    if (!self || !slot) {
        return NULL;
    }

    ext = g_new0(DBusExt, 1);
    ext->mtk_ext = self;
    ext->atci_requests = g_hash_table_new_full(g_direct_hash, g_direct_equal,
        NULL, (GDestroyNotify)dbus_message_unref);

    ext->ril_path = mtk_util_modem_path(slot);
    if (ext->ril_path) {
        ext->watch = ofono_watch_new(ext->ril_path);
        ext->modem_watch_id = ofono_watch_add_modem_changed_handler(ext->watch,
            dbus_ext_modem_watch, ext);

        dbus_ext_modem_update(ext);
    } else {
        ofono_warn("Unexpected slot format: %s", slot);
        dbus_ext_cleanup(ext);
        return NULL;
    }

    return ext;
}

void
dbus_ext_cleanup(
    DBusExt* ext)
{
    if (ext) {
        if (ext->watch) {
            ofono_watch_remove_handler(ext->watch, ext->modem_watch_id);
            if (ext->modem) {
                g_dbus_unregister_interface(ofono_dbus_get_connection(),
                    ext->ril_path, AT_COMMAND_INTERFACE);
                if (ext->watch->modem == ext->modem) {
                    ofono_modem_remove_interface(ext->modem,
                        AT_COMMAND_INTERFACE);
                }
            }
            ofono_watch_unref(ext->watch);
        }

        if (ext->atci_requests) {
            GHashTableIter it;
            gpointer dbus_msg;

            /* Don't leave the callers waiting */
            g_hash_table_iter_init(&it, ext->atci_requests);
            while (g_hash_table_iter_next(&it, NULL, &dbus_msg)) {
                g_dbus_send_message(ofono_dbus_get_connection(),
                    dbus_message_new_error(dbus_msg, DBUS_ERROR_FAILED,
                        "Modem is gone"));
            }
            g_hash_table_destroy(ext->atci_requests);
        }

        g_free(ext->ril_path);
        g_free(ext);
    }
}

void
dbus_ext_register_dispatch_func(
    DBusExt* ext,
    AtCommandDispatchFunc func)
{
    if (ext) {
        ext->dispatch_func = func;
    }
}

gboolean
dbus_ext_handle_atci_response(
    DBusExt* ext,
    guint32 serial,
    gboolean ok,
    const void* response_data,
    gsize len)
{
    if (!ext) {
        return FALSE;
    }

    DBusConnection *conn = ofono_dbus_get_connection();
    DBusMessage *dbus_msg = g_hash_table_lookup(ext->atci_requests,
        GINT_TO_POINTER(serial));

    if (!dbus_msg) {
        DBG("No DBus message found for serial %d", serial);
        return FALSE;
    }

    if (!ok || (!response_data && len)) {
        g_dbus_send_message(conn, dbus_message_new_error(dbus_msg,
            DBUS_ERROR_FAILED, "AT command failed"));
        g_hash_table_remove(ext->atci_requests, GINT_TO_POINTER(serial));
        return TRUE;
    }

    char *response = g_malloc(len + 1);
    if (!response) {
        DBG("Failed to allocate memory for ATCI response data");
        return FALSE;
    }

    if (len) {
        memcpy(response, response_data, len);
    }
    response[len] = '\0';

    DBusMessage *reply = dbus_message_new_method_return(dbus_msg);
    if (!reply) {
        DBG("Failed to create DBus reply message");
        g_free(response);
        return FALSE;
    }

    if (!dbus_message_append_args(reply, DBUS_TYPE_STRING, &response, DBUS_TYPE_INVALID)) {
        DBG("Failed to append response to DBus reply message");
        dbus_message_unref(reply);
        g_free(response);
        return FALSE;
    }

    gboolean result = dbus_connection_send(conn, reply, NULL);
    if (!result) {
        DBG("Failed to send DBus reply message");
    }

    g_hash_table_remove(ext->atci_requests, GINT_TO_POINTER(serial));

    dbus_message_unref(reply);
    g_free(response);
    return result;
}

/*
 * Local Variables:
 * mode: C
 * c-basic-offset: 4
 * indent-tabs-mode: nil
 * End:
 */
