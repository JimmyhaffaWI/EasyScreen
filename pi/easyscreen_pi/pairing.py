"""A short-lived BlueZ Just Works agent scoped to the one display being paired.

Bleak uses its own D-Bus connection, so BlueZ needs a default agent during Pair().
Never leave an unattended global agent accepting other devices' requests.
"""
from contextlib import asynccontextmanager


@asynccontextmanager
async def agent(address):
    from dbus_fast import BusType, DBusError
    from dbus_fast.aio import MessageBus
    from dbus_fast.service import ServiceInterface, method

    target = "/dev_" + address.upper().replace(":", "_")
    path = "/org/easyscreen/PairingAgent"

    class Agent(ServiceInterface):
        def __init__(self):
            super().__init__("org.bluez.Agent1")

        def check(self, device):
            if not device.startswith("/org/bluez/hci") or not device.endswith(target):
                raise DBusError("org.bluez.Error.Rejected", "Not the selected EasyScreen display")

        @method()
        def Release(self):
            pass

        @method()
        def Cancel(self):
            pass

        @method()
        def RequestAuthorization(self, device: 'o'):
            self.check(device)

        @method()
        def RequestConfirmation(self, device: 'o', passkey: 'u'):
            self.check(device)

        @method()
        def AuthorizeService(self, device: 'o', uuid: 's'):
            self.check(device)

        @method()
        def RequestPinCode(self, device: 'o') -> 's':
            raise DBusError("org.bluez.Error.Rejected", "Only Just Works pairing is supported")

        @method()
        def RequestPasskey(self, device: 'o') -> 'u':
            raise DBusError("org.bluez.Error.Rejected", "Only Just Works pairing is supported")

    bus = await MessageBus(bus_type=BusType.SYSTEM).connect()
    registered = False
    try:
        intro = await bus.introspect("org.bluez", "/org/bluez")
        manager = bus.get_proxy_object("org.bluez", "/org/bluez", intro).get_interface("org.bluez.AgentManager1")
        bus.export(path, Agent())
        await manager.call_register_agent(path, "NoInputNoOutput")
        registered = True
        await manager.call_request_default_agent(path)
        yield
    finally:
        if registered:
            try:
                await manager.call_unregister_agent(path)
            except DBusError:
                pass
        bus.disconnect()
