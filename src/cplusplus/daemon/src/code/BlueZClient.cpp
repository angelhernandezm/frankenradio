/*
  File: BluezClient.cpp
  Written by: Angel Hernandez
  Description: BlueZ CLient (Integration with bluetooth) - Implementation
*/

#include <iostream>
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

std::string BluezClient::startDiscovery() {
    auto reply = DbusCore::call(sys, Bus, AdapterPath.c_str(), IFaceAdapter, DiscoveryMethodName);
    dbus_message_unref(reply);
    return JsonHelper::jsonKV({{Status, Ok}});
}

std::string BluezClient::stopDiscovery() {
    auto reply = DbusCore::call(sys, Bus, AdapterPath.c_str(), IFaceAdapter, StopDiscoveryMethodName);
    dbus_message_unref(reply);
    return JsonHelper::jsonKV({{Status, Ok}});
}

std::string BluezClient::listDevices() {
    auto reply = DbusCore::call(sys, Bus, ListDevicesPath, IFaceObjectManager, GetManagedObjectMethodName);
    std::vector<std::map<std::string, std::string> > devs;
    DBusMessageIter iter;
    dbus_message_iter_init(reply, &iter);
    if (dbus_message_iter_get_arg_type(&iter) == DBUS_TYPE_ARRAY) {
        DBusMessageIter dictIter;
        dbus_message_iter_recurse(&iter, &dictIter);
        while (dbus_message_iter_get_arg_type(&dictIter) == DBUS_TYPE_DICT_ENTRY) {
            DBusMessageIter dictEntry;
            dbus_message_iter_recurse(&dictIter, &dictEntry);
            // key: object path
            if (dbus_message_iter_get_arg_type(&dictEntry) != DBUS_TYPE_OBJECT_PATH) {
                dbus_message_iter_next(&dictIter);
                continue;
            }
            const char *objPath;
            dbus_message_iter_get_basic(&dictEntry, &objPath);
            dbus_message_iter_next(&dictEntry);
            // value: interfaces and properties
            if (dbus_message_iter_get_arg_type(&dictEntry) != DBUS_TYPE_ARRAY) {
                dbus_message_iter_next(&dictIter);
                continue;
            }
            DBusMessageIter ifacesIter;
            dbus_message_iter_recurse(&dictEntry, &ifacesIter);
            bool isDevice = false;
            std::string addr, name;
            while (dbus_message_iter_get_arg_type(&ifacesIter) == DBUS_TYPE_DICT_ENTRY) {
                DBusMessageIter ifaceEntry;
                dbus_message_iter_recurse(&ifacesIter, &ifaceEntry);
                // iface name
                if (dbus_message_iter_get_arg_type(&ifaceEntry) != DBUS_TYPE_STRING) {
                    dbus_message_iter_next(&ifacesIter);
                    continue;
                }
                const char *ifaceName;
                dbus_message_iter_get_basic(&ifaceEntry, &ifaceName);
                dbus_message_iter_next(&ifaceEntry);
                // props
                if (dbus_message_iter_get_arg_type(&ifaceEntry) != DBUS_TYPE_ARRAY) {
                    dbus_message_iter_next(&ifacesIter);
                    continue;
                }
                DBusMessageIter propsIter;
                dbus_message_iter_recurse(&ifaceEntry, &propsIter);
                if (ifaceName && std::string(ifaceName) == IFaceConnect) {
                    isDevice = true;
                    while (dbus_message_iter_get_arg_type(&propsIter) == DBUS_TYPE_DICT_ENTRY) {
                        DBusMessageIter propEntry;
                        dbus_message_iter_recurse(&propsIter, &propEntry);
                        if (dbus_message_iter_get_arg_type(&propEntry) != DBUS_TYPE_STRING) {
                            dbus_message_iter_next(&propsIter);
                            continue;
                        }
                        const char *key;
                        dbus_message_iter_get_basic(&propEntry, &key);
                        dbus_message_iter_next(&propEntry); // variant
                        if (dbus_message_iter_get_arg_type(&propEntry) != DBUS_TYPE_VARIANT) {
                            dbus_message_iter_next(&propsIter);
                            continue;
                        }
                        DBusMessageIter varIter;
                        dbus_message_iter_recurse(&propEntry, &varIter);
                        if (key && std::string(key) == ClientAddress && dbus_message_iter_get_arg_type(&varIter) ==
                            DBUS_TYPE_STRING) {
                            const char *v;
                            dbus_message_iter_get_basic(&varIter, &v);
                            addr = v ? v : EmptyString;
                        } else if (key && std::string(key) == ClientName && dbus_message_iter_get_arg_type(&varIter) ==
                                   DBUS_TYPE_STRING) {
                            const char *v;
                            dbus_message_iter_get_basic(&varIter, &v);
                            name = v ? v : EmptyString;
                        }
                        dbus_message_iter_next(&propsIter);
                    }
                }
                dbus_message_iter_next(&ifacesIter);
            }
            if (isDevice) {
                devs.push_back({
                    {JsonPath, objPath ? objPath : EmptyString},
                    {JsonAddress, addr},
                    {JsonName, name}
                });
            }
            dbus_message_iter_next(&dictIter);
        }
    }
    dbus_message_unref(reply);

    return JsonHelper::jsonArr(devs);
}

std::string BluezClient::connect(const std::string &devicePath) {
    auto reply = DbusCore::call(sys, Bus, devicePath.c_str(), IFaceAdapter, ConnectMethodName);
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
