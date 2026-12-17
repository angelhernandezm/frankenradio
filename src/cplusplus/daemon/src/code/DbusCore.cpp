/*
  File: DbusCore.cpp
  Written by: Angel Hernandez
  Description: D-Bus helpers: blocking method calls and reply parsing - Implementation

  Copyright (c) 2025-2026 Angel Hernandez
  Licensed under the MIT License. See LICENSE in the repository root for details.
*/

#include "../header/DBusConn.h"
#include "../header/DbusCore.h"
#include "../header/Constants.h"

/// <summary>
/// Throws if a D-Bus call reported an error, freeing the error first.
/// </summary>
/// <param name="err">The error filled in by the call.</param>
/// <exception cref="std::runtime_error">Thrown with the D-Bus error message when one is set.</exception>
void DbusCore::checkReplyError(DBusError *err) {
    if (dbus_error_is_set(err)) {
        std::string msg = DBusError_ + std::string(err->message);
        dbus_error_free(err);

        throw std::runtime_error(msg);
    }
}

/// <summary>
/// Calls a D-Bus method and waits up to 5 seconds for the reply.
/// </summary>
/// <param name="conn">The D-Bus connection.</param>
/// <param name="bus">Destination bus name, e.g. org.bluez.</param>
/// <param name="path">Object path to call.</param>
/// <param name="iface">Interface that defines the method.</param>
/// <param name="method">Method name.</param>
/// <param name="fill">Optional callback that appends the method's arguments to the message.</param>
/// <returns>The reply message; the caller must release it with dbus_message_unref.</returns>
/// <exception cref="std::runtime_error">Thrown when the message can't be created, the call fails or no reply arrives.</exception>
DBusMessage* DbusCore::call(DBusConnection *conn, const char *bus, const char *path, const char *iface,
                         const char *method, const std::function<void(DBusMessage *)> fill) {
    DBusMessage *msg = dbus_message_new_method_call(bus, path, iface, method);

    if (!msg)
        throw std::runtime_error(FailedToCreateDbusMessage);

    if (fill)
        fill(msg);

    DBusError err;
    dbus_error_init(&err);
    DBusMessage *reply = dbus_connection_send_with_reply_and_block(conn, msg, 5000, &err);
    dbus_message_unref(msg);
    checkReplyError(&err);

    if (!reply)
        throw std::runtime_error(NoReply);

    return reply;
}

/// <summary>
/// Reads an array of object paths from a reply.
/// </summary>
/// <param name="reply">The reply message.</param>
/// <returns>The object paths, or an empty list if the reply holds no such array.</returns>
std::vector<std::string> DbusCore::readArrayOfObjectPaths(DBusMessage *reply) {
    std::vector<std::string> out;
    DBusMessageIter iter;
    dbus_message_iter_init(reply, &iter);
    if (dbus_message_iter_get_arg_type(&iter) != DBUS_TYPE_ARRAY) return out;
    DBusMessageIter sub;
    dbus_message_iter_recurse(&iter, &sub);
    while (dbus_message_iter_get_arg_type(&sub) == DBUS_TYPE_OBJECT_PATH) {
        const char *s;
        dbus_message_iter_get_basic(&sub, &s);
        out.emplace_back(s ? s : EmptyString);
        dbus_message_iter_next(&sub);
    }

    return out;
}
