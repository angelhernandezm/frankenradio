/*
  File: BluezClient.cpp
  Written by: Angel Hernandez
  Description: BlueZ CLient (Integration with bluetooth) - Implementation
*/

#include <cstdint>
#include <iostream>
#include <string.h>
#include "../header/JsonHelper.h"
#include "../header/BluezClient.h"
#include "../header/DbusCore.h"

BluezClient::BluezClient() {
    DBusError err;
    dbus_error_init(&err);
    sys = dbus_bus_get(DBUS_BUS_SYSTEM, &err);

    if (dbus_error_is_set(&err)) {
        std::cerr << DbusConnectionError << err.message << "\n";
        dbus_error_free(&err);
        sys = nullptr;
    }

    if (!sys)
        throw std::runtime_error(UnableToConnectToDBus);
}

BluezClient::~BluezClient() {
    if (sys) {
        dbus_connection_unref(sys);
        sys = nullptr;
    }
}

// Asks BlueZ to report every advertisement (DuplicateData). With a discovery filter set, BlueZ
// also reports small RSSI changes, which the event stream needs. If it fails, discovery still
// works with BlueZ's defaults, just with fewer RSSI updates.
void BluezClient::setDiscoveryFilter() {
    auto fill = [](DBusMessage *msg) {
        DBusMessageIter iter, dict, entry, variant;
        const char *key = DuplicateDataFilter;
        dbus_bool_t enabled = TRUE;
        dbus_message_iter_init_append(msg, &iter);
        dbus_message_iter_open_container(&iter, DBUS_TYPE_ARRAY, ContainedSignature, &dict);
        dbus_message_iter_open_container(&dict, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
        dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
        dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, DBUS_TYPE_BOOLEAN_AS_STRING, &variant);
        dbus_message_iter_append_basic(&variant, DBUS_TYPE_BOOLEAN, &enabled);
        dbus_message_iter_close_container(&entry, &variant);
        dbus_message_iter_close_container(&dict, &entry);
        dbus_message_iter_close_container(&iter, &dict);
    };

    try {
        auto reply = DbusCore::call(sys, Bus, AdapterPath.c_str(), IFaceAdapter, SetDiscoveryFilterMethodName, fill);
        dbus_message_unref(reply);
    } catch (const std::exception &e) {
        std::cerr << "[daemon] SetDiscoveryFilter failed, using BlueZ defaults: " << e.what() << "\n";
    }
}

std::string BluezClient::startDiscovery() {
    setDiscoveryFilter();
    auto reply = DbusCore::call(sys, Bus, AdapterPath.c_str(), IFaceAdapter, DiscoveryMethodName);
    dbus_message_unref(reply);
    return JsonHelper::jsonKV({{Status, Ok}});
}

std::string BluezClient::stopDiscovery() {
    auto reply = DbusCore::call(sys, Bus, AdapterPath.c_str(), IFaceAdapter, StopDiscoveryMethodName);
    dbus_message_unref(reply);
    return JsonHelper::jsonKV({{Status, Ok}});
}

std::string BluezClient::getObjectPath(DBusMessageIter* dictEntry) {
    if (dbus_message_iter_get_arg_type(dictEntry) != DBUS_TYPE_OBJECT_PATH)
        return {};

    const char* path = nullptr;
    dbus_message_iter_get_basic(dictEntry, &path);
    dbus_message_iter_next(dictEntry);

    return path ? path : EmptyString;
}

bool BluezClient::isDeviceInterface(DBusMessageIter* ifaceEntry) {
    if (dbus_message_iter_get_arg_type(ifaceEntry) != DBUS_TYPE_STRING)
        return false;

    const char* ifaceName = nullptr;
    dbus_message_iter_get_basic(ifaceEntry, &ifaceName);
    dbus_message_iter_next(ifaceEntry);

    return ifaceName && std::string(ifaceName) == IFaceConnect;
}

