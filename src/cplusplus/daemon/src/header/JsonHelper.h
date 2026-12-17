/*
  File: JsonHelper.h
  Written by: Angel Hernandez
  Description: JSON helper functions - Declaration

  Copyright (c) 2025-2026 Angel Hernandez
  Licensed under the MIT License. See LICENSE in the repository root for details.
*/

#ifndef FRANKENRADIO_DAEMON_JSONHELPER_H
#define FRANKENRADIO_DAEMON_JSONHELPER_H

#pragma once

#include <string>
#include <map>
#include <vector>

/// <summary>
/// Minimal JSON builders for the daemon's replies (string values only).
/// </summary>
class JsonHelper {
public:
    static std::string jsonEscape(const std::string &s);

    static std::string jsonKV(const std::map<std::string, std::string> &kv);

    static std::string jsonArr(const std::vector<std::map<std::string, std::string> > &arr);
};


#endif //FRANKENRADIO_DAEMON_JSONHELPER_H
