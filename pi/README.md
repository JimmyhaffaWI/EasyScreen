# EasyScreen Spotter + Pi box (test)

An optional add-on kit for EasyScreen. It listens for police cars' own electronics and radios and shows what it hears
on your display.

```
Spotter (ESP32) ── USB ──> Raspberry Pi + RTL-SDR (+ GPS puck) ── Bluetooth ──> EasyScreen display <── Bluetooth ── Detector
```

- **The Spotter** (an ESP32, `src/spotter/`, [docs/SPOTTER.md](../docs/SPOTTER.md)) listens to Bluetooth and Wi-Fi
  for police and fleet gear. It only talks to the Pi, over USB.
- **The Pi** does the thinking. It listens with the RTL-SDR, decides what matters, and sends the display what to
  show. The display only shows it.
- **The display stays in charge.** If the Pi is off, still starting up or broken, the detector and your phone keep
  working.

**What to buy:** see [equipment needed for each function](../README.md#equipment-needed-for-each-pi--spotter-function).

## What the Pi decides

| On the display | Means | Alert? |
|---|---|---|
| **Police** "Likely police vehicle" (the name lists the parts, e.g. `Ka/laser+router`) | Different kinds of evidence first heard together, within 60 s: a fleet router, police Bluetooth / Wi-Fi gear (body cams, in-car video, gear you approved), a Band 14 burst, a radio keying up, **your detector's own alert** (Ka or laser count like police gear; K is weaker; photo radar doesn't count) | yes: 75 with police gear, a police radio or a Ka / laser alert among two kinds; 85 with three or more; +5 and "approaching" while it's getting stronger fast |
| **Police** "Possible police vehicle" | Two kinds, neither of them police gear or a police radio (a fleet router + a Band 14 burst, say: an ambulance looks like that too) | no (60) |
| Spotter hits (Police, Road cam, Fleet, Camera) | From the Spotter's signatures (SignalSweep) | its rules: one identifying signal (best ≥ 70) |
| **Police** "Local police radio TX" | A radio keyed up on a channel licensed to a police / sheriff name near you | no (60) |
| **Pub safety** "Local public-safety radio TX" | The same for county / state / fire / EMS licences (shared systems like DaneCom or WISCOM are licensed this way). Not shown on its own (45); counts towards combinations | no |
| **Band 14** | An LTE device on FirstNet's band is transmitting nearby. Ordinary AT&T phones use it too | no (50) |

**Rides along.** Your phone, a passenger's phone, the car's Wi-Fi, or your own AT&T phone on Band 14 can match a
rule and stay with you all drive.
- **What counts:** a hit heard without a break (no gap over 30 s) for about 3 km (1.9 mi) of driving, with an in-car
  signal: -62 dBm or stronger, or +25 dB on the SDR.
- **What happens:** it's hidden and remembered (up to 16 addresses) for the next drive too.
- **Distance** comes from the detector's speed, which the display sends the Pi every second, or from the GPS puck
  when it has a fix.
- **Alerts never ride.** A squad car following you stays visible.
- `sudo easyscreen-pi forget-rides` clears the list.

## Automatic learning from the radar detector (Pi 0.3.7 test)

With USB storage connected, the optional Pi records unconfirmed encounters when the detector reports a signal over half
strength (5–8 of 8) on Ka or laser, or K at 24.125 GHz / 24.150 GHz within ±5 MHz. The threshold and tolerance can
be changed in Settings, or automatic learning can be turned off. Laser requires the detector to report sufficient
strength. K frequencies alone do not prove the source is police.

- Capture begins with 30 seconds of recent scanner observations, continues through the qualifying alert (including
  its weakening phase), and ends 30 seconds after it clears. The Pi records detector strength and direction, BLE and
  Wi-Fi observations received from the Spotter, and configured SDR band activity. It cannot record transmissions the
  hardware did not report (unknown Spotter sightings are rate-limited). GPS, when valid, is kept locally in the drive
  database. Ambient background counts are delayed so the pre-encounter window is not counted as clear background.
