# Back up and restore the Pi

Your drive log, learning, maps and state data live on the Pi's USB drive. A backup is one encrypted file holding all of
it. Only the Pi box needs this; the display on its own does not.

**Not yet proven on hardware:** treat a backup as an extra copy. Keep your original drive until you have restored a
backup and checked the result.

## New SD card, same drive

Set up the new card with the installer, plug in your encrypted drive, then on the secure page choose **Setup >
Reconnect my drive** and enter the drive recovery passphrase. Nothing is erased. Saved settings, the ride-along list
and Wi-Fi networks come back. Pair the display again.

The Pi keeps a copy of those settings on the drive (`settings-backup.json`). Wi-Fi passwords are stored there only when
the drive is encrypted.

## Backup file on your computer

**USB backups > Backup file for your computer**: choose a passphrase, tap **Make backup**, then **Download backup**.
No second drive is needed. It needs an encrypted (ext4) data drive. Offline maps are left out.

To restore, prepare or reconnect an encrypted drive, choose the file, enter its passphrase and tap **Upload and
restore**. The data that was on the drive is set aside (`easyscreen-before-restore`) until the next restore. Maps are
downloaded again once the Pi has internet. The drive needs free space for about three times the file's size.

The sections below use a second backup drive instead, and still work.

## What you need

- The Pi parked, on steady power, with its normal USB drive plugged in.
- A **second** USB drive for backups, formatted **ext4**. Windows cannot format ext4 on its own; use a Linux computer
  (or the Pi: check the drive's name with `lsblk` first, because formatting erases it).
- A **recovery passphrase** of 16 characters or more. Write it down and keep it away from the Pi. Nobody can reset it,
  and a backup cannot be opened without it.

## Make a backup

1. On the same network as the Pi, open **https://easyscreen-pi.local:8443** and log in with your Pi password. The
   browser warns once because the Pi makes its own certificate. Use this secure page for anything with a passphrase.
2. Plug in the backup drive. Open **Menu > USB backups** and tap **Mount backup drive**.
3. Under **Create backup**, enter the passphrase twice and tap **Create and verify backup**. You can close the page;
   the job carries on while the Pi has power.
4. When it has verified, **download a copy** to your computer or phone from **Saved backups**.
5. Tap **Release backup drive** before unplugging it.

Don't leave an empty backup drive plugged in while the Pi restarts: until it holds a backup, the Pi could start using it
for the drive log.

## Restore onto a new drive

Needs Pi **0.3.35** or newer: before that, **Check the drive** always reported that the drives could not be identified.

**This erases the new drive.** The backup must be on the backup drive; you cannot upload one from a computer.

1. Unplug your current data drive and keep it. Plug in the backup drive and tap **Mount backup drive**.
2. Plug in the new drive. It needs one exFAT, FAT32 or ext4 partition, as most new drives have.
3. Under **Prepare encrypted storage**, tap **Check the drive** and type the confirmation it shows. If it warns that
   the drive holds your current data, stop and check which drive is plugged in.
4. Choose a **new** drive passphrase (different from the backup's), pick your backup under **Start the drive with**, and
   enter the backup's passphrase.
5. Tap **Erase and prepare drive**. The whole backup is checked before anything is erased.
6. Check the drive map and Learning pages for your history.

If it is interrupted: tap **Cancel the unfinished setup**, format the new drive as exFAT on a computer, and start again.
Your backup is not changed.

## If something is refused

- **Missing tools** (common on a Pi set up before backups existed): **Menu > Tools & logs**, unprotect the SD card,
  then on the Pi run `sudo apt-get update && sudo apt-get install -y age cryptsetup e2fsprogs util-linux`, then protect
  the card again. This does not touch your USB drives.
- **Active swap prevents private RAM staging:** on the Pi run `sudo swapoff -a` (lasts until the next restart).
- **Backup drive not mounting:** it must be ext4, and the only unused ext4 USB drive plugged in.

Moving your existing data onto an encrypted drive has its own steps on the same page, under **Move to an encrypted USB
using your computer**. How the protection works is described in [SECURE_BACKUP.md](SECURE_BACKUP.md).
