/*
  File: EventStreamer.h
  Written by: Angel Hernandez
  Description: Streams Bluetooth advertisement events (device seen / new RSSI reading) to every
               client of a UNIX socket, one JSON object per line - Declaration.
               Runs on its own thread with its own D-Bus connection, so the request/response
               SocketServer is unaffected.
*/

#ifndef FRANKENRADIO_DAEMON_EVENTSTREAMER_H
#define FRANKENRADIO_DAEMON_EVENTSTREAMER_H

#pragma once

#include <dbus/dbus.h>
#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

class EventStreamer {
public:
    ~EventStreamer();
    explicit EventStreamer(const std::string &path);
    void start();
    void stop();

private:
    std::string sockPath;
    int listenFd = -1;
    uint64_t salt = 0;
    DBusConnection *conn = nullptr;
    std::vector<int> clients;
    std::atomic<bool> stopping{false};
    std::thread worker;

    void run();
    void acceptClients();
    void handleMessage(DBusMessage *msg);
    void onInterfacesAdded(DBusMessage *msg);
    void onPropertiesChanged(DBusMessage *msg);
    void broadcast(const std::string &line);
    std::string hashDevice(const std::string &address) const;
    static bool readRssi(DBusMessageIter *props, int16_t &rssi);
    static std::string addressFromPath(const std::string &path);
    static std::string eventJson(const std::string &dev, const char *event, int16_t rssi);
};

#endif //FRANKENRADIO_DAEMON_EVENTSTREAMER_H
