# File: fake_bluez.py
# Written by: Angel Hernandez
# Description: A stand-in for BlueZ on a private D-Bus, for testing without Bluetooth hardware
#
# Copyright (c) 2025-2026 Angel Hernandez
# Licensed under the MIT License. See LICENSE in the repository root for details.

"""
A stand-in for BlueZ, for testing the FrankenRadio daemon and the SNN without Bluetooth
hardware (Linux only: it needs dbus-daemon and `pip install dbus-fast`).

It owns the name org.bluez on a private D-Bus, answers the adapter calls the daemon makes
(SetDiscoveryFilter, StartDiscovery, StopDiscovery), and while discovery is on it plays the
simulated room from events.py as real BlueZ signals: InterfacesAdded when a device first
appears, then PropertiesChanged with a new RSSI. It prints which 5-second windows are
"empty" and which are "motion", so you can compare them with infer.py's predictions.

    dbus-daemon --session --fork --print-address    # prints an address, e.g. unix:path=/tmp/dbus-XYZ,...
    export DBUS_SYSTEM_BUS_ADDRESS='<that address>' # the daemon then uses this bus instead of the real one
    python fake_bluez.py &
    sudo -E ../../cplusplus/daemon/build/frankenRadio_daemon   # or run it as your user with socket paths
"""

import argparse
import asyncio
import random
import time

from dbus_fast import BusType, Message, MessageType, Variant
from dbus_fast.aio import MessageBus
from dbus_fast.service import PropertyAccess, ServiceInterface, dbus_property, method

from events import LABELS, MockBleEnvironment, hash_device

ADAPTER_PATH = "/org/bluez/hci0"
DEVICE_IFACE = "org.bluez.Device1"
ROOM_NAMES = ["Living Room TV", "Kitchen Speaker", "Fridge", "Laptop", "Smart Bulb", "Printer"]


class Device(ServiceInterface):
    """A device object, so the daemon's list_devices / resolve_devices (GetManagedObjects) see it.
    Passers-by have no name, like most BLE advertisers."""

    def __init__(self, address: str, name: str):
        """Create a device object.

        Args:
            address: The device address.
            name: The device name, or "" for none.
        """
        super().__init__(DEVICE_IFACE)
        # Not self.name: ServiceInterface keeps the interface name there
        self.device_address, self.device_name = address, name

    @dbus_property(access=PropertyAccess.READ)
    def Address(self) -> "s":
        """The device address (D-Bus property)."""
        return self.device_address

    @dbus_property(access=PropertyAccess.READ)
    def Name(self) -> "s":
        """The device name (D-Bus property)."""
        return self.device_name


class FakeRoom:
    """Plays the simulated room as BlueZ signals while discovery is on."""
    def __init__(self, bus: MessageBus, seed: int, window: float):
        """Create the room.

        Args:
            bus: The D-Bus connection that owns org.bluez.
            seed: Random seed for the room and the window labels.
            window: Window length in seconds.
        """
        self.bus = bus
        self.rng = random.Random(seed)
        self.room = MockBleEnvironment(num_devices=6, seed=seed)
        self.addresses = {hash_device(d.address): d.address for d in self.room.devices}
        self.names = {d.address: ROOM_NAMES[i % len(ROOM_NAMES)] for i, d in enumerate(self.room.devices)}
        self.window = window
        self.seen: set[str] = set()
        self.task: asyncio.Task | None = None

    def start(self):
        """Start playing the room, if it isn't already."""
        if self.task is None:
            self.task = asyncio.get_running_loop().create_task(self.play())

    def stop(self):
        """Stop playing the room."""
        if self.task is not None:
            self.task.cancel()
            self.task = None

    def address(self, dev: str) -> str:
        # Simulated passers-by only have a hash: turn it into a MAC-like address
        """Get the address for a simulated device id.

        Args:
            dev: The device's id from the simulator.

        Returns:
            Its address; passers-by get a MAC-like address made from the id.
        """
        return self.addresses.get(dev) or ":".join(dev[i:i + 2] for i in range(0, 12, 2)).upper()

    async def play(self):
        """Play random empty / motion windows in real time, printing each window's label."""
        start = time.time()
        for n in range(10 ** 9):
            t0 = n * self.window
            label = self.rng.choice(list(LABELS))
            print(f"[fake-bluez] window {n:3d} at {time.strftime('%H:%M:%S', time.localtime(start + t0))}: "
                  f"{LABELS[label]}", flush=True)
            for e in self.room.window(label, self.window, t0):
                await asyncio.sleep(max(0.0, start + e.t - time.time()))
                await self.emit(self.address(e.dev), e.rssi)

    async def emit(self, address: str, rssi: int):
        """Send one reading as BlueZ would: InterfacesAdded the first time, then PropertiesChanged.

        Args:
            address: The device address.
            rssi: Signal strength in dBm.
        """
        path = f"{ADAPTER_PATH}/dev_{address.replace(':', '_')}"
        if path not in self.seen:
            self.seen.add(path)
            self.bus.export(path, Device(address, self.names.get(address, "")))
            msg = Message(message_type=MessageType.SIGNAL, path="/", interface="org.freedesktop.DBus.ObjectManager",
                          member="InterfacesAdded", signature="oa{sa{sv}}",
                          body=[path, {DEVICE_IFACE: {"Address": Variant("s", address), "RSSI": Variant("n", rssi)}}])
        else:
            msg = Message(message_type=MessageType.SIGNAL, path=path, interface="org.freedesktop.DBus.Properties",
                          member="PropertiesChanged", signature="sa{sv}as",
                          body=[DEVICE_IFACE, {"RSSI": Variant("n", rssi)}, []])
        await self.bus.send(msg)


class Adapter(ServiceInterface):
    """The org.bluez.Adapter1 interface on /org/bluez/hci0."""
    def __init__(self, room: FakeRoom):
        """Create the adapter.

        Args:
            room: The room to play during discovery.
        """
        super().__init__("org.bluez.Adapter1")
        self.room = room

    @method()
    def SetDiscoveryFilter(self, properties: "a{sv}"):
        """Accept a discovery filter and print it.

        Args:
            properties: The filter, e.g. {"DuplicateData": True}.
        """
        print(f"[fake-bluez] SetDiscoveryFilter {{{', '.join(f'{k}={v.value}' for k, v in properties.items())}}}",
              flush=True)

    @method()
    def StartDiscovery(self):
        """Start discovery: the room starts playing."""
        print("[fake-bluez] StartDiscovery", flush=True)
        self.room.start()

    @method()
    def StopDiscovery(self):
        """Stop discovery: the room stops playing."""
        print("[fake-bluez] StopDiscovery", flush=True)
        self.room.stop()


async def main():
    """Connect to the bus in DBUS_SYSTEM_BUS_ADDRESS, own org.bluez and serve until stopped."""
    parser = argparse.ArgumentParser()
    parser.add_argument("--seed", type=int, default=11)
    parser.add_argument("--window", type=float, default=5.0)
    args = parser.parse_args()

    bus = await MessageBus(bus_type=BusType.SYSTEM).connect()  # honours DBUS_SYSTEM_BUS_ADDRESS
    room = FakeRoom(bus, args.seed, args.window)
    bus.export(ADAPTER_PATH, Adapter(room))
    await bus.request_name("org.bluez")
    print("[fake-bluez] ready: owns org.bluez", flush=True)
    await asyncio.Event().wait()


if __name__ == "__main__":
    asyncio.run(main())
