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

#ifndef DBUS_EXT_H
#define DBUS_EXT_H

#include <glib.h>

typedef struct mtk_radio_ext MtkRadioExt;
typedef struct dbus_ext DBusExt;

DBusExt*
dbus_ext_init(
  MtkRadioExt* self,
  const char* slot);

void
dbus_ext_cleanup(
    DBusExt* ext);

gboolean
dbus_ext_handle_atci_response(
    DBusExt* ext,
    guint32 serial,
    gboolean ok,
    const void* response,
    gsize len);

/* Returns FALSE if the command could not be sent */
typedef gboolean (*AtCommandDispatchFunc)(MtkRadioExt* self, guint32 serial, const char* command);

void
dbus_ext_register_dispatch_func(
    DBusExt* ext,
    AtCommandDispatchFunc func);

#endif /* DBUS_EXT_H */

/*
 * Local Variables:
 * mode: C
 * c-basic-offset: 4
 * indent-tabs-mode: nil
 * End:
 */