- Each signature counts once per completed encounter. Peaks before/during/after, comparisons with background windows,
  and the existing manual mark counts help review candidates. The new automatic tables are separate from live rules;
  accepting or rejecting a candidate does not change display alerts. Active captures are checkpointed (partial captures
  aren't shared); observation buffers are bounded. The Learn tab offers a local review and clear action that preserves
  the existing drive log and manual marks.
- **Share automatic learning — privacy filtered** in the Learn tab previews a cumulative JSON report containing only
  repeated allowlisted technical signatures, aggregate counts, mean phase peaks, and firmware versions. No individual
  encounters, routes, location/state, timestamps, box IDs, full MACs, randomized prefixes, serials, arbitrary
  advertised names, or Wi-Fi SSIDs are exported. The user decides whether to send; configure a recipient under
  Settings > Share email. Email opens the user's mail app, and they attach the downloaded report.
- For maintainer review, run `python3 tools/summarize_radar_learning.py report1.json report2.json` with one latest
  report per contributor. Exact duplicates are ignored, but anonymous overlapping cumulative reports cannot be
  deduplicated. Summary results are unconfirmed evidence and do not change community rules.

## Guided web setup (Pi 0.3.6 test)

After the installer finishes, log in at http://easyscreen-pi.local using the password set in the SD-card setup. The Setup
tab appears on first login; existing installations can review the same checklist without resetting anything.

1. Check software updates and test internet connectivity. Install available Pi updates explicitly; no firmware is flashed
   without consent. The configured update branch is used (test-branch for testing).
2. Check equipment and set the home state in Settings. Turn off intentionally absent Spotter, SDR or USB logging.
3. Choose as many states as desired, independently for offline maps (including places) and FCC channels. Building maps
   locally can take hours. Use home Wi-Fi, leave power and USB connected, and close the browser if desired.
4. Prepare / resume selected. Each map and location stage is independent; a failed location download can be retried
   without rebuilding a validated map. Both public Overpass endpoints are tried with bounded retries. FCC data uses one
   source archive per batch, held temporarily on USB, and completed databases persist through the SD overlay.
5. Pair the display from its Pair phone menu. Check the equipment checklist. When all selected data and required hardware
   are ready, finish setup. If enabling SD protection, the Pi reboots; open Setup and verify again to mark it complete.

Completed files are kept even when deselecting a state. In Map, select any installed state's offline map. With a GPS
fix, the SDR uses existing indexed state data near the current location. The System Health tab shows hardware, storage,
software, connected equipment, data readiness, connectivity tests and a diagnostic export without drive records,
Wi-Fi credentials or device addresses. Internet tests measure endpoint reachability, not download success.

This is a test candidate: real BlueZ pairing, hardware health, multi-state builds and the overlay reboot cycle must be
checked on a Pi before release. Interrupted in-progress map extraction restarts that state; completed files remain.

## Strata manual observations

With the Pi linked, tap the bottom +PI indicator on the Strata home screen (or the Pi label on a single radar alert) to mark a confirmed observation without creating a fake radar alert. The display shows Logging, then Logged in green only after the Pi saves the manual mark; Not saved indicates no acknowledgement or unavailable storage. A ten-second cooldown limits repeated taps. The mark includes available GPS, detector speed, heading and radar context. When automatic learning is enabled, real sensor samples are captured from the same 30-second pre/post window; a currently open radar encounter is annotated rather than duplicated. The privacy-filtered learning report includes the manual encounter count, not individual locations. Use the touch control only when safe and lawful.

## The map, your marks, and learning

Everything the Pi decides goes into a drive log on the **USB flash drive** (FAT32, exFAT or ext4; any size, plug it
into the Pi). The log records:
- your detector's alerts (passed on by the display)
- the Pi's hits and combinations
- your marks
- strong devices no rule knows

With a GPS puck, each entry has its place; without one, its time. **Without the USB drive nothing is logged:** the
Pi still decides and alerts, but the Map, Learn tab and marks need the drive.

**Map tab (phone page).** One drive at a time, or all of them:
- **Blue:** detector alerts. **Orange:** Pi alerts. **Yellow:** Pi hints. **Green / grey:** your "police" / "not
  police" marks.
- **Police stations and mapped plate readers** from OpenStreetMap.
- **Filled marker:** your detector and the Pi agreed, within 30 s and 500 m. **Hollow:** only one of them saw it.
- **The stats line** gives the same counts: detector alerts the Pi also saw, Pi alerts your detector also saw.
- **Downloads:** CSV (spreadsheet) and GPX (Google Earth and other map apps).

**Offline map.** Setup tab › select one or more states and press "Prepare / resume selected", at home on Wi-Fi. It cuts each selected state out of Protomaps'
OpenStreetMap world map (vector tiles, to zoom 14, a few hundred MB onto the USB drive), and saves the state's police
stations and plate readers from OpenStreetMap. The phone draws it with Leaflet + protomaps-leaflet, served by the Pi, so
the map works with no signal. Until it's built, the Map tab uses OpenStreetMap's online map through the phone.

**Your marks.** On the Status tab, tap **Police here** or **Not police** right after passing something. The Pi counts
every feature of what was around in the 30 seconds before and after (makers, Bluetooth company + name pattern, Wi-Fi
name pattern, each device itself):
- **Learned alerts:** a name pattern alerts by itself (70, "Learned") after two separate police sightings (15 seconds
  or more apart for different cars, 1 minute for the same one, not marked as a guess), at least one where its signal rose and fell near your tap. Makers and services
  never do this without your approval. A "not police" weighs more than a police mark: it
  drops the pattern to a hint (65) until it has 2 police sightings plus 1.5 for each "not police" (4 after one, 5 after two). Devices heard non-stop for
  10 minutes are treated as riding with you and skipped by police marks.
- **Not police twice** on one device hides it, but not for good: 5 police sightings bring it back, as does Undo.
- **Learn tab, "Looks like police gear":** features seen at 2+ police marks and no "not police" ones. Approve one
  and the Pi alerts on devices with it (score 70), and they count as police gear in combinations.
- **Learn tab, "Looks like not police":** the reverse (the same city bus twice, say). A single device marked "not
  police" twice is ignored by itself; patterns wait for your OK.

**Police stations** (needs a GPS fix and the places file): a hit first heard within 200 m of one still shows, but
never alerts and doesn't count in combinations (squads parked at the station).

**Behaviour:** a hit whose signal rose 6 dB+ in the last 20 s is approaching (+5 to a combination). One whose signal
peaked and has dropped 8 dB+ while you drove 250 m+ is marked "passed it" on the Status tab (often a parked car).

## Is it working, and how right has it been?

**Status tab, "Is everything working?"** Each input in one line: the display link, the Spotter, each SDR dongle,
the GPS puck and the USB drive. *Working*, *not working* (with why: unplugged, no sweeps for 30 s, quiet), *waiting*
(starting, no GPS fix yet) or *not used*. A quiet Pi looks just like "no police around", so anything not working is
also sent to the display: `+PI ?` in amber after Phone, and the names in Menu › Diagnostics.

**Accuracy tab.** Worked out per encounter from your Police here / Not police marks (all drives, or one). See
[docs/ALERT_OUTCOMES.md](../docs/ALERT_OUTCOMES.md). Guesses are not counted. In detail:
- **Your police marks:** how many the Pi alerted on, how many your detector alerted on, how many only the Pi caught,
  and how many neither did.
- **By rule and combination:** encounters that were right, wrong or unknown, and hints apart. Alerts less than a
  minute apart are one encounter. A percentage appears only from 30 right-or-wrong encounters.
- **By program version:** the same per Pi version (logged since 0.3.3), to see whether an update helped.

## Share what it learned (helps everyone)

Learn tab › **Share what it learned** › *Show what would be shared*: a list of the patterns your marks taught the Pi
(makers, Bluetooth company + name patterns, Wi-Fi name patterns, service UUIDs) with their police / not-police counts,
plus the Accuracy numbers. Untick anything you'd rather keep, then **Email it** (to the address in Settings › Share
email) or **Download the file** and send it yourself.

