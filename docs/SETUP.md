# Setup guide (no technical knowledge needed)

## What you need

- A **radar detector** from the supported list: a Uniden that works with the R/Tach app (R4, R4W, R8, R8W, R9, or R9W), a **Radenso DS1** (T4-S3
  and CYD, early support), a **Valentine 1 Gen2**, an **Escort** Redline 360c, MaxCam 360c, or Max 4, or a **Cobra RAD 700i** or **RAD 490i**. Also available but not yet tried on a display: Escort Redline Ci 360c, Max 360c, Max 360c MKII, Max 360 MKII, and Max 3, and Cobra RAD 480i and DualPro 360. All the Unidens but the R9 have been tested on a T4-S3. The DS1 on the CYD has not been tested yet.
- **One display board**, any of these:
  - **"Cheap Yellow Display" (CYD)**, model **ESP32-2432S028R** (2.8" touch screen, lowest cost).
  - **LilyGO T4-S3** (2.41" AMOLED, sharper and brighter).
  - **Elecrow CrowPanel Advance 3.5"** (ESP32-S3).

  Buy the exact model: similar-looking boards need different software.
- A **USB cable** that carries data, not only power, to install the software once from a computer.
- A **USB power source in the car** for the display, like a USB port or a 12 V USB adapter.
- Optional: your phone with the **Uniden R/Tach** app.

## How it connects

The detector can only talk to **one** Bluetooth device at a time, so the display sits in the middle:

```
  Detector  <---- Bluetooth ---->  Display  <---- Bluetooth ---->  Phone (R/Tach)
```

- The **display** connects to the **detector**.
- The **phone** connects to the **display**, not to the detector. Only phones you paired with the display can connect
  (see step 5).
- **Don't connect your phone straight to the detector.** If the phone holds the detector's single connection, the
  display can't connect, and it shows "Searching".

## Step by step

Do these in order: **install, connect the detector, then the phone (optional).**

1. **Install the software on the display** (one time). On a computer, open the
   [web installer](https://jimmyhaffawi.github.io/EasyScreen/) in Chrome or Edge and plug in the display with the data
   cable. Pick your board, a look, and the **Real** build (Demo only shows pretend alerts), then click
   **Flash to display**.
2. **Free the detector.** If your phone has been connecting to the detector, close R/Tach and turn Bluetooth off on the
   phone for now, so it doesn't grab the detector first. If the detector shows up in the phone's Bluetooth list, remove
   it there.
3. **Put the detector in Bluetooth pairing mode.** It's in the detector's menu under **BT Pairing** (on the R8W:
   press MENU, choose BT Pairing, press MENU).
4. **Power the display** from the car's USB port. It finds the detector and pairs by itself. The top of the screen
   shows the detector's model when it's linked. You only do this once; after that the display reconnects on its own
   every time the car starts.
5. **Optional: pair your phone with the display.** The display works like the detector here: a phone can only pair
   while the display is in **pairing mode**.
   - The first time (no phone paired yet), pairing mode turns on by itself for 3 minutes after the display starts.
   - Any other time: open the display's menu and tap **Pair phone**. Pairing mode stays on for 2 minutes.
   - While it's on, the top of the screen shows **Pairing mode** and the time left.
   - Turn Bluetooth back on, open R/Tach, choose the entry that ends in **@Display** (for example "R8W@Display"), tap
     **Connect**, then **Pair**. If the phone asks "Pair with R8W@Display?", answer **Pair**. Don't pick the detector's
     own name.
   - When the phone is paired, pairing mode ends and the top of the screen shows a phone icon and **Phone**.
6. **From then on it's automatic.** A paired phone reconnects by itself whenever the display is on and R/Tach is open,
   also after the display restarts. Up to 4 phones can be paired (iPhone or Android). Pairing a fifth phone removes the
   one paired longest ago.

## Menu names by board

This guide says "Menu > Detector" and similar. On some screens the names sit one level down:

| To do this | CYD and T4-S3 | CrowPanel |
| --- | --- | --- |
| Choose a detector | **Detector** | **Connections > Select detector** |
| Pair a phone | **Pair Phone** | **Connections > Pair phone** |
| Remove paired phones | **Forget Phones** | **Connections > Paired phones** |
| Turn the detector link off | **Radar Link** | **Connections > Radar link** |
| Update the software | **Software Update** | **System > Software update** |

The Strata look groups some of these under **Connections / More**.

## Settings from the web installer

With the display plugged in by USB, step 4 of the web installer changes its settings, including your look's own options
(Strata, Scope, Horizon, Redline, Valentine and the CrowPanel looks need display version 1.5.16 or newer). On a T4-S3,
confirm the installed look there first.

## Updating

You only need the computer the first time. After that, update over Wi-Fi:

1. Park, and open **Software Update** on the display.
2. Choose your home Wi-Fi and type the password (on the CrowPanel, do this first under **Connections > Wi-Fi setup**).
3. Tap to install. Bluetooth pauses, the display restarts, and your look and settings stay.

The Wi-Fi needs internet access. If an update fails, try once more before doing anything else.

### If Wi-Fi updating doesn't work (CYD)

You can upload the update file from a phone or computer:

1. In the web installer, choose the CYD and your look, and click **Download update file**. Do this while you still have
   internet.
2. On the display, open **Menu > Diagnostics** and tap **Wi-Fi log**.
3. Join the Wi-Fi network `R8CYD-LOG` (the password is on that screen; before 1.5.17 it was `update123`). It has no internet.
4. Open `http://192.168.4.1/update`, choose the file, and press **Upload and update**.

If the page says "not an app update file", you chose the full `-full-0x0.bin` image. Use the file from the download
button instead.

### Reinstalling over USB (CYD and T4-S3)

Flashing again from the web installer keeps your detectors, paired phones and settings. Writing a `-full-0x0.bin` with
another tool erases them. If that happens (or you are coming from a version older than 1.1), put each detector in BT
pairing mode once, remove the old "@Display" entry on your phone, and pair the phone again.

## Valentine 1 Gen2

The Gen2 has Bluetooth built in, so no adapter is needed. Turn on Bluetooth on the V1, close any V1 phone app (the V1 takes one
Bluetooth connection at a time), and pick "V1 Gen2" in Menu > Detector. There is no pairing step. The display shows the V1's
alerts (band, frequency, strength, direction, several at once) in red, like the V1 itself, and MUTE / UNMUTE work. The V1 has no GPS,
so the idle screen shows its battery voltage and its mode (All Bogeys, Logic, or Advanced Logic) instead of speed, and there is no
LOCK OUT. The V1's own button mutes an alert but doesn't unmute it. UNMUTE on the display does. Changing V1 settings from the display
is not available.

Tested on the LilyGO T4-S3 with a real V1 Gen2: Ka, K, and laser alerts, mute, and unmute. Not tested yet: the CYD with a V1, and the
phone relay with a V1 (the display shows up as "V1G2 Display" for V1 apps). Please report what you see.

## Radenso DS1 (early support)

Pair the DS1 like a Uniden: BT pairing mode on the DS1, then pick it in Menu > Detector. The display shows up as
"DS1@Display" in the Radenso Nexus app. Laser alerts, mute, and the Nexus app connection have been tested. Radar alerts,
LOCK OUT, and changing settings from Nexus have not. The CYD build has the same DS1 support (added in this version) but has not been tried with a DS1 yet. Changing DS1 settings from the display is off on both boards.

## Cobra RAD 700i

Turn off Bluetooth on any phone that runs the Cobra Drive Smarter app (the RAD 700i takes one Bluetooth connection at a
time), then pick "RAD 700i" in Menu > Detector. What works:

- **Alerts:** band, frequency, and signal strength. Laser alerts show the gun's pulse rate (for example "LASER 125 PPS").
  The RAD 700i has no arrows.
- **MUTE and UNMUTE.**
- **LOCK OUT** on X and K alerts, **UNLOCK** on a locked-out alert. The Cobra saves a lockout by GPS location and uses it
  the next time you pass that spot, so the alert on screen keeps going and the display says "Locks out next time". Next
  time, that alert shows grey with LOCKED OUT. The detector needs a GPS fix for lockouts.
- **Sensitivity** on the idle screen. A long press steps Auto, Low, Medium, High, Extreme.
- **Menu > Detector > Cobra Settings:** Sensitivity, Quiet Drive, Auto Mute, Laser, K, Ka Super Wide, MultaRadar, and
  Display Color. Each tile shows what the detector reports. Tap a tile to change it. The new value shows once the
  detector confirms it.

Tested with a real RAD 700i: alerts, laser pulse rate, mute, and lockouts made with the detector's own buttons. Unmute,
lock out, unlock, and the settings are sent exactly the way the Cobra app sends them, but haven't been tried from the
display yet. Please report what you see. The CYD build has the same Escort and Cobra link but hasn't been tried with them
yet. There is no phone app connection through the display for Escort or Cobra detectors.

## Escort Max 4 and Cobra RAD 490i

Turn off Bluetooth on the phone that runs Drive Smarter, then pick "Max 4" or "RAD 490i" in Menu > Detector.

- **Max 4:** alerts with band, frequency, and signal strength (no arrows, the Max 4 has none), MUTE, and the sensitivity
  on the idle screen (a long press steps through the detector's own list). There is no UNMUTE, same as the Redline and
  MaxCam.
- **RAD 490i:** the same as the RAD 700i above (alerts, MUTE and UNMUTE, sensitivity, Cobra Settings) except two things.
  It has no GPS, so its alerts get no LOCK OUT or UNLOCK. It has no display color setting, so Cobra Settings has no
  Display Color tile.

The **Escort M2** dash cam shows up in Bluetooth scans like a Cobra, but it is a camera, not a detector. The display never
lists it and never connects to it.

## Switching to a different detector

The display remembers the detector it's paired with and goes back to it. It can keep up to 6 detectors in the
**Detector** picker, and switching between ones it already knows takes about 4 to 7 seconds. To use another one:

1. On the display, open the menu and tap **Detector**. It lists the detectors it can see, with "connected", "paired
   before" or "needs BT pairing mode" under each name.
2. If the detector has never been paired with the display, put it in **BT pairing mode** first.
3. Tap it. The display shows "Connecting to R8..." and then "Connected". It doesn't restart.
4. The display's Bluetooth name changes to match (for example "R8@Display"), so pick that entry in the phone app once.

The list shows up to 6 detectors. With more than that switched on nearby, switch the others off.

A mute you tap on the display stays muted, even when the detector's Quiet Ride would unmute it a moment later.

## What the top of the screen shows

- **Phone** with a phone icon: a paired phone is connected and receiving alerts.
- **No phone**: no phone is connected. The display works on its own.
- **Pairing mode 1:45**: the display accepts a new phone for the time shown.

## If something doesn't work

- **The display keeps saying "Searching":** make sure no phone is connected to the detector (step 2), then put the
  detector in pairing mode again (step 3).
- **Highway Radar (Android) doesn't list the display under its Uniden detectors:** this is a known limit, see issue #2 on
  GitHub. R/Tach and Radenso Nexus find the display.
  iPhone apps can't see Bluetooth addresses, so this limit does not apply to them.
- **R/Tach doesn't show the display:** wait until the display shows the detector's model (it needs to link to the
  detector first), then search again in the app.
- **R/Tach says "Pairing rejected":** the display isn't in pairing mode. Tap **Pair phone** in the display's menu, then
  try again within 2 minutes.
- **A phone that used to work no longer connects:** remove the "@Display" entry from the phone's Bluetooth list, tap
  **Pair phone** on the display, and pair again.
- **Selling the display or giving away a phone:** open the menu, choose **Forget Phones** (see Menu names), and confirm. Every phone has to
  pair again; the detector stays paired.
- **I want to use the phone without the display for a while:** open the display's menu and turn **Radar link** off.
  That frees the detector for the phone.
- The **Diagnostics** page in the display's menu shows what the display is doing, which helps when reporting a problem.
