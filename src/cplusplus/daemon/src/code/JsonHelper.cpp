/*
  File: JsonHelper.cpp
  Written by: Angel Hernandez
  Description: JSON helper functions - Implementation

  Copyright (c) 2025-2026 Angel Hernandez
  Licensed under the MIT License. See LICENSE in the repository root for details.
*/

#include "../header/JsonHelper.h"

/// <summary>
/// Escapes quotes, backslashes and control characters for use inside a JSON string.
/// </summary>
/// <param name="s">The raw text.</param>
/// <returns>The escaped text, without surrounding quotes.</returns>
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

/// <summary>
/// Builds a JSON object whose values are all strings.
/// </summary>
/// <param name="kv">The keys and values.</param>
/// <returns>A JSON object, e.g. <c>{"status":"ok"}</c>.</returns>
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

/// <summary>
/// Builds a JSON array of string-valued objects.
/// </summary>
/// <param name="arr">One map per object.</param>
/// <returns>A JSON array of objects.</returns>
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
