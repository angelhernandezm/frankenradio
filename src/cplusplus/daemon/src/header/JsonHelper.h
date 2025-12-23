/*
  File: JsonHelper.h
  Written by: Angel Hernandez
  Description: JSON Helper functions - Declaration
*/

#ifndef FRANKENRADIO_DAEMON_JSONHELPER_H
#define FRANKENRADIO_DAEMON_JSONHELPER_H

#pragma once

#include <string>
#include <map>
#include <vector>

class JsonHelper {
public:
    static std::string jsonEscape(const std::string &s);

    static std::string jsonKV(const std::map<std::string, std::string> &kv);

    static std::string jsonArr(const std::vector<std::map<std::string, std::string> > &arr);
};


#endif //FRANKENRADIO_DAEMON_JSONHELPER_H
