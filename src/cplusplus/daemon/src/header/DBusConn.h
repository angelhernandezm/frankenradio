/*
  File: DBusConn.h
  Written by: Angel Hernandez
  Description: DBusConn - Connection to the system D-Bus - Declaration

  Copyright (c) 2025-2026 Angel Hernandez
  Licensed under the MIT License. See LICENSE in the repository root for details.
*/

#ifndef FRANKENRADIO_DAEMON_DBUSCONN_H
#define FRANKENRADIO_DAEMON_DBUSCONN_H

#include <dbus/dbus.h>
#include <stdexcept>
#include "Constants.h"

/// <summary>
/// Holds a connection to the system D-Bus.
/// </summary>
struct DBusConn {
    DBusError err;
    DBusConnection *conn = nullptr;

    /// <summary>
    /// Connects to the system D-Bus.
    /// </summary>
    /// <exception cref="std::runtime_error">Thrown when the connection fails.</exception>
    DBusConn() {
        dbus_error_init(&err);
        conn = dbus_bus_get(DBUS_BUS_SYSTEM, &err);
        if (dbus_error_is_set(&err)) {
            std::string msg = DBusError_ + std::string(err.message);
            dbus_error_free(&err);
            throw std::runtime_error(msg);
        }
        if (!conn)
            throw std::runtime_error(UnableToConnectToDBus);
    }

    ~DBusConn() { /* not owning conn lifetime here */ }
};

#endif //FRANKENRADIO_DAEMON_DBUSCONN_H
