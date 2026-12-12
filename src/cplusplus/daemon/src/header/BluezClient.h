/*
  File: BluezClient.h
  Written by: Angel Hernandez
  Description: BlueZ CLient (Integration with bluetooth) - Declaration
*/

#ifndef FRANKENRADIO_DAEMON_BLUEZCLIENT_H
#define FRANKENRADIO_DAEMON_BLUEZCLIENT_H

#pragma once

#include <dbus/dbus.h>
#include <string>
#include <stdexcept>
#include "Constants.h"

class BluezClient {
public:
    ~BluezClient();
    explicit BluezClient();
    std::string startDiscovery();
    std::string stopDiscovery();
    std::string listDevices();
    std::string gattRead(const std::string &charPath);
    std::string connect(const std::string &devicePath);
    std::string gattWrite(const std::string &charPath, const std::string &hex);

private:
    DBusConnection *sys;
    void setDiscoveryFilter();
    bool isDeviceInterface(DBusMessageIter* ifaceEntry);
    std::string getObjectPath(DBusMessageIter* dictEntry);
    void extractDeviceProps(DBusMessageIter* propsIter, std::string& addr, std::string& name);


};


#endif //FRANKENRADIO_DAEMON_BLUEZCLIENT_H
