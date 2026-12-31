"""Power-up update check. Waits for internet, checks GitHub once, and if anything is newer asks on the display
(NOW / LATER). Nothing installs unless the display answers NOW; then everything pending goes in one job."""
import asyncio, logging

log = logging.getLogger("autoupdate")
PARTS = (("pi", "Pi program"), ("spotter", "Spotter"), ("spotter5", "5 GHz Spotter"), ("channels", "Radio channels"))


class AutoUpdate:
    def __init__(self, app, hub, sleep=asyncio.sleep, settle_s=45, retry_s=60):
        self.app, self.hub, self.sleep = app, hub, sleep
        self.settle_s, self.retry_s = settle_s, retry_s       # settle: the Spotters have said their firmware by then
        self.answers = asyncio.Queue()
        hub.on_update = self.answers.put_nowait               # "now" or "later", from the display

    def _check(self):
        five = self.app.reader.five
        return self.app.updater.check(self.hub.sp["fw"], self.hub.sp5 if five and five.path else None)

    async def check(self):
        """The first check that reaches GitHub. No internet yet (the phone's hotspot comes up late): try again."""
        await self.sleep(self.settle_s)
        while True:
            if not self.app.job["running"]:                   # the phone page is busy: don't check under it
                try:
                    return await asyncio.get_running_loop().run_in_executor(None, self._check)
                except Exception as e:
                    log.info("no update check yet: %s", e)
            await self.sleep(self.retry_s)

    async def run(self):
        result = await self.check()
        parts = [k for k, _ in PARTS if result.get(k, {}).get("update")]
        if not parts:
            log.info("everything is current")
            return
        self.hub.set_update("?", ", ".join(n for k, n in PARTS if k in parts))
        while not self.answers.empty():
            self.answers.get_nowait()
        if await self.answers.get() != "now":
            self.hub.set_update("", "")
            return
        try:
            self.app.start_job("install", parts)
        except ValueError as e:
            self.hub.set_update("E", str(e))
            return
        while self.app.job["running"]:
            lines = self.app.job["lines"]
            self.hub.set_update("R", lines[-1].strip() if lines else "Starting")
            await self.sleep(2)
        if self.app.job["error"]:
            self.hub.set_update("E", self.app.job["error"])
        else:
            self.hub.set_update("D", "Restarting the Pi" if "pi" in parts else "All updated")
