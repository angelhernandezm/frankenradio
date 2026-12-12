/*
  File: Utils.h
  Written by: Angel Hernandez
  Description: Small helpers shared by the socket servers
*/

#ifndef FRANKENRADIO_DAEMON_UTILS_H
#define FRANKENRADIO_DAEMON_UTILS_H

#pragma once

#include <string>
#include <sys/stat.h>

// Creates the directory that holds a UNIX socket (e.g. /run/frankenRadio) if it doesn't exist yet
inline void ensureParentDirectory(const std::string &path) {
    auto slash = path.find_last_of('/');

    if (slash == std::string::npos || slash == 0)
        return;

    ::mkdir(path.substr(0, slash).c_str(), 0755); // EEXIST is fine
}

#endif //FRANKENRADIO_DAEMON_UTILS_H
