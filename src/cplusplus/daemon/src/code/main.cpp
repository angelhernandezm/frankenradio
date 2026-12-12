#include <iostream>
#include <syslog.h>
#include <dbus/dbus.h>
#include "../header/Constants.h"
#include "../header/EventStreamer.h"
#include "../header/SocketServer.h"

// Usage: frankenRadio_daemon [command socket] [events socket]
int main(int argc, char** argv) {
    const char* sock = SocketName;
    const char* events = EventsSocketName;

    if (argc > 1) // If there are more than one argument, we'll take it as socket name
        sock = argv[1];

    if (argc > 2) // The second argument (if any) is where Bluetooth events are streamed
        events = argv[2];

    // Minimal daemonization is handled by systemd, but we can detach if needed
    openlog(DaemonName, LOG_PID|LOG_CONS, LOG_DAEMON);
    try {
        dbus_threads_init_default(); // two threads use libdbus: requests here, events in EventStreamer
        EventStreamer streamer(events);
        streamer.start();
        SocketServer server(sock);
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
