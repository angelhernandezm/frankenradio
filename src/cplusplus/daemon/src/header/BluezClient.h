/*
  File: BluezClient.h
  Written by: Angel Hernandez
  Description: BlueZ client (integration with Bluetooth through D-Bus) - Declaration

  Copyright (c) 2025-2026 Angel Hernandez
  Licensed under the MIT License. See LICENSE in the repository root for details.
*/

#ifndef FRANKENRADIO_DAEMON_BLUEZCLIENT_H
#define FRANKENRADIO_DAEMON_BLUEZCLIENT_H

#pragma once

#include <dbus/dbus.h>
#include <map>
#include <string>
#include <stdexcept>
#include <utility>
#include <vector>
#include "Constants.h"

/// <summary>
/// Talks to BlueZ over the system D-Bus: discovery, device list, connect and GATT read/write.
/// </summary>
class BluezClient {
public:
    ~BluezClient();
    explicit BluezClient();
    std::string startDiscovery();
    std::string stopDiscovery();
    std::string listDevices();
    std::string resolveDevices(const std::vector<std::pair<std::string, std::string>> &idPaths);
    std::string gattRead(const std::string &charPath);
    std::string connect(const std::string &devicePath);
    std::string gattWrite(const std::string &charPath, const std::string &hex);

private:
    DBusConnection *sys;
    void setDiscoveryFilter();
    std::vector<std::map<std::string, std::string>> managedDevices();
    bool isDeviceInterface(DBusMessageIter* ifaceEntry);
    std::string getObjectPath(DBusMessageIter* dictEntry);
    void extractDeviceProps(DBusMessageIter* propsIter, std::string& addr, std::string& name);


};


#endif //FRANKENRADIO_DAEMON_BLUEZCLIENT_H
