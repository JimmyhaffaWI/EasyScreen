"""The Bluetooth link to the EasyScreen display. The Pi box connects like a Spotter does: as a paired (bonded,
encrypted) device writing protocol lines to the Spotter characteristic. The display only advertises while it's linked to
the detector, so "not found" is normal with the car off or the detector unplugged.

Pairing is done once with `easyscreen-pi pair` while the display is in pairing mode (Menu > Pair phone); BlueZ keeps
the bond in /var/lib/bluetooth. After that `easyscreen-pi run` (the service) reconnects by itself."""
import asyncio, logging, os, subprocess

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
            await client.write_gatt_char(protocol.CHAR_UUID, data[i:i + chunk], response=True)


class DisplayLink:
    def __init__(self, cfg, snapshot, on_notify=None):
        self.cfg, self.snapshot = cfg, snapshot
        self.on_notify = on_notify or (lambda text: None)   # the display's "V|<speed>|<heading>" lines
        self.q = asyncio.Queue(maxsize=300)
        self.up = False

    def send(self, line):
        """Queue a line for the display (from the event loop). Dropped while not connected: a display that connects
        gets the current picture from snapshot() instead."""
        if not self.up:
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
            try:
                async with BleakClient(dev, timeout=15, disconnected_callback=lambda c: gone.set()) as c:
                    if not c.services.get_characteristic(protocol.CHAR_UUID):
                        log.warning("display %s has no Spotter service: update its firmware to EasyScreen 1.3.0 or later", addr)
                        await asyncio.sleep(60)
                        continue
                    # The first write makes BlueZ encrypt with the saved bond (the characteristic needs it). Retry once:
                    # the display may still be finishing its side of the encryption.
                    try:
                        await write_lines(c, self.snapshot())
                    except Exception:
                        await asyncio.sleep(1.5)
                        await write_lines(c, self.snapshot())
                    while not self.q.empty():
                        self.q.get_nowait()
                    try:                                  # the detector's speed, once a second (display 1.3.x+)
                        await c.start_notify(protocol.CHAR_UUID, lambda _ch, data: self.on_notify(bytes(data).decode(errors="replace")))
                    except Exception as e:
                        log.info("no speed from the display (%s): distance needs a GPS puck", e)
                    self.up, said = True, None
                    log.info("linked to display %s", addr)
                    while c.is_connected and not gone.is_set():
                        try:
                            line = await asyncio.wait_for(self.q.get(), 2.0)
                        except asyncio.TimeoutError:
                            continue
                        await write_lines(c, [line])
            except Exception as e:
                msg = str(e) or type(e).__name__
                if "auth" in msg.lower() or "encrypt" in msg.lower() or "not paired" in msg.lower():
                    log.warning("display refused the link (%s): pair again with  sudo easyscreen-pi pair", msg)
                    await asyncio.sleep(20)
                elif said != "err:" + msg:
                    log.warning("display link: %s", msg)
                    said = "err:" + msg
            if self.up:
                log.info("display link lost; reconnecting")
            self.up = False
            await asyncio.sleep(3)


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
