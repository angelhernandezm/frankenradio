/*
File: SocketServer.h
  Written by: Angel Hernandez
  Description: DBusConn - Connection to DBus - Declaration
*/

#ifndef FRANKENRADIO_DAEMON_DBUSCONN_H
#define FRANKENRADIO_DAEMON_DBUSCONN_H

struct DBusConn {
    DBusConnection *conn = nullptr;
    DBusError err;
    DBusConn() {
        dbus_error_init(&err);
        conn = dbus_bus_get(DBUS_BUS_SYSTEM, &err);
        if (dbus_error_is_set(&err)) {
            std::string msg = "D-Bus error: " + std::string(err.message);
            dbus_error_free(&err);
            throw std::runtime_error(msg);
        }
        if (!conn) throw std::runtime_error("Failed to connect to system D-Bus");
    }
    ~DBusConn() { /* not owning conn lifetime here */ }
};

#endif //FRANKENRADIO_DAEMON_DBUSCONN_H