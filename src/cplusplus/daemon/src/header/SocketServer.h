/*
  File: SocketServer.h
  Written by: Angel Hernandez
  Description: Unix socket server - Allows interacting with Bluetooth from Web App - Declaration
*/

#ifndef FRANKENRADIO_DAEMON_SOCKETSERVER_H
#define FRANKENRADIO_DAEMON_SOCKETSERVER_H

#pragma once

#include <signal.h>
#include "BluezClient.h"
#include "EventStreamer.h"

class SocketServer {
public:
    void run();
    static volatile sig_atomic_t g_stop;
    static void sigHandler(int) { g_stop = 1; }
    explicit SocketServer(const std::string &path, EventStreamer *events = nullptr);

private:
    std::string sockPath;
    EventStreamer *events;
    static std::string parseArg(const std::string &req, const std::string &key);
    static std::string handleRequest(BluezClient &bt, EventStreamer *events, const std::string &req);
};

#endif //FRANKENRADIO_DAEMON_SOCKETSERVER_H
