/*
  File: BlueZClient.cpp
  Written by: Angel Hernandez
  Description: BlueZ client (integration with Bluetooth through D-Bus) - Implementation

  Copyright (c) 2025-2026 Angel Hernandez
  Licensed under the MIT License. See LICENSE in the repository root for details.
*/

#include <cstdint>
#include <iostream>
#include <string.h>
#include "../header/JsonHelper.h"
#include "../header/BluezClient.h"
#include "../header/DbusCore.h"

/// <summary>
/// Connects to the system D-Bus, where BlueZ publishes its API.
/// </summary>
/// <exception cref="std::runtime_error">Thrown when the system D-Bus is unreachable.</exception>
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

/// <summary>
/// Releases the D-Bus connection.
/// </summary>
BluezClient::~BluezClient() {
    if (sys) {
        dbus_connection_unref(sys);
        sys = nullptr;
    }
}

/// <summary>
/// Asks BlueZ to report every advertisement (DuplicateData) during discovery.
/// </summary>
/// <remarks>
/// With a discovery filter set, BlueZ also reports small RSSI changes, which the event stream needs.
/// If the call fails, discovery still works with BlueZ's defaults, just with fewer RSSI updates.
/// </remarks>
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

/// <summary>
/// Starts Bluetooth discovery on the adapter (hci0), after setting the discovery filter.
/// </summary>
/// <returns>JSON <c>{"status":"ok"}</c>.</returns>
/// <exception cref="std::runtime_error">Thrown when BlueZ rejects the call.</exception>
std::string BluezClient::startDiscovery() {
    setDiscoveryFilter();
    auto reply = DbusCore::call(sys, Bus, AdapterPath.c_str(), IFaceAdapter, DiscoveryMethodName);
    dbus_message_unref(reply);
    return JsonHelper::jsonKV({{Status, Ok}});
}

/// <summary>
/// Stops Bluetooth discovery on the adapter (hci0).
/// </summary>
/// <returns>JSON <c>{"status":"ok"}</c>.</returns>
/// <exception cref="std::runtime_error">Thrown when BlueZ rejects the call.</exception>
std::string BluezClient::stopDiscovery() {
    auto reply = DbusCore::call(sys, Bus, AdapterPath.c_str(), IFaceAdapter, StopDiscoveryMethodName);
    dbus_message_unref(reply);
    return JsonHelper::jsonKV({{Status, Ok}});
}

/// <summary>
/// Reads the object path of a GetManagedObjects entry and moves the iterator past it.
/// </summary>
/// <param name="dictEntry">Iterator positioned at the entry's object path.</param>
/// <returns>The object path, or an empty string if the entry has none.</returns>
std::string BluezClient::getObjectPath(DBusMessageIter* dictEntry) {
    if (dbus_message_iter_get_arg_type(dictEntry) != DBUS_TYPE_OBJECT_PATH)
        return {};

    const char* path = nullptr;
    dbus_message_iter_get_basic(dictEntry, &path);
    dbus_message_iter_next(dictEntry);

    return path ? path : EmptyString;
}

/// <summary>
/// Checks whether an interface entry is org.bluez.Device1, moving the iterator past its name.
/// </summary>
/// <param name="ifaceEntry">Iterator positioned at the interface name.</param>
/// <returns><c>true</c> for a Bluetooth device interface.</returns>
bool BluezClient::isDeviceInterface(DBusMessageIter* ifaceEntry) {
    if (dbus_message_iter_get_arg_type(ifaceEntry) != DBUS_TYPE_STRING)
        return false;

    const char* ifaceName = nullptr;
    dbus_message_iter_get_basic(ifaceEntry, &ifaceName);
    dbus_message_iter_next(ifaceEntry);

    return ifaceName && std::string(ifaceName) == IFaceConnect;
}

/// <summary>
/// Reads a device's Address and Name from its property dictionary.
/// </summary>
/// <param name="propsIter">Iterator over the device's a{sv} properties.</param>
/// <param name="addr">Receives the device address, if present.</param>
/// <param name="name">Receives the device name, if present.</param>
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

/// <summary>
/// Lists every device BlueZ knows about, named or not.
/// </summary>
/// <returns>One map per device with its path, address and name (empty when the device has none).</returns>
/// <exception cref="std::runtime_error">Thrown when the GetManagedObjects call fails.</exception>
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

/// <summary>
/// Lists the devices that have a name, for the web app's List Devices command.
/// </summary>
/// <returns>JSON array of <c>{"path","address","name"}</c> objects.</returns>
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

/// <summary>
/// Turns event-stream ids back into device names and addresses.
/// </summary>
/// <param name="idPaths">Pairs of (event-stream id, BlueZ device path), as remembered by EventStreamer.</param>
/// <returns>JSON array of <c>{"dev","address","name"}</c> objects, one per id. Address and name are empty for devices BlueZ has forgotten.</returns>
/// <remarks>
/// Names only travel over the local command socket, never in the event stream or recordings.
/// </remarks>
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

/// <summary>
/// Connects to a Bluetooth device.
/// </summary>
/// <param name="devicePath">The device's BlueZ object path, e.g. /org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF.</param>
/// <returns>JSON <c>{"status":"ok"}</c>.</returns>
/// <exception cref="std::runtime_error">Thrown when BlueZ cannot connect.</exception>
std::string BluezClient::connect(const std::string &devicePath) {
    auto reply = DbusCore::call(sys, Bus, devicePath.c_str(), IFaceConnect, ConnectMethodName);
    dbus_message_unref(reply);

    return JsonHelper::jsonKV({{Status, Ok}});
}

/// <summary>
/// Reads the value of a GATT characteristic.
/// </summary>
/// <param name="charPath">The characteristic's BlueZ object path.</param>
/// <returns>JSON <c>{"value_hex":"..."}</c> with the value as hexadecimal.</returns>
/// <exception cref="std::runtime_error">Thrown when the read fails.</exception>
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

/// <summary>
/// Writes a value to a GATT characteristic.
/// </summary>
/// <param name="charPath">The characteristic's BlueZ object path.</param>
/// <param name="hex">The bytes to write, as hexadecimal (e.g. 0A1B).</param>
/// <returns>JSON <c>{"status":"ok"}</c>.</returns>
/// <exception cref="std::runtime_error">Thrown when the hex string has an odd length or the write fails.</exception>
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
