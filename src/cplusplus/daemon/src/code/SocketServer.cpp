/*
  File: SocketServer.cpp
  Written by: Angel Hernandez
  Description: Unix socket server - Allows interacting with Bluetooth from Web App - Implementation
*/


#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <string>
#include <iostream>
#include <vector>
#include <stdexcept>
#include <cstring>
#include <signal.h>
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
    int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) throw std::runtime_error("socket failed");

    ::unlink(sockPath.c_str());

    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, sockPath.c_str(), sizeof(addr.sun_path) - 1);
    if (::bind(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0) {
        ::close(fd);
        throw std::runtime_error("bind failed");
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
    if (pos == std::string::npos) return "";
    pos += key.size() + 1;
    size_t end = req.find_first_of(" \n\r", pos);

    return req.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
}

std::string SocketServer::handleRequest(BluezClient &bt, const std::string &req) {
    try {
        if (req.find("cmd=ping") != std::string::npos) {
            return "{\"status\":\"pong\"}";
        } else if (req.find("cmd=start_discovery") != std::string::npos) {
            return bt.startDiscovery();
        } else if (req.find("cmd=stop_discovery") != std::string::npos) {
            return bt.stopDiscovery();
        } else if (req.find("cmd=list_devices") != std::string::npos) {
            return bt.listDevices();
        } else if (req.find("cmd=connect") != std::string::npos) {
            auto path = parseArg(req, "path");
            if (path.empty()) throw std::runtime_error("missing path");
            return bt.connect(path);
        } else if (req.find("cmd=gatt_read") != std::string::npos) {
            auto path = parseArg(req, "char_path");
            if (path.empty()) throw std::runtime_error("missing char_path");
            return bt.gattRead(path);
        } else if (req.find("cmd=gatt_write") != std::string::npos) {
            auto path = parseArg(req, "char_path");
            auto hex = parseArg(req, "hex");
            if (path.empty() || hex.empty()) throw std::runtime_error("missing char_path/hex");
            return bt.gattWrite(path, hex);
        } else {
            return JsonHelper::jsonKV({{"error", "unknown command"}});
        }
    } catch (const std::exception &e) {
        return JsonHelper::jsonKV({{"error", e.what()}});
    }
}
