"""easyscreen-pi [run|pair|sdr|spotter|freqs|forget-rides] [--config /etc/easyscreen-pi.conf]

  run           the service: Spotter + SDR -> display (what systemd starts)
  pair          pair with the display once (display: Menu > Pair phone)
  sdr           show the SDR bands live, to check the antenna and tune threshold_db
  spotter       show the Spotter's own lines live
  freqs         show the local public-safety channels for the [area] settings
  freqs download [ST ...]   build channel files from the FCC's database here (needs internet: at home)
  forget-rides  forget the devices learned as riding along in your car
  web-password  set the phone page's password
  Stop the service first for pair, sdr and spotter (sudo systemctl stop easyscreen-pi): only one program can use the
  Spotter's port, the SDR or pairing at a time.
"""
import argparse, asyncio, json, logging, os, signal, sys, threading, time

from . import VERSION, freqs as fq, health, netinfo, sdr as sdrmod, web
from .persist import Persist
from .config import Config
from .hub import Hub
from .radio import Area, SdrManager, plan
from .spotter import SpotterPair, find_port


def ride_path(cfg):
    d = cfg.data_dir()
    return os.path.join(d, "rides.json") if d else None


async def keep_storage(open_storage, busy=lambda: False, ready=None, every=30):
    """Look after the USB drive: a stick that fails or hangs never stops the live alerts, and is tried again."""
    loop = asyncio.get_running_loop()
    while True:
        if not busy():
            try:
                await loop.run_in_executor(None, open_storage)
            except Exception as e:
                logging.warning("USB drive check failed: %s", e)
        if ready is not None:
            ready.set()
        await asyncio.sleep(every)


