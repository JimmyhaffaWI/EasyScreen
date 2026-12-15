"""easyscreen-pi [run|pair|sdr|spotter] [--config /etc/easyscreen-pi.conf]

  run      the service: Spotter + SDR -> display (what systemd starts)
  pair     pair with the display once (display: Menu > Pair phone)
  sdr      show the SDR bands live, to check the antenna and tune threshold_db
  spotter  show the Spotter's own lines live (stop the service first: sudo systemctl stop easyscreen-pi)
  pair and spotter need the service stopped too (only one program can use the Spotter's port or pair at a time).
"""
import argparse, asyncio, logging, sys, time

from . import VERSION, sdr as sdrmod
from .config import Config
from .hub import Hub
from .spotter import SpotterReader, find_port


def detectors(cfg):
    return [sdrmod.BandDetector(b, cfg.threshold_db, cfg.min_width_hz, cfg.hold_s) for b in cfg.bands]


async def cmd_run(cfg):
    from .display import DisplayLink
    loop = asyncio.get_running_loop()
    hub = Hub(cfg.label)
    link = DisplayLink(cfg, hub.snapshot)
    hub.send = link.send
    # The Spotter is read in its own thread; its lines are handled on this loop, like everything else.
    reader = SpotterReader(cfg.spotter_port, cfg.heartbeat_s,
                           on_line=lambda l: loop.call_soon_threadsafe(hub.spotter_line, l),
                           on_state=lambda up: None if up else loop.call_soon_threadsafe(hub.spotter_gone))
    reader.start()
    dets = detectors(cfg)

    def on_sweep(freqs, dbs):
        for d in dets:
            ev = d.sweep(freqs, dbs)
            if ev:
                hub.sdr_event(d, ev)

    async def ticker():
        while True:
            await asyncio.sleep(30)
            hub.tick()

    logging.info("EasyScreen Pi box %s: bands %s", VERSION, ", ".join(b.name for b in cfg.bands) or "none")
    await asyncio.gather(link.run(), sdrmod.run(cfg, on_sweep), ticker())


async def cmd_sdr(cfg):
    dets = detectors(cfg)
    print("Sweeping %s. Levels are dB above each band's usual level (needs ~15 s to learn it). Ctrl-C to stop." % " ".join(sdrmod.rtl_power_cmd(cfg)))

    def on_sweep(freqs, dbs):
        parts = []
        for d in dets:
            ev = d.sweep(freqs, dbs)
            if d.n <= d.WARMUP:
                parts.append("%s: learning %d/%d" % (d.b.name, d.n, d.WARMUP))
                continue
            l = d.last
            parts.append("%s: %+5.1f dB%s (neighbour %+.1f, floor %+.1f)%s" % (
                d.b.name, l["peak"], " ACTIVE" if d.active else "", l["neigh"], l["floor_rise"], " <- " + ev if ev else ""))
        print(time.strftime("%H:%M:%S"), " | ".join(parts), flush=True)
    await sdrmod.run(cfg, on_sweep)


def cmd_spotter(cfg):
    print("Spotter port:", find_port(cfg.spotter_port) or "none found")
    SpotterReader(cfg.spotter_port, 0, on_line=lambda l: print(l, flush=True)).start()   # no heartbeat: watch only
    try:
        while True:
            time.sleep(1)
    except KeyboardInterrupt:
        pass


def main(argv=None):
    ap = argparse.ArgumentParser(prog="easyscreen-pi", description="EasyScreen Pi box " + VERSION)
    ap.add_argument("command", nargs="?", default="run", choices=["run", "pair", "sdr", "spotter"])
    ap.add_argument("--config", default="/etc/easyscreen-pi.conf")
    ap.add_argument("-v", "--verbose", action="store_true")
    a = ap.parse_args(argv)
    logging.basicConfig(level=logging.DEBUG if a.verbose else logging.INFO, format="%(levelname)s %(name)s: %(message)s",
                        stream=sys.stdout)
    logging.getLogger("bleak").setLevel(logging.WARNING)
    cfg = Config(a.config)
    try:
        if a.command == "run":
            asyncio.run(cmd_run(cfg))
        elif a.command == "pair":
            from .display import pair
            ok = asyncio.run(pair(cfg, Hub(cfg.label).hello_line()))
            sys.exit(0 if ok else 1)
        elif a.command == "sdr":
            asyncio.run(cmd_sdr(cfg))
        else:
            cmd_spotter(cfg)
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