void BluezClient::extractDeviceProps(DBusMessageIter* propsIter, std::string& addr, std::string& name) {
    while (dbus_message_iter_get_arg_type(propsIter) == DBUS_TYPE_DICT_ENTRY) {
        DBusMessageIter propEntry;
        dbus_message_iter_recurse(propsIter, &propEntry);

        if (dbus_message_iter_get_arg_type(&propEntry) != DBUS_TYPE_STRING) {
            dbus_message_iter_next(propsIter);
            continue;
        }

        const char* key = nullptr;
        dbus_message_iter_get_basic(&propEntry, &key);
        dbus_message_iter_next(&propEntry);

        if (dbus_message_iter_get_arg_type(&propEntry) != DBUS_TYPE_VARIANT) {
            dbus_message_iter_next(propsIter);
            continue;
        }

        DBusMessageIter varIter;
        dbus_message_iter_recurse(&propEntry, &varIter);

        if (key && std::string(key) == ClientAddress &&
            dbus_message_iter_get_arg_type(&varIter) == DBUS_TYPE_STRING) {

            const char* v = nullptr;
            dbus_message_iter_get_basic(&varIter, &v);
            addr = v ? v : EmptyString;

            } else if (key && std::string(key) == ClientName &&
                       dbus_message_iter_get_arg_type(&varIter) == DBUS_TYPE_STRING) {

                const char* v = nullptr;
                dbus_message_iter_get_basic(&varIter, &v);
                name = v ? v : EmptyString;
            }

        dbus_message_iter_next(propsIter);
    }
}

// Every device BlueZ knows about (named or not): path, address and name
std::vector<std::map<std::string, std::string>> BluezClient::managedDevices() {
    DBusMessageIter iter;
    std::vector<std::map<std::string, std::string>> devs;
    auto reply = DbusCore::call(sys, Bus, ListDevicesPath, IFaceObjectManager, GetManagedObjectMethodName);
    dbus_message_iter_init(reply, &iter);

    if (dbus_message_iter_get_arg_type(&iter) != DBUS_TYPE_ARRAY) {
        dbus_message_unref(reply);
        return devs;
    }

    DBusMessageIter dictIter;
    dbus_message_iter_recurse(&iter, &dictIter);

    while (dbus_message_iter_get_arg_type(&dictIter) == DBUS_TYPE_DICT_ENTRY) {
        DBusMessageIter dictEntry;
        dbus_message_iter_recurse(&dictIter, &dictEntry);

        // Extract object path
        std::string objPath = getObjectPath(&dictEntry);
        if (objPath.empty()) {
            dbus_message_iter_next(&dictIter);
            continue;
        }

        // Extract interfaces
        DBusMessageIter ifaceIter;
        dbus_message_iter_recurse(&dictEntry, &ifaceIter);
        auto isDevice = false;
        std::string addr, name;

        while (dbus_message_iter_get_arg_type(&ifaceIter) == DBUS_TYPE_DICT_ENTRY) {
            DBusMessageIter ifaceEntry;
            dbus_message_iter_recurse(&ifaceIter, &ifaceEntry);

            if (isDeviceInterface(&ifaceEntry)) {
                DBusMessageIter propsIter;
                dbus_message_iter_recurse(&ifaceEntry, &propsIter);
                extractDeviceProps(&propsIter, addr, name);
                isDevice = true;
            }

            dbus_message_iter_next(&ifaceIter);
        }

        if (isDevice) {
            devs.push_back({
                {JsonPath, objPath},
                {JsonAddress, addr},
                {JsonName, name}
            });
        }
        dbus_message_iter_next(&dictIter);
    }

    dbus_message_unref(reply);

    return devs;
}

std::string BluezClient::listDevices() {
    auto devCount = 0;
    std::vector<std::map<std::string, std::string>> devs;

    for (auto &dev : managedDevices()) {
        auto &name = dev[JsonName];

        if (!name.empty()) {
            std::cerr << "Device found count: " << ++devCount  <<  "- Name: " << name  << "\n";
            devs.push_back(dev);
        }
    }

    return JsonHelper::jsonArr(devs);
}

