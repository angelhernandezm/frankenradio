#include <iostream>
#include <syslog.h>
#include "../header/Constants.h"
#include "../header/SocketServer.h"

int main(int argc, char** argv) {
    const char* sock = SocketName;

    if (argc > 1) // If there are more than one argument, we'll take it as socket name
        sock = argv[1];

    // Minimal daemonization is handled by systemd, but we can detach if needed
    openlog(DaemonName, LOG_PID|LOG_CONS, LOG_DAEMON);
    try {
        SocketServer server(sock);
        syslog(LOG_INFO, StartBluetoothDaemon, sock);
        server.run();
        syslog(LOG_INFO, StopBluetoothDaemon);
    } catch (const std::exception& e) {
        std::string what = e.what();
        syslog(LOG_ERR, DaemonError, what.c_str());

        return 1;
    }
    closelog();

    return 0;
}

