/*
  File: EventStreamer.cpp
  Written by: Angel Hernandez
  Description: Streams Bluetooth advertisement events to UNIX socket clients - Implementation.

  Every line written to the socket is one JSON object:
      {"t":1765512000.123,"dev":"a3f9c01b22de","event":"rssi","rssi":-67}
  t     : seconds since the Unix epoch
  dev   : salted hash of the device address (the raw MAC is never streamed)
  event : "added" (BlueZ saw the device for the first time) or "rssi" (new signal strength)
  rssi  : signal strength in dBm
*/

#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <pthread.h>
#include <signal.h>
#include <unistd.h>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <random>
#include <stdexcept>
#include "../header/Constants.h"
#include "../header/Utils.h"
#include "../header/EventStreamer.h"

EventStreamer::EventStreamer(const std::string &path) : sockPath(path) {
    // A new salt every run: ids are stable while the daemon runs, but can't be linked across runs
    // or turned back into MAC addresses
    std::random_device rd;
    salt = (uint64_t(rd()) << 32) | rd();
}

EventStreamer::~EventStreamer() {
    stop();
}

void EventStreamer::start() {
    // A private connection of our own: BluezClient keeps using the shared one on the main thread
    DBusError err;
    dbus_error_init(&err);
    conn = dbus_bus_get_private(DBUS_BUS_SYSTEM, &err);

    if (dbus_error_is_set(&err)) {
        std::string msg = DbusConnectionError + std::string(err.message);
        dbus_error_free(&err);
        throw std::runtime_error(msg);
    }

    if (!conn)
        throw std::runtime_error(UnableToConnectToDBus);

    dbus_connection_set_exit_on_disconnect(conn, false);

    for (auto rule : {InterfacesAddedMatch, PropertiesChangedMatch}) {
        dbus_bus_add_match(conn, rule, &err);

        if (dbus_error_is_set(&err)) {
            std::string msg = DBusError_ + std::string(err.message);
            dbus_error_free(&err);
            throw std::runtime_error(msg);
        }
    }

    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    ensureParentDirectory(sockPath);
    listenFd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);

    if (listenFd < 0)
        throw std::runtime_error(socketError(SocketFailed, sockPath));

    ::unlink(sockPath.c_str());
    std::strncpy(addr.sun_path, sockPath.c_str(), sizeof(addr.sun_path) - 1);

    if (::bind(listenFd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0) {
        auto error = socketError(BindFailed, sockPath);
        ::close(listenFd);
        listenFd = -1;
        throw std::runtime_error(error);
    }

    // Read-only feed of hashed device ids, so any local user (e.g. the web app or infer.py) may listen
    ::chmod(sockPath.c_str(), 0666);
    ::listen(listenFd, 8);

    // The worker must not take SIGINT/SIGTERM: they have to reach the main thread and interrupt
    // SocketServer's accept(). Threads inherit the signal mask, so block them while creating it.
    sigset_t blocked, previous;
    sigemptyset(&blocked);
    sigaddset(&blocked, SIGINT);
    sigaddset(&blocked, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &blocked, &previous);
    worker = std::thread(&EventStreamer::run, this);
    pthread_sigmask(SIG_SETMASK, &previous, nullptr);

    std::cerr << "[events] streaming Bluetooth events to " << sockPath << "\n";
}

void EventStreamer::stop() {
    stopping = true;

    if (worker.joinable())
        worker.join();

    for (auto fd : clients)
        ::close(fd);

    clients.clear();

    if (listenFd >= 0) {
        ::close(listenFd);
        ::unlink(sockPath.c_str());
        listenFd = -1;
    }

    if (conn) {
        dbus_connection_close(conn);
        dbus_connection_unref(conn);
        conn = nullptr;
    }
}

void EventStreamer::run() {
    while (!stopping) {
        acceptClients();

        // Wait up to 100 ms for D-Bus traffic, then handle every signal that arrived
        if (!dbus_connection_read_write(conn, 100)) {
            std::cerr << "[events] lost the D-Bus connection\n";
            break;
        }

        while (auto msg = dbus_connection_pop_message(conn)) {
            handleMessage(msg);
            dbus_message_unref(msg);
        }
    }
}

void EventStreamer::acceptClients() {
    for (;;) {
        auto fd = ::accept4(listenFd, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);

        if (fd < 0) // EAGAIN: nobody else waiting
            break;

        clients.push_back(fd);
        std::cerr << "[events] client connected (" << clients.size() << " listening)\n";
    }
}

void EventStreamer::handleMessage(DBusMessage *msg) {
    if (dbus_message_is_signal(msg, IFaceObjectManager, InterfacesAddedSignal))
        onInterfacesAdded(msg);
    else if (dbus_message_is_signal(msg, IFaceProperties, PropertiesChangedSignal))
        onPropertiesChanged(msg);
}

