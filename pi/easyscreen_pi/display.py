"""The Bluetooth link to the EasyScreen display. The Pi box connects like a Spotter does: as a paired (bonded,
encrypted) device writing protocol lines to the Spotter characteristic. The display only advertises while it's linked to
the detector, so "not found" is normal with the car off or the detector unplugged.

Pairing is done once with `easyscreen-pi pair` while the display is in pairing mode (Menu > Pair phone); BlueZ keeps
the bond in /var/lib/bluetooth. After that `easyscreen-pi run` (the service) reconnects by itself."""
import asyncio, logging, os, subprocess, time

from . import protocol
from .pairing import agent as pairing_agent

log = logging.getLogger("display")


def _is_display(name, suffix):
    return bool(name) and name.endswith(suffix)


async def find(cfg, address=None, timeout=10.0):
    from bleak import BleakScanner
    if address:
        return await BleakScanner.find_device_by_address(address, timeout=timeout)
    return await BleakScanner.find_device_by_filter(
        lambda d, ad: _is_display(ad.local_name or d.name, cfg.name_suffix), timeout=timeout)


async def write_lines(client, lines):
    # Safe for every BLE ATT connection, without reading Bleak's unnegotiated MTU property.
    chunk = 20
    for line in lines:
        data = (line + "\n").encode()
        for i in range(0, len(data), chunk):            # the display joins pieces up to the newline
            await asyncio.wait_for(client.write_gatt_char(protocol.CHAR_UUID, data[i:i + chunk], response=True), 10)


class DisplayLink:
    def __init__(self, cfg, snapshot, on_notify=None):
        self.cfg, self.snapshot = cfg, snapshot
        self.on_notify = on_notify or (lambda text: None)   # the display's "V|<speed>|<heading>" lines
        self.q = asyncio.Queue(maxsize=300)
        self.up = False
        self.filling = False                      # sending the first picture: later lines wait their turn in the queue
        self.attempts = self.connections = self.disconnects = 0
        self.connected_at = None
        self.last_duration = None
        self.last_error = ""

    def diagnostics(self):
        return {"attempts": self.attempts, "connections": self.connections, "disconnects": self.disconnects,
                "connected_s": int(time.monotonic() - self.connected_at) if self.connected_at is not None and self.up else None,
                "last_duration_s": self.last_duration, "last_error": self.last_error}

    def send(self, line):
        """Queue a line for the display (from the event loop). Dropped while not connected: a display that connects
        gets the current picture from snapshot() instead, and then whatever changed while that was being sent."""
        if not (self.up or self.filling):
            return
        if self.q.full():
            try:
                self.q.get_nowait()
            except asyncio.QueueEmpty:
                pass
        self.q.put_nowait(line)

    def _address(self):
        return self.cfg.display_address or self.cfg.load_state().get("display", "")

    async def run(self):
        from bleak import BleakClient
        said = None
        while True:
            addr = self._address()
            if not addr:
                if not self.cfg.auto_pair:
                    if said != "unpaired":
                        log.warning("not paired with a display yet: run  sudo easyscreen-pi pair  (display in Menu > Pair phone)")
                        said = "unpaired"
                    await asyncio.sleep(10)
                    continue
                if said != "unpaired":
                    log.info("not paired yet: waiting for a display in pairing mode (on it: Menu > Pair phone)")
                    said = "unpaired"
                if await self._try_pair():
                    said = None
                    continue
                await asyncio.sleep(15)
                continue
            try:
                dev = await find(self.cfg, addr)
            except Exception as e:
                self.last_error = "Bluetooth scan: " + (str(e) or type(e).__name__)
                if said != "bt":
                    log.warning("Bluetooth not ready: %s", e)
                    said = "bt"
                await asyncio.sleep(10)
                continue
            if not dev:
                if said != "away":
                    log.info("display %s not advertising (off, or not linked to the detector yet); still looking", addr)
                    said = "away"
                await asyncio.sleep(3)
                continue
            gone = asyncio.Event()
            connected_at = None
            reason = "connection closed (no Bluetooth reason supplied)"
            retry_delay = 3
            self.attempts += 1

            def disconnected(_client):
                self.up = self.filling = False
                gone.set()

            try:
                async with BleakClient(dev, timeout=15, disconnected_callback=disconnected) as c:
                    if not c.services.get_characteristic(protocol.CHAR_UUID):
                        log.warning("display %s has no Spotter service: update its firmware to EasyScreen 1.3.0 or later", addr)
                        reason = "missing Spotter characteristic"
                        raise RuntimeError(reason)
                    # The first write makes BlueZ encrypt with the saved bond (the characteristic needs it). Retry once:
                    # the display may still be finishing its side of the encryption.
                    while not self.q.empty():
                        self.q.get_nowait()
                    self.filling = True
                    try:
                        await write_lines(c, self.snapshot())
                    except Exception:
                        if gone.is_set() or not c.is_connected:
                            raise
                        await asyncio.sleep(1.5)
                        await write_lines(c, self.snapshot())
                    try:                                  # the detector's speed, once a second (display 1.3.x+)
                        await asyncio.wait_for(c.start_notify(protocol.CHAR_UUID,
                            lambda _ch, data: self.on_notify(bytes(data).decode(errors="replace"))), 10)
                    except Exception as e:
                        log.info("no speed from the display (%s): distance needs a GPS puck", e)
                    if gone.is_set() or not c.is_connected:
                        raise ConnectionError("display disconnected during initialization")
                    self.up, said = True, None
                    self.connected_at = connected_at = time.monotonic()
                    self.connections += 1
                    log.info("linked to display %s (connection %d, previous disconnects %d)",
                             addr, self.connections, self.disconnects)
                    while c.is_connected and not gone.is_set():
                        try:
                            line = await asyncio.wait_for(self.q.get(), 2.0)
                        except asyncio.TimeoutError:
                            continue
                        await write_lines(c, [line])
            except asyncio.CancelledError:
                connected_at = None         # intentional service shutdown is not a lost connection
                raise
            except Exception as e:
                reason = "%s: %s" % (type(e).__name__, str(e)) if str(e) else type(e).__name__
                self.last_error = reason
                if "auth" in reason.lower() or "encrypt" in reason.lower() or "not paired" in reason.lower():
                    log.warning("display refused the link (%s): pair again only if this persists", reason)
                    retry_delay = 20
                elif said != "err:" + reason:
                    log.warning("display link: %s", reason)
                    said = "err:" + reason
                if reason.endswith("missing Spotter characteristic"):
                    retry_delay = 60
            finally:
                self.up = self.filling = False
                self.connected_at = None
                if connected_at is not None:
                    self.disconnects += 1
                    self.last_duration = int(time.monotonic() - connected_at)
                    self.last_error = reason
                    log.info("display link lost after %d s (%s); reconnecting (disconnect %d)",
                             self.last_duration, reason, self.disconnects)
            await asyncio.sleep(retry_delay)


    async def _try_pair(self):
        """Auto-pairing: find a display, try to pair (works only while it's in pairing mode), save it."""
        try:
            dev = await find(self.cfg, None, timeout=10)
        except Exception:
            return False
        if not dev:
            return False
        ok = await pair_with(self.cfg, dev, self.snapshot()[0], quiet=True)
        if ok:
            log.info("paired with display %s (%s)", dev.name, dev.address)
        return ok


