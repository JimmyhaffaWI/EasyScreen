import asyncio, types, unittest

from easyscreen_pi.autoupdate import AutoUpdate
from easyscreen_pi.hub import Hub


class FakeApp:
    def __init__(self, result, fail=0, error=""):
        self.result, self.fail, self.error = result, fail, error
        self.job = {"running": False, "lines": [], "error": ""}
        self.installed = None
        self.reader = types.SimpleNamespace(five=None)
        self.updater = types.SimpleNamespace(check=self.check)

    def check(self, fw, fw5):
        if self.fail:
            self.fail -= 1
            raise IOError("no internet")
        return self.result

    def start_job(self, kind, parts):
        self.installed = (kind, parts)
        self.job = {"running": True, "lines": ["Pi program..."], "error": self.error}


def result(*on):
    return {k: {"update": k in on} for k in ("pi", "spotter", "channels")}


class Auto(unittest.TestCase):
    def go(self, app, answer):
        sent = []
        hub = Hub("", send=sent.append)

        async def sleep(_):
            app.job["running"] = False

        async def main():
            a = AutoUpdate(app, hub, sleep=sleep)
            task = asyncio.ensure_future(a.run())
            for _ in range(200):
                await asyncio.sleep(0.005)
                if task.done() or any(l.startswith("O|?") for l in sent):
                    break
            if answer:
                hub.display_notify("M|U|%s\n" % answer)
            await asyncio.wait_for(task, 2)
        asyncio.run(main())
        return hub, sent

    def test_now_installs_everything_pending(self):
        app = FakeApp(result("pi", "spotter", "channels"), fail=2)
        hub, sent = self.go(app, "now")
        self.assertEqual(app.installed, ("install", ["pi", "spotter", "channels"]))
        self.assertTrue(sent[0].startswith("O|?|Pi program, Spotter"))
        self.assertIn("O|R|Pi program...", sent)
        self.assertEqual(sent[-1], "O|D|Restarting the Pi")
        self.assertIn(sent[-1], hub.snapshot())

    def test_later_installs_nothing(self):
        app = FakeApp(result("pi"))
        hub, sent = self.go(app, "later")
        self.assertIsNone(app.installed)
        self.assertEqual(sent[-1], "O|-|")
        self.assertFalse([l for l in hub.snapshot() if l.startswith("O|")])

    def test_current_says_nothing(self):
        hub, sent = self.go(FakeApp(result()), None)
        self.assertEqual(sent, [])

    def test_failure_is_shown(self):
        hub, sent = self.go(FakeApp(result("spotter"), error="Not installed: Spotter"), "now")
        self.assertEqual(sent[-1], "O|E|Not installed: Spotter")


if __name__ == "__main__":
    unittest.main()
