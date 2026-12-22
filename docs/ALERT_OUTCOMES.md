# Batch 11A: what counts as a right or wrong alert

Status: approved by the owner (merged 2026-12-22). A definition only; no Pi or Windows app behavior changes.

## Terms
- **Alert:** a Pi hit or combination with score 70 or higher. Lower scores are **hints** and are reported separately.
- **Encounter:** alerts close enough in time to be about the same thing. Proposed: a new encounter starts after
  60 seconds with no alert.
- **Mark:** a "Police here" or "Not police" tap. It covers 120 seconds before and 15 seconds after (as today).

## Radar-triggered capture (already built)
A Ka, laser, K 24.125 or K 24.150 alert at or above the set strength (default 5) logs an encounter and the radio
observations around it. It is evidence to examine, not a police label: only a mark confirms or rejects it.
No answer is never treated as "Not police". Unmarked encounters stay available to search for things that also
appear around confirmed police encounters.

## Outcome of an encounter
| Outcome | Rule |
|---|---|
| Right | Covered by "Police here" |
| Wrong | Covered by "Not police" |
| Unknown | No mark, or both kinds of mark cover it |

Unknown is never counted as wrong or right. Always show how many encounters are unknown.

## Strength of a mark
| Basis | Meaning |
|---|---|
| Seen | The driver saw the police vehicle, or saw what set it off and it was not police |
| Believed | Tapped without seeing the source |
| Device only | NOT POLICE on a Pi alert: a judgment about that device, not the whole encounter |

Baselines use Seen. A Believed mark (a guess) counts half as much as a sighting: in pattern learning, and in a
separate "With guesses" figure. A sighting decides over a guess. Device-only marks teach the device list but does not label an encounter.
Display taps record no basis, so tap the display only after seeing.

## Measures
- **Share right** = right / (right + wrong). Counted per encounter, not per hit.
- **Marked coverage** = (right + wrong) / all encounters.
- **Police marks with no Pi alert** and **with no detector alert**: missed police that the driver noticed.
  Police nobody noticed cannot be counted, so no total catch rate is claimed.

## Sample size
Show a percentage only from 30 right-or-wrong encounters; below that show the counts. At 30 the figure is still
only good to about 17 points either way, and at 100 about 10. Always show the count beside the percentage.
Keep results from different Pi versions and different rules separate.

## The Accuracy page (Pi 0.3.32)
It follows the rules above: counted per encounter, hints apart, device-only marks label nothing, percentages from 30,
and rules and Pi versions kept separate.

Still different:
- The phone page records Seen or Believed; older marks and display taps record neither and
  count as sightings. Replay leaves guesses out. Shared pattern counts are whole numbers: two guesses make one, and a
  single guess is not sent. Shared accuracy also carries `encounter_accuracy`, counted as on the Accuracy page.
- The "Share what it learned" file also keeps the older per-hit `accuracy` section (guesses count as unmarked there),
  so older Intelligence Managers still read it.
