/*
  File: SocketServer.cpp
  Written by: Angel Hernandez
  Description: Unix socket server - Allows interacting with Bluetooth from Web App - Implementation
*/

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <iostream>
#include <vector>
#include <stdexcept>
#include <cstring>
#include <signal.h>
#include "../header/Constants.h"
#include "../header/BluezClient.h"
#include "../header/JsonHelper.h"
#include "../header/SocketServer.h"

volatile sig_atomic_t SocketServer::g_stop = 0;

SocketServer::SocketServer(const std::string &path) : sockPath(path) {
    g_stop = 0;
    ::signal(SIGTERM, sigHandler);
    ::signal(SIGINT, sigHandler);
}

void SocketServer::run() {
    auto fd = ::socket(AF_UNIX, SOCK_STREAM, 0);

    if (fd < 0)
        throw std::runtime_error(SocketFailed);

    ::unlink(sockPath.c_str());
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, sockPath.c_str(), sizeof(addr.sun_path) - 1);
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        perror("bind");
        ::close(fd);
        throw std::runtime_error(BindFailed);
    }
    ::listen(fd, 8);
    auto bt = BluezClient();

    while (!g_stop) {
        int cfd = ::accept(fd, nullptr, nullptr);
        if (cfd < 0) {
            if (errno == EINTR) continue;
            break;
        }
        std::string req;
        char buf[1024];
        ssize_t n;
        while ((n = ::read(cfd, buf, sizeof(buf))) > 0) {
            req.append(buf, n);
            if (req.size() > 8192) break;
        }
        std::string res = handleRequest(bt, req);
        ::write(cfd, res.data(), res.size());
        ::close(cfd);
    }
    ::close(fd);
    ::unlink(sockPath.c_str());
}

std::string SocketServer::parseArg(const std::string &req, const std::string &key) {
    size_t pos = req.find(key + "=");

    if (pos == std::string::npos)
        return EmptyString;

    pos += key.size() + 1;
    auto end = req.find_first_of(" \n\r", pos);

    return req.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
}

std::string SocketServer::handleRequest(BluezClient &bt, const std::string &req) {
    try {
        if (req.find(PingCmd) != std::string::npos) {
            return "{\"status\":\"pong\"}";
        } else if (req.find(StartDiscoveryCmd) != std::string::npos) {
            return bt.startDiscovery();
        } else if (req.find(StopDiscoveryCmd) != std::string::npos) {
            return bt.stopDiscovery();
        } else if (req.find(ListDevicesCmd) != std::string::npos) {
            return bt.listDevices();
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
