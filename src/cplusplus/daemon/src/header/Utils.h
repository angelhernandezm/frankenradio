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
#include <stdexcept>
#include <string>
#include <sys/stat.h>

// Creates the directory that holds a UNIX socket (e.g. /run/frankenRadio) if it doesn't exist yet.
// Throws with the fix in the message when it can't, typically a normal user and a folder in /run
// (which is emptied at every reboot) - otherwise bind() would only report "No such file or directory".
inline void ensureParentDirectory(const std::string &path) {
    auto slash = path.find_last_of('/');

    if (slash == std::string::npos || slash == 0)
        return;

    auto dir = path.substr(0, slash);

    if (::mkdir(dir.c_str(), 0755) == 0 || errno == EEXIST)
        return;

    throw std::runtime_error("can't create " + dir + " (" + std::strerror(errno) + "). Run the daemon as root, "
                             "or give your user the folder: sudo install -d -o \"$USER\" -g \"$USER\" " + dir +
                             " (see README: Running without root)");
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