// InterfacesAdded(o path, a{sa{sv}} interfaces): BlueZ saw a device for the first time
void EventStreamer::onInterfacesAdded(DBusMessage *msg) {
    DBusMessageIter iter;

    if (!dbus_message_iter_init(msg, &iter) || dbus_message_iter_get_arg_type(&iter) != DBUS_TYPE_OBJECT_PATH)
        return;

    const char *path = nullptr;
    dbus_message_iter_get_basic(&iter, &path);
    dbus_message_iter_next(&iter);

    if (!path || dbus_message_iter_get_arg_type(&iter) != DBUS_TYPE_ARRAY)
        return;

    DBusMessageIter ifaces;
    dbus_message_iter_recurse(&iter, &ifaces);

    while (dbus_message_iter_get_arg_type(&ifaces) == DBUS_TYPE_DICT_ENTRY) {
        DBusMessageIter entry;
        dbus_message_iter_recurse(&ifaces, &entry);
        const char *name = nullptr;

        if (dbus_message_iter_get_arg_type(&entry) == DBUS_TYPE_STRING) {
            dbus_message_iter_get_basic(&entry, &name);
            dbus_message_iter_next(&entry);
        }

        int16_t rssi;

        if (name && std::strcmp(name, IFaceConnect) == 0 && dbus_message_iter_get_arg_type(&entry) == DBUS_TYPE_ARRAY) {
            DBusMessageIter props;
            dbus_message_iter_recurse(&entry, &props);

            // Devices BlueZ remembers from earlier have no RSSI until they are heard again
            if (readRssi(&props, rssi))
                broadcast(eventJson(idFor(path), EventAdded, rssi));
        }

        dbus_message_iter_next(&ifaces);
    }
}

// PropertiesChanged(s interface, a{sv} changed, as invalidated) on a device path
void EventStreamer::onPropertiesChanged(DBusMessage *msg) {
    DBusMessageIter iter;
    const char *path = dbus_message_get_path(msg);

    if (!path || !dbus_message_iter_init(msg, &iter) || dbus_message_iter_get_arg_type(&iter) != DBUS_TYPE_STRING)
        return;

    const char *iface = nullptr;
    dbus_message_iter_get_basic(&iter, &iface);
    dbus_message_iter_next(&iter);

    if (!iface || std::strcmp(iface, IFaceConnect) != 0 || dbus_message_iter_get_arg_type(&iter) != DBUS_TYPE_ARRAY)
        return;

    int16_t rssi;
    DBusMessageIter props;
    dbus_message_iter_recurse(&iter, &props);

    if (readRssi(&props, rssi))
        broadcast(eventJson(idFor(path), EventRssi, rssi));
}

// Looks for "RSSI" (int16) in an a{sv} property dictionary
bool EventStreamer::readRssi(DBusMessageIter *props, int16_t &rssi) {
    while (dbus_message_iter_get_arg_type(props) == DBUS_TYPE_DICT_ENTRY) {
        DBusMessageIter entry;
        dbus_message_iter_recurse(props, &entry);
        const char *key = nullptr;

        if (dbus_message_iter_get_arg_type(&entry) == DBUS_TYPE_STRING) {
            dbus_message_iter_get_basic(&entry, &key);
            dbus_message_iter_next(&entry);
        }

        if (key && std::strcmp(key, PropertyRssi) == 0 && dbus_message_iter_get_arg_type(&entry) == DBUS_TYPE_VARIANT) {
            DBusMessageIter variant;
            dbus_message_iter_recurse(&entry, &variant);

            if (dbus_message_iter_get_arg_type(&variant) == DBUS_TYPE_INT16) {
                dbus_int16_t value;
                dbus_message_iter_get_basic(&variant, &value);
                rssi = value;
                return true;
            }
        }

        dbus_message_iter_next(props);
    }

    return false;
}

// The stream id for a device path, remembered so pathFor() can map it back
std::string EventStreamer::idFor(const char *path) {
    auto id = hashDevice(addressFromPath(path));
    std::lock_guard<std::mutex> guard(idsLock);
    idPaths[id] = path;

    return id;
}

std::string EventStreamer::pathFor(const std::string &id) {
    std::lock_guard<std::mutex> guard(idsLock);
    auto it = idPaths.find(id);

    return it != idPaths.end() ? it->second : EmptyString;
}

// "/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF" -> "AA:BB:CC:DD:EE:FF"
std::string EventStreamer::addressFromPath(const std::string &path) {
    auto pos = path.find(DevicePathMarker);

    if (pos == std::string::npos)
        return path;

    auto address = path.substr(pos + std::strlen(DevicePathMarker));

    for (auto &c : address)
        if (c == '_') c = ':';

    return address;
}

// Salted FNV-1a, shortened to 12 hex digits: the model only needs a stable id per device
std::string EventStreamer::hashDevice(const std::string &address) const {
    uint64_t h = 14695981039346656037ULL;

    auto mix = [&h](uint8_t byte) {
        h ^= byte;
        h *= 1099511628211ULL;
    };

    for (int i = 0; i < 8; ++i)
        mix(uint8_t(salt >> (8 * i)));

    for (auto c : address)
        mix(uint8_t(c));

    char buf[16];
    std::snprintf(buf, sizeof(buf), "%012llx", static_cast<unsigned long long>(h & 0xFFFFFFFFFFFFULL));

    return buf;
}

std::string EventStreamer::eventJson(const std::string &dev, const char *event, int16_t rssi) {
    using namespace std::chrono;
    auto t = duration<double>(system_clock::now().time_since_epoch()).count();
    char buf[160];
    std::snprintf(buf, sizeof(buf), "{\"t\":%.3f,\"dev\":\"%s\",\"event\":\"%s\",\"rssi\":%d}\n",
                  t, dev.c_str(), event, int(rssi));

    return buf;
}

void EventStreamer::broadcast(const std::string &line) {
    for (auto it = clients.begin(); it != clients.end();) {
        auto sent = ::send(*it, line.data(), line.size(), MSG_NOSIGNAL | MSG_DONTWAIT);

        // A full line went out, or the client is momentarily slow (that line is dropped for it)
        if (sent == static_cast<ssize_t>(line.size()) || (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))) {
            ++it;
            continue;
        }

        // Disconnected, or a partial write that would break the line framing
        ::close(*it);
        it = clients.erase(it);
        std::cerr << "[events] client disconnected (" << clients.size() << " listening)\n";
    }
}