// Names and addresses for event-stream ids, given each id's device path (from EventStreamer)
std::string BluezClient::resolveDevices(const std::vector<std::pair<std::string, std::string>> &idPaths) {
    std::map<std::string, std::map<std::string, std::string>> byPath;
    std::vector<std::map<std::string, std::string>> out;

    for (auto &dev : managedDevices())
        byPath[dev[JsonPath]] = dev;

    for (auto &[id, path] : idPaths) {
        auto it = byPath.find(path);
        // BlueZ forgets devices it hasn't heard from for a while: report them without a name
        out.push_back({
            {JsonDev, id},
            {JsonAddress, it != byPath.end() ? it->second[JsonAddress] : EmptyString},
            {JsonName, it != byPath.end() ? it->second[JsonName] : EmptyString}
        });
    }

    return JsonHelper::jsonArr(out);
}

std::string BluezClient::connect(const std::string &devicePath) {
    auto reply = DbusCore::call(sys, Bus, devicePath.c_str(), IFaceConnect, ConnectMethodName);
    dbus_message_unref(reply);

    return JsonHelper::jsonKV({{Status, Ok}});
}

std::string BluezClient::gattRead(const std::string &charPath) {
    auto fill = [](DBusMessage *msg) {
        DBusMessageIter iter;
        dbus_message_iter_init_append(msg, &iter);
        DBusMessageIter dict;
        dbus_message_iter_open_container(&iter, DBUS_TYPE_ARRAY, ContainedSignature, &dict);
        dbus_message_iter_close_container(&iter, &dict); // empty options
    };
    auto reply = DbusCore::call(sys, Bus, charPath.c_str(), IFaceRead, ReadMethodName, fill);
    std::string hex;
    DBusMessageIter it;
    dbus_message_iter_init(reply, &it);
    if (dbus_message_iter_get_arg_type(&it) == DBUS_TYPE_ARRAY) {
        DBusMessageIter sub;
        dbus_message_iter_recurse(&it, &sub);
        while (dbus_message_iter_get_arg_type(&sub) == DBUS_TYPE_BYTE) {
            uint8_t b;
            dbus_message_iter_get_basic(&sub, &b);
            char buf[3];
            snprintf(buf, sizeof(buf), "%02X", b);
            hex += buf;
            dbus_message_iter_next(&sub);
        }
    }
    dbus_message_unref(reply);
    return JsonHelper::jsonKV({{ValueHex, hex}});
}

std::string BluezClient::gattWrite(const std::string &charPath, const std::string &hex) {
    std::vector<uint8_t> bytes;
    if (hex.size() % 2 != 0)
        throw std::runtime_error(InvalidHexLength);

    for (auto i = 0; i < hex.size(); i += 2) {
        auto b = (uint8_t) strtoul(hex.substr(i, 2).c_str(), nullptr, 16);
        bytes.push_back(b);
    }

    auto fill = [&](DBusMessage *msg) {
        DBusMessageIter iter;
        dbus_message_iter_init_append(msg, &iter);
        DBusMessageIter arr;
        dbus_message_iter_open_container(&iter, DBUS_TYPE_ARRAY, ContainedSignatureY, &arr);
        for (auto b: bytes) dbus_message_iter_append_basic(&arr, DBUS_TYPE_BYTE, &b);
        dbus_message_iter_close_container(&iter, &arr);
        DBusMessageIter dict;
        dbus_message_iter_open_container(&iter, DBUS_TYPE_ARRAY, ContainedSignature, &dict);
        dbus_message_iter_close_container(&iter, &dict);
    };
    auto reply = DbusCore::call(sys, Bus, charPath.c_str(), IFaceRead, WriteMethodName, fill);
    dbus_message_unref(reply);
    return JsonHelper::jsonKV({{Status, Ok}});
}
