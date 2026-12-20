# Secure USB backups (development branch)

The USB backups page creates a portable `.tar.age` encrypted archive, verifies
every payload hash and the SQLite snapshot, and supplies an authenticated file
download. It does not format, unlock, migrate, restore, or delete any drive.

## Before using the page

- Keep the Pi parked and on reliable power. Do not use other applications to
  modify the data USB or the backup destination during the backup.
- The active EasyScreen data USB must be available at its usual
  `/mnt/easyscreen-usb` mount, with an unambiguous filesystem identity.
- An administrator must mount a **separate** writable EXT4 USB volume at
  `/mnt/easyscreen-backups` before starting the service or creating a backup.
  Identify it by its actual stable device identity, not a guessed /dev/sdX
  path. Do not leave this secondary drive connected but unmounted at boot.
  The backup code never mounts or formats it. The service skips the dedicated
  mounted backup volume when selecting its normal data drive.
- The trusted system-installed age v1 CLI must be available. No custom
  encryption or plaintext archive fallback is provided.
- For an unencrypted EXT4 backup destination, the temporary SQLite snapshot
  uses /run tmpfs and requires no active swap. For an independently mounted
  LUKS-backed EXT4 backup destination, the snapshot can instead be staged
  within its private encrypted filesystem. Unsupported or ambiguous system,
  swap or USB identities disable backup creation.

## Open the installer securely

The existing Pi web server is plain HTTP. Do not enter backup recovery secrets
via the normal LAN page. Establish SSH with a previously verified Pi host key:

```text
ssh -L 127.0.0.1:8080:127.0.0.1:80 <pi-user>@easyscreen-pi.local
```

Replace the account and remote port with the configured values. Keep SSH
connected, open http://127.0.0.1:8080 in your browser, and sign in with your
existing Pi web credentials. The SSH connection protects the forwarded traffic;
the backup API requires the loopback peer, local Host and matching POST Origin.
Untrusted forwarded headers are not accepted. Do not publish this port or
proxy the loopback interface to the network.

Go to **Maintenance → USB backups**. Enter and confirm an independent recovery
passphrase of at least 16 printable characters; retain it securely outside the
Pi. Create and verify the backup. The service may continue logging to SQLite;
the archive includes a consistent snapshot rather than copying the live WAL.
Existing EasyScreen preparation/update tasks and maintenance are excluded
during the backup. If non-database source files change, the job fails closed.

Download the verified ciphertext and retain an independent copy. A downloaded
copy is not itself independently verified just because the server copy passed.
The UI reports its SHA-256 so independent copies can be compared. Keep the
passphrase independently of the drive and the Pi.

Recovery-verification results are bound to the current file identity, and are
held only until service restart; a later verification can authenticate a
portable archive but does not establish that it matches the original source
inventory. Retain any older archives until an actual restore has been
validated. Failed verification or a missing source match never authorizes
formatting. There is no delete control in this batch.

## Development status

This is development-branch implementation. The full simulated suite, actual age
round trip, protected-overlay Pi testing, hot-unplug behavior, and independent
copy recovery are outstanding. Do not deploy or use this as the sole copy
before those tests pass. Future migration needs independent-copy verification,
fresh source identity and inventory checks, and explicit destructive-operation
authorization; the current backup page cannot grant that authorization.


## S6 — Conversion safety foundation

The USB backups page now has a **read-only conversion readiness check**.
It reports the exact current plaintext USB partition and the installed
cryptsetup/e2fsprogs dependencies. It cannot initiate conversion.

The offline migration preparation code requires:

- The normal EasyScreen service stopped and, for future execution, inhibited
  from restarting until the restore succeeds.
- A single existing plaintext USB partition, stable filesystem/partition
  identifiers, serial or WWN, and kernel disk sequence. System or swap disks,
  multiple partitions, bind/nested mounts, ambiguous identities and active
  block-device holders are excluded.
- The source mounted read-only in all visible mount namespaces while the
  final backup is generated. An older live backup cannot substitute for
  this final frozen-source backup.
- Two separate directly mounted EXT4 recovery USB disks, at
  `/mnt/easyscreen-backups` and `/mnt/easyscreen-backups-copy`.
  Both copies are independently decrypted, verified against the final
  manifest, and compared by ciphertext SHA-256. They must not share the
  source's physical disk or each other's physical disk. A PC-only downloaded
  copy is not yet supported as the second independently validated copy.
- Enough estimated target capacity for LUKS and EXT4 overhead, and a later
  measurement of actual filesystem capacity and free inodes before restore.
- After unmounting, recheck both recovery file identities and ciphertext
  hashes, confirm the target has not changed, and acquire an exclusive
  read-only kernel block-device claim. These checks do not by themselves
  grant write access or formatting permission.

The planned conversion retains the existing partition table. After an
explicit future partition-specific confirmation and a validated offline write
claim, it first overwrites the complete logical data partition, initializes
LUKS2, provisions and tests separate recovery/automatic-unlock keyslots,
then creates journaled EXT4 inside the validated encrypted mapping.
Restore must complete and be verified before the normal service resumes.
No destructive commands are executable in this batch: the command plan uses
symbolic verified-device/key handles, rather than usable /dev paths.

Formatting alone does not remove old plaintext. One complete logical overwrite
reduces exposure through ordinary block-device access, but flash wear leveling,
remapped sectors, and data outside the selected partition are not guaranteed
to be sanitized. For higher-assurance privacy, prefer migrating onto a new
encrypted drive and retaining/control-disposing of the old media separately.
A long overwrite and conversion require stable external power; the journal
cannot guarantee application writes that were not committed before power loss.

Any interrupted destructive stage must be treated as recovery-required.
Automatic retries, repeated formatting, forced unmounting, and fallback to
plaintext are not permitted. S7 key provisioning, S8 restore/worker
integration and S9 consolidated testing are prerequisites for enabling the
offline conversion engine.
