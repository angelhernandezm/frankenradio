/*
  File: main.cpp
  Written by: Angel Hernandez
  Description: Entry point: starts the Bluetooth event stream and the command socket server

  Copyright (c) 2025-2026 Angel Hernandez
  Licensed under the MIT License. See LICENSE in the repository root for details.
*/

#include <iostream>
#include <string>
#include <syslog.h>
#include <dbus/dbus.h>
#include "../header/Constants.h"
#include "../header/EventStreamer.h"
#include "../header/SocketServer.h"
#include "../header/Utils.h"

/// <summary>
/// Starts the daemon: the Bluetooth event stream (optional) and the command socket server.
/// Usage: frankenRadio_daemon [command socket] [events socket]
/// </summary>
/// <param name="argc">Number of arguments.</param>
/// <param name="argv">argv[1]: command socket path; argv[2]: events socket path (default: next to the command socket).</param>
/// <returns>0 on a clean stop (Ctrl+C or SIGTERM), 1 if the daemon could not start.</returns>
int main(int argc, char** argv) {
    const char* sock = SocketName;

    if (argc > 1) // If there are more than one argument, we'll take it as socket name
        sock = argv[1];

    // The second argument (if any) is where Bluetooth events are streamed
    std::string events = argc > 2 ? std::string(argv[2]) : siblingPath(sock, EventsSocketFile);

    // Minimal daemonization is handled by systemd, but we can detach if needed
    openlog(DaemonName, LOG_PID|LOG_CONS, LOG_DAEMON);
    try {
        dbus_threads_init_default(); // two threads use libdbus: requests here, events in EventStreamer
        EventStreamer streamer(events);

        // The event stream is optional: if it can't start, Bluetooth control still works
        try {
            streamer.start();
        } catch (const std::exception& e) {
            streamer.stop();
            syslog(LOG_WARNING, "Event stream disabled: %s", e.what());
            std::cerr << "[events] event stream disabled: " << e.what() << "\n";
        }

        SocketServer server(sock, &streamer);
        syslog(LOG_INFO, StartBluetoothDaemon, sock);
        server.run();
        streamer.stop();
        syslog(LOG_INFO, "%s", StopBluetoothDaemon);
    } catch (const std::exception& e) {
        std::string what = e.what();
        syslog(LOG_ERR, DaemonError, what.c_str());
        std::cerr << "[daemon] " << what << "\n"; // also visible when run from a terminal

        return 1;
    }
    closelog();

    return 0;
}
