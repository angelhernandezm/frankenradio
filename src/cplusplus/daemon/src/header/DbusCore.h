/*
File: Constants.h
  Written by: Angel Hernandez
  Description: Dbuscore.h - Definition
*/
#ifndef FRANKENRADIO_DAEMON_DBUSCORE_H
#define FRANKENRADIO_DAEMON_DBUSCORE_H

#pragma once

#include <dbus/dbus.h>
#include <string>
#include <vector>
#include <functional>

class DbusCore {
  public:
    static void checkReplyError(DBusError *err);
    static std::vector<std::string> readArrayOfObjectPaths(DBusMessage *reply);
    static DBusMessage* call(DBusConnection *conn, const char *bus, const char *path, const char *iface,
                              const char *method, const std::function<void(DBusMessage *)> fill = {});
};


#endif //FRANKENRADIO_DAEMON_DBUSCORE_H