import os, sys, unittest
sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "..", "pi"))
from easyscreen_pi.eventlog import EventLog
from easyscreen_pi.hub import Hub
from easyscreen_pi.rules import CURRENT, Rules, combine


class Clock:
    t = 1000.0

    def __call__(self):
        return self.t


class ReplayTest(unittest.TestCase):
    def test_current_rule_scores(self):
        def score(*kinds, rules=CURRENT, appr=0):
            return combine([(i, k, appr, k) for i, k in enumerate(kinds)], rules)[0]
        self.assertEqual(score("gear"), 0)
        self.assertEqual(score("lte", "router"), 60)
        self.assertEqual(score("gear", "router"), 75)
        self.assertEqual(score("gear", "router", "lte"), 85)
        self.assertEqual(score("gear", "router", appr=1), 80)
        self.assertEqual(score("lte", "router", rules=Rules(60, True, True, False)), 75)
        self.assertEqual(score("gear", "router", rules=Rules(60, True, False, True)), 69)

    def test_live_encounter_replays(self):
        clock = Clock()
        log = EventLog(":memory:", clock=clock)
        hub = Hub(clock=clock)
        hub.events = log
        # B14 and a router: a hint today, an alert if two ordinary kinds alerted
        hub._update("r", "a", "L", 40, 40, -70, "x", "")
        hub._update("b", "c", "F", 40, 40, -70, "y", "")
        clock.t += 2
        hub._det_alerts("Ka,34.7,6,F")
        clock.t += 1
        log.mark(True)
        for _ in range(100):
            clock.t += 1
            hub.tick()
        same = log.replay(CURRENT)
        self.assertEqual((same["replayed"], same["added"], same["removed"]), (1, 0, 0))
        self.assertEqual(same["current"], same["proposed"])
        # with the Ka alert the three kinds alert today
        self.assertEqual(same["current"]["right"], 1)
        wider = log.replay(Rules(60, True, True, False))
        self.assertEqual(wider["earlier"], 1)
        log.clear_automatic()
        self.assertEqual(log.replay(CURRENT)["replayed"], 0)


if __name__ == "__main__":
    unittest.main()