**Never in the file:** device addresses (single devices), places, times (only the month), your Wi-Fi, the box name,
or anyone's own device name ("Jim's iPhone"). A name pattern goes only when it was seen at two marks or more. A random
name for the box (made once) lets the person collecting the files count each box once.

**The community list.** Whoever collects the files runs `python3 tools/merge_learned.py <folder>` (saved emails or
files). A pattern goes on the list only when at least 3 different boxes called it police gear and few called it not
police. The list (`pi/community/learned.json`) comes to every Pi with its **Radio channels** update; it counts like
gear you approved yourself (shown as "Community"), and anything you ignore on your own Learn tab stays ignored.

## Your phone: settings and updates

The Pi joins your **phone's hotspot** (and your home Wi-Fi), so you can reach it from your phone:

1. **Turn on the hotspot and start the car.** The Pi joins within about a minute of booting.
2. **Open http://easyscreen-pi.local** on the phone. If it doesn't open, the display's Menu › Diagnostics shows the
   address under "Pi page".
3. **Log in with the Pi password** from the installer page. `sudo easyscreen-pi web-password` sets a new one.

| Tab | What's there |
|---|---|
| Setup | First-run equipment checks, software check, state data preparation, and finalization |
| System Health | Hardware, storage, equipment and software health, data inventory, connectivity tests, diagnostics export |
| Dashboard | Display link, Spotter, SDR(s), area, GPS, speed source, network, SD card protection, the hits the display is showing, and Police here / Not police |
| Drive map | Where alerts and your marks happened |
| Learning | What the Pi has recorded and learned, and sharing |
| Accuracy | How often it was right, and **Replay a rule change** ([docs/REPLAY.md](../docs/REPLAY.md)) |
| USB backups | Encrypted backup and restore ([BACKUP.md](BACKUP.md)) |
| Settings | Box name, state and counties, GPS, dongles, SDR gain and threshold, and test or stable updates. Saved through the read-only card, then the service restarts |
| Software updates | **Check for updates** compares with GitHub; each item has its own **Update** button, plus **Install all**; one that fails doesn't stop the rest. The Pi also checks by itself at power-up and asks on the display: **NOW** or **LATER** (CrowPanel only for now) |
| Wi-Fi | Saved networks; add another (kept through the read-only card) |
| Tools & logs | Restart, forget devices riding in your car, pair with the display again, protect or unprotect the SD card, restart the Pi, the log (copy it to send) |

