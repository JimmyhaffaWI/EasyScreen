# Batch 12: historical replay

On the Pi page's Accuracy tab, **Replay a rule change** runs saved encounters through today's combination rule and a
changed one, and shows both. It changes no live alert.

## What is saved
From Pi 0.3.33 each encounter also keeps what the combination rule saw, each time it changed: the kinds of evidence,
when each was first heard, whether it was approaching, whether a single device was alerting by itself, and whether the
combination was locked out. No device IDs, names or places. It stays on the drive and no shared report reads it.

## What can be changed
The seconds that count as together, and whether two kinds with a strong one, two ordinary kinds, or only approaching
combinations alert.

## Limits
- Only saved encounters (a strong Ka, laser or K alert, or a manual mark) are replayed. A rule that would alert
  anywhere else doesn't show up, so this can't count new false alerts on ordinary driving.
- Encounters saved before 0.3.33, unfinished ones and ones that hit a size limit are left out.
- A single device's own score, the Spotter's and SDR's detection, and how long a part stays active are not replayed.
- Marks count as in docs/ALERT_OUTCOMES.md. Percentages show only from 30 marked encounters.