async def cmd_run(cfg, conf_path):
    from .control import App
    from .display import DisplayLink
    from .gps import Gps
    loop = asyncio.get_running_loop()
    persist = Persist()
    cfg.persist = persist
    update_marker = "/opt/easyscreen-pi/.updated"
    boot_update = persist.pending_update(update_marker)
    hub = Hub(cfg.label, ride_path=ride_path(cfg))
    hub.persist = persist
    hub.load_community(cfg.community_path)
    link = DisplayLink(cfg, hub.snapshot, on_notify=hub.display_notify)
    hub.send = link.send
    # The Spotter is read in its own thread; its lines are handled on this loop, like everything else.
    reader = SpotterPair(cfg.spotter_port, cfg.heartbeat_s,
                         on_line=lambda l, five: loop.call_soon_threadsafe(hub.spotter_line, l, five),
                         on_state=lambda up, five: None if up else loop.call_soon_threadsafe(hub.spotter_gone, five),
                         second=cfg.spotter_port2, avoid=cfg.gps_port)
    reader.start()
    area, sdrs = Area(cfg), SdrManager(cfg, hub.sdr_event)
    sdrs.apply(area.manual())

    def on_fix(lat, lon, mps):                     # on the event loop
        hub.speed(mps, "gps")
        if area.at(lat, lon):
            sdrs.apply(area.chans)
    gps = Gps(lambda lat, lon, mps: loop.call_soon_threadsafe(on_fix, lat, lon, mps), cfg.gps_port, lambda: reader.paths)
    gps.start()
    hub.position = lambda: (gps.lat, gps.lon) if gps.lat is not None and time.time() - gps.t < 10 else None

    # The USB flash drive: the drive log (map + learning), the offline map and the places live there.
    from .eventlog import EventLog
    from .storage import Storage
    from .secure_storage import EncryptedStorage
    from .replacement import plaintext_storage_allowed
    storage = Storage(secure=EncryptedStorage(persist, plaintext_guard=lambda: plaintext_storage_allowed(persist)))

    app = None
    recovering = False
    stopping = False
    storage_work = threading.Lock()
    next_maps = 0.0
    stop_event = asyncio.Event()
    loop.add_signal_handler(signal.SIGTERM, stop_event.set)

    def open_storage():
        with storage_work:
            if not stopping:
                _open_storage()

    def _open_storage():
        nonlocal recovering
        # Close failed handles before attempting to unmount or reopen the volume.
        old = hub.events
        if old is not None and (old.storage_error is not None or not storage.usb()):
            recovering = True
            hub.events = None
            try:
                old.close()
            except Exception as e:
                logging.warning("drive log close failed: %s", e)
        d = storage.find()
        if storage.usb() and hub.events is None:
            try:
                db_path = os.path.join(d, "drives.db")
                if recovering and not os.path.isfile(db_path):
                    raise IOError("Existing drive database missing; refusing to recreate during recovery")
                hub.events = EventLog(db_path, auto_enabled=cfg.auto_learning,
                                      auto_threshold=cfg.auto_strength, auto_tolerance=cfg.auto_k_tol)
                recovering = False
                logging.info("drive log on the USB drive (%s)", d)
            except Exception as e:
                logging.warning("drive log not opened: %s", e)
        # Load the completed supplemental data for every installed state, and clear it on USB removal.
        import glob
        places = []
        if storage.usb():
            for path in glob.glob(os.path.join(d, "places-*.json")):
                try:
                    with open(path) as f:
                        places.extend(json.load(f)["places"])
                except (OSError, ValueError, KeyError, TypeError):
                    pass
        hub.places = places
        if not storage.usb() and hub.events is not None:          # pulled out
            recovering = True
            try:
                hub.events.close()
            except Exception:
                pass
            hub.events = None

    # No auto-remount or database reopen while the isolated image test owns this spare. Existing health checks still
    # report faults.
    storage_ready = asyncio.Event()
    storage_task = asyncio.create_task(keep_storage(
        open_storage, lambda: app is not None and app.hardware_test.running, storage_ready))
    try:
        await asyncio.wait_for(storage_ready.wait(), 15)
    except asyncio.TimeoutError:
        logging.warning("the USB drive is slow to open; starting without it")

    def keep_settings(root):
        """Copy this card's settings to the drive, so a new card can get them back."""
        from . import settings_copy
        if app is None or app.backups.running or app.maintenance_pending or hub.events is None:
            return
        try:
            encrypted = storage.secure is not None and storage.secure.status == "unlocked"
            settings_copy.save(cfg, conf_path, root, encrypted=encrypted)
        except Exception as e:
            logging.warning("settings copy not saved: %s", e)

    def fetch_wanted_maps(root):
        """After a restore, download the offline maps again (retried until there is internet)."""
        nonlocal next_maps
        from .recovery import wanted_maps
        if app is None or time.monotonic() < next_maps:
            return
        try:
            states = wanted_maps(root)
            if states:
                next_maps = time.monotonic() + 900
                loop.call_soon_threadsafe(start_maps, states)
        except Exception as e:
            logging.warning("maps not queued: %s", e)

    def start_maps(states):
        try:
            app.prepare_data({"maps": states, "channels": sorted(set(app.setup.data.get("channels", [])) | set(states))})
        except Exception as e:
            logging.info("maps will be tried again: %s", e)

    def after_storage():
        """Settings copy and any maps still wanted, while the drive is in use."""
        with storage_work:
            if not stopping and storage.usb() and hub.events is not None:
                keep_settings(storage.root)
                fetch_wanted_maps(storage.root)

    async def ticker():
        n = 0
        while True:
            await asyncio.sleep(5)
            try:
                hub.tick()
            except Exception as e:                 # one bad pass must not stop the box
                logging.warning("tick: %s", e)
            sdrs.recover()
            n += 1
            if n % 6 == 2:
                await loop.run_in_executor(None, after_storage)
            if n % 3 == 1:                         # every 15 s: the Pi's network, for the display (its page address)
                net = await loop.run_in_executor(None, netinfo.current)
                hub.set_net(net["ip"], net["ssid"])
            if n >= 6 and n % 3 == 0:              # every 15 s after the first 30: is every input working? ("+PI ?")
                try:
                    items = health.check(hub, None, reader, sdrs, gps, storage, cfg)[1:]
                    hub.record_health(items)
                    hub.set_health(health.down(items))
                except Exception as e:
                    logging.debug("health: %s", e)
            if n == 12:                            # a minute up: this version works (guard.sh stops watching)
                try:
                    os.remove("/run/easyscreen-pi.starts")
                except OSError:
                    pass
                if boot_update is not None:
                    await loop.run_in_executor(None, persist.confirm_update, update_marker, boot_update)

    server = None
    auto_task = None
    if cfg.web_port:
        try:
            app = App(cfg, conf_path, loop, hub, area, sdrs, link, reader, gps, persist, storage=storage)
            server = web.serve(app, cfg.web_port)
            from .autoupdate import AutoUpdate
            auto_task = asyncio.create_task(AutoUpdate(app, hub).run())
        except OSError as e:
            logging.warning("phone page not started (port %d: %s)", cfg.web_port, e)
    logging.info("EasyScreen Pi box %s: %s", VERSION, ", ".join("%s: %d bands" % (p[0], len(p[5])) for p in plan(cfg, area.chans)) or "no SDR bands")
    work = asyncio.gather(link.run(), ticker())
    stop_task = asyncio.create_task(stop_event.wait())
    try:
        done, _ = await asyncio.wait((work, stop_task), return_when=asyncio.FIRST_COMPLETED)
        if work in done:
            await work
    finally:
        stopping = True
        work.cancel()
        stop_task.cancel()
        storage_task.cancel()
        if auto_task:
            auto_task.cancel()
        await asyncio.gather(work, stop_task, storage_task, return_exceptions=True)
        if server is not None:
            await loop.run_in_executor(None, server.shutdown)
            server.server_close()

        def close_storage():
            # Wait for any in-flight storage discovery before detaching DB.
            with storage_work:
                old, hub.events = hub.events, None
                try:
                    if old is not None:
                        old.close()
                finally:
                    storage.shutdown()
        try:
            await loop.run_in_executor(None, close_storage)
        except Exception:
            logging.warning("Clean encrypted storage shutdown could not complete; no forced unmount")
        finally:
            loop.remove_signal_handler(signal.SIGTERM)