**What an update does:**
- **Pi program:** every file is downloaded and checked against its GitHub hash.
- **Safety:** the new version must load before it replaces the running one, and the old one is kept. If the new one
  fails to start 4 times in a row, or an update stopped halfway, `guard.sh` puts the old one back.
- **Radio channels:** selected and already installed state files, preserving locally built data.
- **Spotter firmware:** flashed over its USB cable with esptool, which erases it first, like the installer page.
- **The read-only card:** stays protected. Each save unlocks its read-only lower layer (`/media/root-ro`) only for the
  moment of the write (`persist.py`).

## Back up your data

Make an encrypted copy of the USB drive, and restore it onto a new one: [BACKUP.md](BACKUP.md).

## Local radio channels (any US area)

**Where they come from.** The Pi watches the frequencies police and public-safety radios *transmit* on near you, from
the FCC's license database (ULS, public domain). A GitHub Action (`.github/workflows/pi-freqs.yml`) rebuilds one file
per state each month into `pi/freqs/` (`easyscreen_pi/freqs.py`):
- active public-safety licences
- mobile frequencies
- 800 MHz repeaters minus 45 MHz
- 700 MHz repeaters plus 30 MHz

**Picking your area.** Set `state` and `counties` in `[area]` (the installer page does this). With a USB GPS puck
plugged in (`gps = auto`), the Pi instead uses the channels within 40 km of where you are, and re-picks every 10 km.

