/*
  File: Utils.h
  Written by: Angel Hernandez
  Description: Small helpers shared by the socket servers
*/

#ifndef FRANKENRADIO_DAEMON_UTILS_H
#define FRANKENRADIO_DAEMON_UTILS_H

#pragma once

#include <cerrno>
#include <cstring>
#include <string>
#include <sys/stat.h>

// Creates the directory that holds a UNIX socket (e.g. /run/frankenRadio) if it doesn't exist yet
inline void ensureParentDirectory(const std::string &path) {
    auto slash = path.find_last_of('/');

    if (slash == std::string::npos || slash == 0)
        return;

    ::mkdir(path.substr(0, slash).c_str(), 0755); // EEXIST is fine
}

// "bind failed: /run/frankenRadio/x.sock (Permission denied)" - call before anything resets errno
inline std::string socketError(const char *what, const std::string &path) {
    return std::string(what) + ": " + path + " (" + std::strerror(errno) + ")";
}

// The path of `fileName` in the same directory as `path`
inline std::string siblingPath(const std::string &path, const std::string &fileName) {
    auto slash = path.find_last_of('/');
    return slash == std::string::npos ? fileName : path.substr(0, slash + 1) + fileName;
}

#endif //FRANKENRADIO_DAEMON_UTILS_H
