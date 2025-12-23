#include "../header/DBusConn.h"
#include "../header/DbusCore.h"
#include "../header/Constants.h"

void DbusCore::checkReplyError(DBusError *err) {
    if (dbus_error_is_set(err)) {
        std::string msg = DBusError_ + std::string(err->message);
        dbus_error_free(err);

        throw std::runtime_error(msg);
    }
}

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

// Helper to extract string array (object paths, etc.)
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