**Which dongle listens to what:**
- **700/800 MHz:** the first RTL-SDR, together with Band 14.
- **VHF/UHF** (most county and sheriff systems, like Dane County's DaneCom): needs a second RTL-SDR
  (`[sdr] dongles = 2`). It watches whichever of VHF or UHF has more police channels in your area.

**Commands:**
- `sudo easyscreen-pi freqs` shows what your settings pick.
- `sudo easyscreen-pi freqs download WI MN` builds multiple state files with one FCC source download, using USB storage.
  Normally use the Setup tab instead.

**Limits.** The Pi only hears a radio while someone is talking on it. Shared systems carry fire, EMS and public works
too. That's why a radio alone is a hint and a radio plus police gear is an alert.

## Set it up from the installer page (easiest)

On the EasyScreen installer page, open the **Spotter + Pi box** tab:

1. **Flash the Spotter**, on the tab.
2. **Write Raspberry Pi OS Lite (64-bit) with Raspberry Pi Imager.** Say **No** to customising it. A web page can't
   write an operating system image to a card, so this is the only step outside the page.
3. **Fill in the form** and click **Write setup to the SD card**. The form asks for your home Wi-Fi, your phone's
   hotspot, a Pi password (also the phone page's), your state and counties, the GPS and second-dongle choices, and
   whether to protect the card. The page writes
   `user-data` and `network-config` (cloud-init) to the card's `bootfs` drive, or you can download them and copy them
   there yourself.
4. **First start, at home:** plug in the Spotter, the SDR(s) and the GPS puck if you have one. The Pi joins your Wi-Fi
   and installs everything (15–25 min), including the secure-storage utilities (`age`, `cryptsetup`, `e2fsprogs`, and `util-linux`) before SD protection is enabled.
5. **On your home network:** open the Pi web page and follow Setup. Select data, check updates, pair the display,
   and validate equipment. Enable SD protection at finalization, then verify after reboot.

For existing Pi installations upgraded only through Software Updates, system packages are not installed automatically. The USB Backups panel reports missing utilities. If necessary, temporarily disable SD protection, reboot, run `sudo apt-get update && sudo apt-get install -y age cryptsetup e2fsprogs util-linux`, and re-enable protection. Installing these tools does not format the USB or enable migration.

The install log is `/var/log/easyscreen-install.log`. To log in, use `ssh <user>@easyscreen-pi.local` with the user
and password from the form.

## Set it up by hand

1. Write Raspberry Pi OS Lite (64-bit) with Imager. Customise it with a user, your Wi-Fi and SSH on, then
   `ssh <user>@<pi-name>.local`.
2. Install:
   ```
   sudo apt install -y git
   git clone https://github.com/JimmyhaffaWI/EasyScreen.git
   # For the integration candidate, add -b test-branch to the clone command.
   sudo EasyScreen/pi/install.sh
   ```
3. Set a web password with `sudo easyscreen-pi web-password`, restart the service, and follow the web Setup tab.
   Manual channel preparation is also available with `sudo easyscreen-pi freqs download <ST>` (USB required).
4. Pair. The service pairs by itself with a display in pairing mode (Menu › Pair phone). Or do it now:
   `sudo systemctl stop easyscreen-pi && sudo easyscreen-pi pair && sudo systemctl start easyscreen-pi`
5. Check: `journalctl -u easyscreen-pi -f`. On the display, Menu › Diagnostics shows "Pi box (roof): N hits".
6. Protect the SD card, last: `sudo raspi-config nonint do_overlayfs 0 && sudo reboot`. Changes are forgotten at every
   restart after that. Turn it off with `do_overlayfs 1` to change settings or update
   (`cd EasyScreen && git pull && sudo pi/install.sh`).

## Tuning

- **`sudo easyscreen-pi sdr`** shows every band once a second (stop the service first).
  - "floor" jumping around a lot: lower `gain`.
  - Never above +5 dB, even next to a busy road: raise it, or check the antenna.
- **`threshold_db`** (10) and each band's `min_width_khz` / `confirm` trade false alarms against misses.
- **`sudo easyscreen-pi spotter`** shows the Spotter's raw lines.

## Troubleshooting

- **"not paired yet: waiting for a display in pairing mode"**: open Menu › Pair phone on the display. It only
  advertises while it's linked to the detector.
- **Pairing fails again and again:** pair by hand.
  1. Run `bluetoothctl`, then `agent NoInputNoOutput`, `default-agent`, `scan on`.
  2. Wait for "…Display", then `pair <address>` and `quit`.
  3. Run `sudo easyscreen-pi pair` once to save the address.
- **"rtl_power not found" / "no RTL-SDR plugged in"**: run `sudo apt install rtl-sdr`, check the dongle, restart. The
  installer blocks the TV driver that grabs it.
- **Two dongles swap places after a restart:** give them serials (`rtl_eeprom -d 1 -s 00000002`) and set `device0` /
  `device1`.
- **No GPS:** the puck must show up as `/dev/ttyACM*` or under `/dev/serial/by-id` with u-blox / GPS in its name
  (`[area] gps_port` can name it).
- **The Spotter shows on the display by itself, not as "Pi box":** it's older than 0.2.0. Flash it from the tab.

## Files

- `easyscreen_pi/` is the program:
  - `web.py`, `control.py`: the phone page
  - `eventlog.py`: drive log and learning
  - `maps.py`: offline map and places
  - `storage.py`: the USB drive
  - `updater.py`: updates
  - `persist.py`: saving through the read-only card
  - `hub.py`: decisions
  - `spotter.py`: USB
  - `sdr.py`: rtl_power and the burst detector
  - `radio.py`: area and dongles
  - `freqs.py`: FCC channels
  - `gps.py`
  - `display.py`: Bluetooth
- `install.sh`, `easyscreen-pi.service`, `guard.sh` (rollback), `easyscreen-pi.conf` (every setting, with notes)
- `freqs/`: per-state channel files, from the monthly Action
- Tests: `test/pi/run.sh`. No Pi needed: they use a fake Spotter, a fake rtl_power, a fake FCC file and a fake
  Bluetooth stack.

### Updating from an older Pi version with SD protection enabled

Pi 0.3.10 detects SD protection from the mounted root filesystem, not just the boot
command line, and uses the same detection in the startup rollback guard. It
stages its program on the underlying SD filesystem, verifies downloaded
files before swapping, retains the previous program for rollback, and reboots
when SD protection is enabled. This avoids the OverlayFS directory rename
`Invalid cross-device link` failure. Maps, settings and USB drive logs are not
part of the program swap.

If your existing 0.3.8/0.3.9 updater encounters that error, the fixed updater
cannot install itself through the broken rename path. For this one-time upgrade, use the
phone page's Tools > Unprotect the SD card (or `sudo raspi-config nonint do_overlayfs 1`
over SSH, followed by `sudo reboot`). After the reboot, install the validated
Pi program update from Update, verify the new version and connected equipment,
then turn SD protection back on in Tools. Do not re-image the SD card. Keep the
Pi powered and shut it down cleanly while protection is temporarily disabled.

System Health now shows BLE connection attempts, successful links, unexpected
disconnects, current/previous link duration and the last observed error. These
counters reset when the Pi service restarts; a disconnect callback does not
necessarily provide the underlying Bluetooth reason.

## Encrypted storage from the browser
Installer → USB backups → **Prepare encrypted storage**. Use the secure page (`https://<pi>:8443`); the Pi makes its own certificate, so the browser warns once. A new drive is erased and starts empty. To move existing data use **Move to an encrypted USB using your computer**. The SSH/offline commands still work for recovery.
