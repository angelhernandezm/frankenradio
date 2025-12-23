#include <iostream>
#include <unistd.h>
#include <syslog.h>
#include "../header/SocketServer.h"

int main(int argc, char** argv) {
    const char* sock = "/run/frankenRadio_daemon.sock";
    if (argc > 1) sock = argv[1];

    // Minimal daemonization is handled by systemd, but we can detach if needed
    openlog("frankenRadio_daemon", LOG_PID|LOG_CONS, LOG_DAEMON);
    try {
        SocketServer server(sock);
        syslog(LOG_INFO, "Starting Bluetooth daemon on %s", sock);
        server.run();
        syslog(LOG_INFO, "Bluetooth daemon stopped");
    } catch (const std::exception& e) {
        syslog(LOG_ERR, "Daemon error: %s", e.what());
        return 1;
    }
    closelog();
    return 0;
}