async def cmd_sdr(cfg):
    area = Area(cfg)
    chans = area.manual()
    lines = {}

    def on_event(d, ev):
        pass
    mgr = SdrManager(cfg, on_event)

    def show():
        parts = []
        for d in mgr.detectors():
            if d.n <= d.WARMUP:
                parts.append("%s: learning %d/%d" % (d.b.name, d.n, d.WARMUP))
                continue
            l = d.last
            parts.append("%s: %+5.1f dB%s (neighbour %+.1f, floor %+.1f)" % (d.b.name, l["peak"], " ACTIVE" if d.active else "",
                                                                             l["neigh"], l["floor_rise"]))
        print(time.strftime("%H:%M:%S"), " | ".join(parts), flush=True)
    print("Watching (levels are dB above each band's usual level; ~15 s to learn it). Ctrl-C to stop.")
    for p in plan(cfg, chans):
        print("  %s: %s" % (p[0], ", ".join(b.name for b in p[5])))
    mgr.apply(chans)
    while True:
        await asyncio.sleep(1)
        show()


def cmd_freqs(cfg, args):
    if args and args[0] == "download":
        from .provision import download_channels
        from .storage import Storage
        selected = [a.upper() for a in args[1:]] or ([cfg.area_state] if cfg.area_state else [])
        if not selected:
            raise ValueError("Choose one or more states, e.g. freqs download WI MN")
        storage = Storage()
        d = storage.find()
        if not storage.usb():
            raise IOError("Connect a USB drive for temporary download files")
        built = download_channels(cfg, Persist(), selected, d)
        if set(built) != set(selected):
            raise IOError("No valid FCC data produced for " + ", ".join(sorted(set(selected) - set(built))))
        return
    area = Area(cfg)
    chans = area.manual()
    if not cfg.area_state:
        print("No [area] state set in %s." % "/etc/easyscreen-pi.conf")
    print("Local channels: %s" % fq.summary(chans))
    for p in plan(cfg, chans):
        print("  %s %.3f-%.3f MHz: %s" % (p[0], p[2] / 1e6, p[3] / 1e6, ", ".join("%s (%d ch)" % (b.name, len(b.channels)) if b.channels else b.name for b in p[5])))


def cmd_spotter(cfg):
    print("Spotter port:", find_port(cfg.spotter_port, avoid=cfg.gps_port) or "none found")
    SpotterPair(cfg.spotter_port, 0, second=cfg.spotter_port2, avoid=cfg.gps_port,   # no heartbeat: watch only
                on_line=lambda l, five: print(("5G " if five else "   ") + l, flush=True)).start()
    try:
        while True:
            time.sleep(1)
    except KeyboardInterrupt:
        pass


def main(argv=None):
    ap = argparse.ArgumentParser(prog="easyscreen-pi", description="EasyScreen Pi box " + VERSION)
    ap.add_argument("command", nargs="?", default="run", choices=["run", "pair", "sdr", "spotter", "freqs", "forget-rides", "web-password"])
    ap.add_argument("args", nargs="*")
    ap.add_argument("--config", default="/etc/easyscreen-pi.conf")
    ap.add_argument("-v", "--verbose", action="store_true")
    a = ap.parse_args(argv)
    logging.basicConfig(level=logging.DEBUG if a.verbose else logging.INFO, format="%(levelname)s %(name)s: %(message)s",
                        stream=sys.stdout)
    logging.getLogger("bleak").setLevel(logging.WARNING)
    cfg = Config(a.config)
    try:
        if a.command == "run":
            from .migration_worker import normal_service_lock
            with normal_service_lock():
                asyncio.run(cmd_run(cfg, a.config))
        elif a.command == "pair":
            from .display import pair
            cfg.persist = Persist()
            ok = asyncio.run(pair(cfg, Hub(cfg.label).hello_line()))
            sys.exit(0 if ok else 1)
        elif a.command == "sdr":
            asyncio.run(cmd_sdr(cfg))
        elif a.command == "freqs":
            cmd_freqs(cfg, a.args)
        elif a.command == "web-password":
            import getpass
            p1 = getpass.getpass("New phone page password: ")
            if len(p1) < 6 or p1 != getpass.getpass("Again: "):
                sys.exit("Not set: 6 or more characters, the same twice.")
            try:
                text = open(a.config).read()
            except OSError:
                text = ""
            Persist().write(a.config, web.ini_set(text, "web", "password", web.hash_password(p1)))
            print("Set. Restart the service to use it: sudo systemctl restart easyscreen-pi")
        elif a.command == "forget-rides":
            h = Hub(ride_path=ride_path(cfg))
            h.persist = Persist()
            h.ride_clear()
            print("Forgot the devices learned as riding along.")
        else:
            cmd_spotter(cfg)
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
