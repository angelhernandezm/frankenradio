/*
  File: SocketServer.cpp
  Written by: Angel Hernandez
  Description: Unix socket server - Allows interacting with Bluetooth from Web App - Implementation

  Copyright (c) 2025-2026 Angel Hernandez
  Licensed under the MIT License. See LICENSE in the repository root for details.
*/

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <iostream>
#include <vector>
#include <stdexcept>
#include <cstring>
#include <signal.h>
#include "../header/Utils.h"
#include "../header/Constants.h"
#include "../header/BluezClient.h"
#include "../header/JsonHelper.h"
#include "../header/SocketServer.h"

volatile sig_atomic_t SocketServer::g_stop = 0;

/// <summary>
/// Creates the command server and installs the Ctrl+C / SIGTERM handlers.
/// </summary>
/// <param name="path">Where to create the command socket.</param>
/// <param name="events">The event streamer, for resolve_devices; may be null.</param>
/// <remarks>
/// No SA_RESTART (which ::signal implies on glibc): accept() must fail with EINTR on Ctrl+C or a systemd stop, so run() sees g_stop instead of waiting for the next client.
/// </remarks>
SocketServer::SocketServer(const std::string &path, EventStreamer *events) : sockPath(path), events(events) {
    g_stop = 0;
    // No SA_RESTART (which ::signal implies on glibc): accept() must fail with EINTR on Ctrl+C or
    // a systemd stop, so run() sees g_stop instead of waiting for the next client
    struct sigaction sa{};
    sa.sa_handler = sigHandler;
    sigemptyset(&sa.sa_mask);
    ::sigaction(SIGTERM, &sa, nullptr);
    ::sigaction(SIGINT, &sa, nullptr);
}

/// <summary>
/// Creates the command socket and serves requests, one connection at a time, until Ctrl+C or SIGTERM.
/// </summary>
/// <exception cref="std::runtime_error">Thrown when the socket can't be created or bound.</exception>
/// <remarks>
/// Each client sends one command, closes its write side, and reads one JSON reply.
/// </remarks>
void SocketServer::run() {
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    auto fd = ::socket(AF_UNIX, SOCK_STREAM, 0);

    if (fd < 0)
        throw std::runtime_error(socketError(SocketFailed, sockPath));

    ensureParentDirectory(sockPath);
    ::unlink(sockPath.c_str());
    std::strncpy(addr.sun_path, sockPath.c_str(), sizeof(addr.sun_path) - 1);

    if (::bind(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0) {
        auto error = socketError(BindFailed, sockPath);
        ::close(fd);
        throw std::runtime_error(error);
    }

    ::listen(fd, 8);
    std::cerr << "[daemon] listening for commands on " << sockPath << "\n";
    BluezClient bt;

    while (!g_stop) {
        auto cfd = ::accept(fd, nullptr, nullptr);
        if (cfd < 0) {
            if (errno == EINTR) continue;
            break;
        }

        ssize_t n;
        char buf[1024];
        std::string req;
        std::cerr << "[daemon] accepted connection\n";

        while ((n = ::read(cfd, buf, sizeof(buf))) > 0) {
            req.append(buf, n);
            std::cerr << "[daemon] request bytes: " << req.size() << " content: '" << req << "'\n";

            if (req.size() > 8192)
                break;
        }

        if (n < 0) {
            std::cerr << "[daemon] read() failed: errno=" << errno << " (" << strerror(errno) << ")\n";
            ::close(cfd);
            continue;
        }

        auto res = handleRequest(bt, events, req);
        auto sent = ::send(cfd, res.data(), res.size(), MSG_NOSIGNAL);

        if (sent < 0)
            std::cerr << "[daemon] send() failed: errno=" << errno << " (" << strerror(errno) << ")\n";

        //  Close the write side so Python sees EOF
        if (::shutdown(cfd, SHUT_WR) == 0)
            std::cerr << "[daemon] shutdown write side\n";
        else
            std::cerr << "[daemon] shutdown failed: errno=" << errno << " (" << strerror(errno) << ")\n";

        // Close the client socket
        if (::close(cfd) == 0)
            std::cerr << "[daemon] closed client socket\n";
        else
            std::cerr << "[daemon] close(cfd) failed: errno=" << errno << " (" << strerror(errno) << ")\n";
    }

    ::close(fd);
    ::unlink(sockPath.c_str());
}

/// <summary>
/// Extracts an argument from a request, e.g. "path" from "cmd=connect path=/org/bluez/...".
/// </summary>
/// <param name="req">The whole request.</param>
/// <param name="key">The argument name, without '='.</param>
/// <returns>The argument value, or an empty string if it is absent.</returns>
std::string SocketServer::parseArg(const std::string &req, const std::string &key) {
    size_t pos = req.find(key + "=");

    if (pos == std::string::npos)
        return EmptyString;

    pos += key.size() + 1;
    auto end = req.find_first_of(" \n\r", pos);

    return req.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
}

/// <summary>
/// Runs one command and builds its JSON reply.
/// </summary>
/// <param name="bt">The BlueZ client.</param>
/// <param name="events">The event streamer, for resolve_devices; may be null.</param>
/// <param name="req">The request text, e.g. cmd=list_devices.</param>
/// <returns>The JSON reply; errors come back as <c>{"Error":"..."}</c> instead of throwing.</returns>
std::string SocketServer::handleRequest(BluezClient &bt, EventStreamer *events, const std::string &req) {
    try {
        if (req.find(PingCmd) != std::string::npos) {
            return "{\"status\":\"pong\"}";
        } else if (req.find(StartDiscoveryCmd) != std::string::npos) {
            return bt.startDiscovery();
        } else if (req.find(StopDiscoveryCmd) != std::string::npos) {
            return bt.stopDiscovery();
        } else if (req.find(ListDevicesCmd) != std::string::npos) {
            return bt.listDevices();
        } else if (req.find(ResolveDevicesCmd) != std::string::npos) {
            // ids=a3f9c01b22de,28e6569d571a -> [{"dev":...,"address":...,"name":...}, ...]
            std::vector<std::pair<std::string, std::string>> idPaths;
            auto ids = parseArg(req, JsonIds);
            size_t start = 0;

            while (events && start < ids.size()) {
                auto comma = ids.find(',', start);
                auto id = ids.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
                auto path = events->pathFor(id);

                if (!path.empty())
                    idPaths.emplace_back(id, path);

                start = comma == std::string::npos ? ids.size() : comma + 1;
            }

            return bt.resolveDevices(idPaths);
        } else if (req.find(ConnectCmd) != std::string::npos) {
            auto path = parseArg(req, JsonPath);
            if (path.empty())
                throw std::runtime_error(MissingPath);
            return bt.connect(path);
        } else if (req.find(GattReadCmd) != std::string::npos) {
            auto path = parseArg(req, JsonCharPath);
            if (path.empty())
                throw std::runtime_error(MissingCharPath);
            return bt.gattRead(path);
        } else if (req.find(GattWriteCmd) != std::string::npos) {
            auto path = parseArg(req, JsonCharPath);
            auto hex = parseArg(req, JsonHex);
            if (path.empty() || hex.empty())
                throw std::runtime_error(MissingCharPathHex);
            return bt.gattWrite(path, hex);
        } else {
            return JsonHelper::jsonKV({{GenericError, UnknownCommand}});
        }
    } catch (const std::exception &e) {
        return JsonHelper::jsonKV({{GenericError, e.what()}});
    }
}
