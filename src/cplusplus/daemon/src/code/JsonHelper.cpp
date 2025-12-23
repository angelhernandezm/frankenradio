/*
  File: JsonHelper.cpp
  Written by: Angel Hernandez
  Description: JSON Helper functions - Implementation
*/
#include "../header/JsonHelper.h"

std::string JsonHelper::jsonEscape(const std::string &s) {
    std::string o; o.reserve(s.size()+8);
    for (char c: s) {
        switch (c) {
            case '\"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            default: o += c; break;
        }
    }

    return o;
}

std::string JsonHelper::jsonKV(const std::map<std::string,std::string> &kv) {
    std::string out = "{";
    bool first=true;
    for (auto &p: kv) {
        if (!first) out += ",";
        first=false;
        out += "\""+jsonEscape(p.first)+"\":\""+jsonEscape(p.second)+"\"";
    }
    out += "}";

    return out;
}

std::string JsonHelper::jsonArr(const std::vector<std::map<std::string,std::string>> &arr) {
    std::string out = "[";
    bool first=true;
    for (auto &m: arr) {
        if (!first) out += ",";
        first=false;
        out += jsonKV(m);
    }
    out += "]";

    return out;
}