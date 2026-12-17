/*
  File: Utils.h
  Written by: Angel Hernandez
  Description: Small helpers shared by the socket servers

  Copyright (c) 2025-2026 Angel Hernandez
  Licensed under the MIT License. See LICENSE in the repository root for details.
*/

#ifndef FRANKENRADIO_DAEMON_UTILS_H
#define FRANKENRADIO_DAEMON_UTILS_H

#pragma once

#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <string>
#include <sys/stat.h>

/// <summary>
/// Creates the directory that holds a UNIX socket (e.g. /run/frankenRadio) if it doesn't exist yet.
/// </summary>
/// <param name="path">The socket path.</param>
/// <exception cref="std::runtime_error">Thrown with the fix in the message when the directory can't be created, typically a normal user and a folder in /run (emptied at every reboot).</exception>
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

/// <summary>
/// Formats a socket error with its path and reason, e.g. "bind failed: /run/frankenRadio/x.sock (Permission denied)".
/// </summary>
/// <param name="what">What failed.</param>
/// <param name="path">The socket path.</param>
/// <returns>The message. Call it before anything resets errno.</returns>
inline std::string socketError(const char *what, const std::string &path) {
    return std::string(what) + ": " + path + " (" + std::strerror(errno) + ")";
}

/// <summary>
/// Builds the path of a file in the same directory as another path.
/// </summary>
/// <param name="path">A path whose directory to use.</param>
/// <param name="fileName">The file name.</param>
/// <returns>The combined path.</returns>
inline std::string siblingPath(const std::string &path, const std::string &fileName) {
    auto slash = path.find_last_of('/');
    return slash == std::string::npos ? fileName : path.substr(0, slash + 1) + fileName;
}

#endif //FRANKENRADIO_DAEMON_UTILS_H
