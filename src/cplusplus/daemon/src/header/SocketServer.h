/*
  File: SocketServer.h
  Written by: Angel Hernandez
  Description: Unix socket server - Allows interacting with Bluetooth from Web App - Declaration

  Copyright (c) 2025-2026 Angel Hernandez
  Licensed under the MIT License. See LICENSE in the repository root for details.
*/

#ifndef FRANKENRADIO_DAEMON_SOCKETSERVER_H
#define FRANKENRADIO_DAEMON_SOCKETSERVER_H

#pragma once

#include <signal.h>
#include "BluezClient.h"
#include "EventStreamer.h"

/// <summary>
/// The command socket: one request per connection, answered with JSON.
/// </summary>
class SocketServer {
public:
    void run();
    static volatile sig_atomic_t g_stop;
    /// <summary>
    /// Signal handler for Ctrl+C / SIGTERM: asks run() to stop.
    /// </summary>
    static void sigHandler(int) { g_stop = 1; }
    explicit SocketServer(const std::string &path, EventStreamer *events = nullptr);

private:
    std::string sockPath;
    EventStreamer *events;
    static std::string parseArg(const std::string &req, const std::string &key);
    static std::string handleRequest(BluezClient &bt, EventStreamer *events, const std::string &req);
};

#endif //FRANKENRADIO_DAEMON_SOCKETSERVER_H