def protect_sd():
    """Make the SD card read-only (Raspberry Pi OS overlay file system) and restart. Changes after this are forgotten at
    every restart, so it runs only after the pairing is saved."""
    try:
        if "boot=overlay" in open("/proc/cmdline").read():
            return
    except OSError:
        return
    log.info("protecting the SD card (read-only overlay) and restarting")
    try:
        subprocess.run(["raspi-config", "nonint", "do_overlayfs", "0"], check=True, timeout=300)
        subprocess.run(["systemctl", "reboot"], check=False)
    except Exception as e:
        log.warning("couldn't turn on the read-only overlay: %s (do it by hand: sudo raspi-config nonint do_overlayfs 0)", e)


async def pair_with(cfg, dev, hello_line, quiet=False):
    """Pair with dev (Just Works), check it's an EasyScreen display, say hello, save its address. False on any failure."""
    from bleak import BleakClient
    say = (lambda *a: None) if quiet else print
    try:
        async with pairing_agent(dev.address), BleakClient(dev, timeout=20) as c:
            await c.pair()
            if not c.services.get_characteristic(protocol.CHAR_UUID):
                say("This display has no Spotter service: flash EasyScreen 1.3.0 or later on it first.")
                return False
            await write_lines(c, [hello_line])
    except Exception as e:
        log.warning("pairing %s failed: %s", dev.address, e)
        say("Pairing failed: %s\nIs the display in pairing mode (Menu > Pair phone)? Then try again." % e)
        return False
    st = cfg.load_state()
    st["display"] = dev.address
    cfg.save_state(st)
    if cfg.persist:                                   # BlueZ's side of the pairing, onto the read-only card too
        cfg.persist.sync_dir("/var/lib/bluetooth")
    return True


async def pair(cfg, hello_line, wait_s=150):
    """Find a display in pairing mode, pair (Just Works), say hello, and save its address."""
    from bleak import BleakClient
    print("Looking for the display. On it: make sure it's linked to the detector, then open Menu > Pair phone.")
    dev, waited = None, 0
    while not dev and waited < wait_s:
        dev = await find(cfg, cfg.display_address or None, timeout=10)
        waited += 10
        if not dev:
            print("  not seen yet (%d s)..." % waited)
    if not dev:
        print("No display found. Is it on and linked to the detector? Is the Pi's Bluetooth on (sudo rfkill unblock bluetooth)?")
        return False
    print("Found %s (%s). Pairing..." % (dev.name, dev.address))
    if not await pair_with(cfg, dev, hello_line):
        return False
    print("Paired with %s and saved. The service connects to it by itself from now on." % dev.address)
    return True
