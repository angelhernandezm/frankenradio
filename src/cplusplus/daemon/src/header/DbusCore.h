/*
  File: DbusCore.h
  Written by: Angel Hernandez
  Description: D-Bus helpers: blocking method calls and reply parsing - Declaration

  Copyright (c) 2025-2026 Angel Hernandez
  Licensed under the MIT License. See LICENSE in the repository root for details.
*/

#ifndef FRANKENRADIO_DAEMON_DBUSCORE_H
#define FRANKENRADIO_DAEMON_DBUSCORE_H

#pragma once

#include <dbus/dbus.h>
#include <string>
#include <vector>
#include <functional>

/// <summary>
/// Static helpers for calling D-Bus methods and reading their replies.
/// </summary>
class DbusCore {
  public:
    static void checkReplyError(DBusError *err);
    static std::vector<std::string> readArrayOfObjectPaths(DBusMessage *reply);
    static DBusMessage* call(DBusConnection *conn, const char *bus, const char *path, const char *iface,
                              const char *method, const std::function<void(DBusMessage *)> fill = {});
};


#endif //FRANKENRADIO_DAEMON_DBUSCORE_H
