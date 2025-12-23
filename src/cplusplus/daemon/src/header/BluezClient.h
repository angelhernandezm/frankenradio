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

class BluezClient {
public:
    explicit BluezClient();

    const char *bus = "org.bluez";
    std::string adapterPath = "/org/bluez/hci0";

    std::string startDiscovery();

    std::string stopDiscovery();

    std::string listDevices();

    std::string connect(const std::string &devicePath);

    std::string gattRead(const std::string &charPath);

    std::string gattWrite(const std::string &charPath, const std::string &hex);

private:
    DBusConnection *sys;
};


#endif //FRANKENRADIO_DAEMON_BLUEZCLIENT_H
