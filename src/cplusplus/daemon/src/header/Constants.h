/*
  File: Constants.h
  Written by: Angel Hernandez
  Description: Constants used in the application

  Copyright (c) 2025-2026 Angel Hernandez
  Licensed under the MIT License. See LICENSE in the repository root for details.
*/

#ifndef FRANKENRADIO_DAEMON_CONSTANTS_H
#define FRANKENRADIO_DAEMON_CONSTANTS_H

/***************/
/* Common      */
/***************/
inline const char* EmptyString = "";
inline const char* SocketName = "/run/frankenRadio/frankenRadio_daemon.sock";

/***************/
/* BluezClient */
/***************/
inline const char* Bus = "org.bluez";
inline const char* ClientName = "Name";
inline const char* ListDevicesPath = "/";
inline const char* ClientAddress = "Address";
inline const char* ContainedSignatureY = "y";
inline const char* ContainedSignature = "{sv}";
inline const char* ReadMethodName = "ReadValue";
inline const char* ConnectMethodName = "Connect";
inline const char* WriteMethodName = "WriteValue";
inline const char* IFaceConnect = "org.bluez.Device1";
inline const char* IFaceAdapter = "org.bluez.Adapter1";
inline const std::string AdapterPath = "/org/bluez/hci0";
inline const char* DiscoveryMethodName = "StartDiscovery";
inline const char* StopDiscoveryMethodName = "StopDiscovery";
inline const char* IFaceRead = "org.bluez.GattCharacteristic1";
inline const char* GetManagedObjectMethodName = "GetManagedObjects";
inline const char* IFaceObjectManager = "org.freedesktop.DBus.ObjectManager";

/*****************/
/* EventStreamer */
/*****************/
inline const char* EventAdded = "added";
inline const char* EventRssi = "rssi";
inline const char* PropertyRssi = "RSSI";
inline const char* DevicePathMarker = "dev_";
inline const char* DuplicateDataFilter = "DuplicateData";
inline const char* InterfacesAddedSignal = "InterfacesAdded";
inline const char* PropertiesChangedSignal = "PropertiesChanged";
inline const char* IFaceProperties = "org.freedesktop.DBus.Properties";
inline const char* SetDiscoveryFilterMethodName = "SetDiscoveryFilter";
inline const char* EventsSocketFile = "frankenRadio_events.sock"; // created next to the command socket
inline const char* InterfacesAddedMatch = "type='signal',sender='org.bluez',interface='org.freedesktop.DBus.ObjectManager',member='InterfacesAdded'";
inline const char* PropertiesChangedMatch = "type='signal',sender='org.bluez',interface='org.freedesktop.DBus.Properties',member='PropertiesChanged',arg0='org.bluez.Device1'";

/***************/
/* JsonHelper */
/***************/
inline const char* Ok = "ok";
inline const char* JsonHex = "hex";
inline const char* JsonName = "name";
inline const char* Status = "status";
inline const char* JsonPath = "path";
inline const char* ValueHex = "value_hex";
inline const char* JsonAddress = "address";
inline const char* JsonCharPath = "char_path";
inline const char* JsonDev = "dev";
inline const char* JsonIds = "ids";

/***************/
/* Errors      */
/***************/
inline const char* NoReply = "No reply";
inline const char* GenericError = "Error";
inline const char* BindFailed = "bind failed";
inline const char* MissingPath = "missing path";
inline const char* SocketFailed = "socket failed";
inline const std::string DBusError_ = "D-Bus error: ";
inline const char* UnknownCommand = "unknown command";
inline const char* MissingCharPath = "missing char_path";
inline const char* MissingCharPathHex = "missing char_path/hex";
inline const char* InvalidHexLength = "hex length must be even";
inline const char* DbusConnectionError = "DBus connection error: ";
inline const char* FailedToCreateDbusMessage = "Failed to create DBus message";
inline const char* UnableToConnectToDBus = "Failed to connect to system D-Bus";

/*******************/
/* Daemonization   */
/******************/
inline const char* DaemonError = "Daemon error: %s";
inline const char* DaemonName = "frankenRadio_daemon";
inline const char* StopBluetoothDaemon = "Bluetooth daemon stopped";
inline const char* StartBluetoothDaemon = "Starting Bluetooth daemon on %s";

/*****************************/
/* Socket Server Commands   */
/****************************/
inline const char* PingCmd = "cmd=ping";
inline const char* ConnectCmd = "cmd=connect";
inline const char* GattReadCmd = "cmd=gatt_read";
inline const char* GattWriteCmd = "cmd=gatt_write";
inline const char* ListDevicesCmd = "cmd=list_devices";
inline const char* ResolveDevicesCmd = "cmd=resolve_devices";
inline const char* StopDiscoveryCmd = "cmd=stop_discovery";
inline const char* StartDiscoveryCmd = "cmd=start_discovery";

#endif //FRANKENRADIO_DAEMON_CONSTANTS_H
