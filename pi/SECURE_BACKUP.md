# Secure USB backups (design and development notes)

To back up or restore, follow [BACKUP.md](BACKUP.md). This file records how the feature was built and checked; some
sections describe earlier stages.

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


## S7 — Automatic unlock (development branch)

The offline migration worker will generate a random 64-byte automatic key
and planned LUKS2 and EXT4 UUIDs **before** the first destructive write.
The enrollment is stored only in the Pi's private persistent system
directory `/etc/easyscreen-pi-secure` (directly under the verified
read-only SD backing filesystem when OverlayFS is active). The existing
SD remount lock is used for an atomic, durable initial write. An existing
enrollment/key is never replaced. A pending record or an invalid/missing
previously enrolled key blocks data recording on all USB drives. It cannot
silently switch to plaintext. The S8 verified restore worker must implement
the pending-to-active transition; this batch cannot activate a new enrollment.

A separate drive recovery passphrase is required for the new LUKS2
container and must differ from the portable backup passphrase. The offline
keyslot helper delivers credentials over stdin and an anonymous memory FD,
checks both independent keyslots, and never initializes a LUKS header or
deletes a slot. The random automatic key is not a recovery passphrase and
is not included in the USB archive.

For an active enrollment, the service checks the original USB hardware
identity, partition UUID, LUKS2 UUID, current kernel disk incarnation,
device mapper identity and physical ancestry, EXT4 UUID, journal flag,
mount ownership and restored database. It then mounts the verified mapper
using ordered journaling, errors=remount-ro, nodev, nosuid and noexec.
The existing SQLite WAL and FULL synchronous mode remain unchanged.
The service will retry a missing enrolled USB through its existing
reconnection ticker; no forced unmount or unrelated mapping closure is
permitted. Clean service shutdown closes the database before attempting to
unmount and lock the encrypted volume. Sudden power loss can still lose
uncommitted writes; no filesystem can promise that a failing flash drive
will preserve all data.

An automatic key stored on the Pi protects against removal of the data USB
alone. It does not protect against theft of both the Pi/system drive and
the USB, or a privileged compromise of the Pi. Retain the independent
drive recovery passphrase and portable backup passphrase outside the Pi.

Normal plaintext storage is unchanged for an unenrolled supported Pi.
Ambiguous system mounts, active swap ancestry, unavailable dependencies,
missing disk sequence, incorrect credentials or an invalid enrollment fail
closed. Actual age/cryptsetup interoperability, protected SD persistence,
hot unplug/replug, startup/shutdown and abrupt-power-loss testing remain
for S9. No migration has been enabled or deployed.


## S8 — Offline restoration and interruption recovery (development only)

The offline conversion worker and supervised restore-resume function are
implemented behind a source-code disabled gate. No HTTP endpoint or CLI
can execute the migration. The original source must be offline/unmounted,
the service stopped, two independent recovery drives verified and the
actual supplied backup passphrase authenticated again before the first
write. The pending enrollment and private evidence checkpoint are
durably saved on the system disk before overwrite. The worker attempts a
complete logical partition overwrite with readback (not a guarantee of
physical flash remanence removal), LUKS2 initialization, two tested key
slots, journaled EXT4 creation inside the verified mapper and filesystem
check. It never formats a whole disk.

Restore streams the archive into a root-private staging directory on the
new encrypted EXT4 only. It checks age authentication, exact manifest
hashes, SQLite integrity, and the actual staged tree. It publishes without
replacing existing entries, fsyncs, and rereads the complete published
tree and database before activating the existing automatic key. Both
portable encrypted backup copies remain intact.

After interruption, pending enrollment blocks normal data recording.
The checkpoint records the last completed stage and the exact ciphertext
and manifest digests, but no passwords. A supervised retry is possible
only after filesystem creation was durably recorded, with both recovery
drives and the independent backup passphrase. It can restore an empty
target or validate an already fully published tree; partial data or a
staging directory is not automatically deleted or overwritten. Earlier
interruptions require supervised inspection, not automatic reformat.
The service is not automatically restarted by either worker.

S9 must verify actual age/cryptsetup/mke2fs pinned-FD compatibility,
privileged Pi mount and SD persistence, service ownership/exclusion,
power-loss scenarios and the entire restore/automatic-unlock lifecycle
on disposable media. The worker must not be enabled before those checks.


## S9 — Consolidated regression validation

Local S9 validation of the secure-storage branch: 123 tests discovered,
122 passed, 1 skipped because the real age CLI is absent in the local
execution environment. The test suite includes simulated USB topology,
key provisioning, mount exclusion, offline backup proof, archive/SQLite
verification, full-tree restore streaming, late authentication failure
and the disabled conversion gate. All tests use synthetic data. Local
test execution did not format, mount or access a real data USB.

A branch-only GitHub workflow installs the actual age utility and runs
the same focused suite, including the real encryption, decryption and
restore-sink integration test. Its result must be checked before calling
the age interoperability test validated. It does not publish a release
or run on main.

Physical Pi validation is still required: disposable storage only, USB
and SD boot/overlay protections, cryptsetup pinned-device FD and keyslot
semantics, journaled EXT4 formatting/checking, pending and active durable
enrollment, independent-copy reauthentication, automatic unlock and
recovery after interruptions. Never test destructive conversion on the
existing intelligence USB. The format/restore execution gate remains
disabled; no live migration authorization follows from unit-test success.


## S9.2 — Hosted, disposable LUKS2 / EXT4 integration

The existing branch-only hosted Linux workflow runs a privileged integration
fixture after the automated regressions. It creates a new private 320 MiB
image and allocates its own loop device, confirms backing-file identity,
kernel device incarnation and mapper ancestry, and never accepts an external
device or enables production migration. The fixture verifies the production
target selector rejects the loop. It exercises exclusive logical overwrite
and readback, pinned-FD LUKS2 format, the production keyslot helper with a
mocked USB enrollment boundary, wrong-key rejection, pinned-FD journaled
EXT4 format/fsck, protected mount, actual age restoration, rejection of a
nonempty interrupted staging directory, retained copies, clean lock/reopen
with both keys and a plaintext fixture marker check on the locked image.

The fixture copies are on the hosted runner, not independent physical
backup drives. Physical USB identity, persistent SD enrollment, true abrupt
power loss, complete offline conversion worker and actual Pi startup/shutdown
remain unvalidated. No production gate is changed. The local environment
cannot execute privileged disk tests; the GitHub job result must be checked.


## S9.3a/b — Opt-in Pi hardware test development kit

The secure-storage branch workflow packages a Pi-only development artifact
after successful regressions and hosted loop testing. It does not publish
a normal update or release. The archive contains the Pi package, the
synthetic loop fixture, an opt-in build marker, an installation/rollback
script and the workflow provides SHA256SUMS. Extract and verify on a trusted
computer/Pi; the original service package is retained by the development
installer. Disable SD overlay protection and reboot before installing;
the preserved configuration and data are not replaced. Roll back with
`sudo bash install-dev-test.sh --rollback` from the extracted kit.

Connect only a spare supported USB with one partition and at least 512 MiB
free. Open the existing authenticated installer over an SSH tunnel and
select USB backups > Spare USB hardware test. The test is hidden or
unavailable in an unmarked production build. Inspect and type the exact
partition/incarnation confirmation. Keep power connected. The test uses
a newly created 320 MiB image anchored to the mounted spare USB, a private
mount namespace and synthetic keys/data. It runs the same real age/LUKS2/
EXT4 lifecycle as S9.2 and reports pass stages. It never formats the
physical USB or enables production enrollment/migration. On failure the
test may retain the disposable image for supervised inspection; do not
retry repeatedly without checking available space.

This is deliberately the first hardware-validation step, not a raw disk
conversion, persistent SD key enrollment, independent physical backups,
or an abrupt power-loss test. Those remain required before the actual
migration feature can be enabled.


## Pi 0.3.20 — Normal updater access to the isolated hardware test

The Pi's regular main-branch updater downloads the now-packaged synthetic
hardware fixture as Python source and verifies the Git blob hash. A normal
update no longer requires the separate development archive/marker to see
the hardware image test. The underlying fixture is shared with the hosted
integration runner; it never formats a physical USB or activates a
production enrollment. Authenticated localhost/SSH-tunnel access, exact
partition/incarnation confirmation, root-owned non-writable package checks,
system USB exclusion and the production conversion-disabled gate remain
required. Missing system tools are reported before starting a test. If
necessary, install age, cryptsetup, e2fsprogs and util-linux with stable
power and Internet access while SD overlay protection is temporarily off,
then restore SD protection. No new automatic package installation is
performed by the Pi update. Test only while parked, with a spare USB and
reliable power. Do not cut the power during this isolated test. Physical
partition migration, durable key enrollment and sudden-power-loss recovery
are still not validated.


## Browser backup drive and restore (development branch)

On the secure page, **Mount backup drive** mounts the one unused EXT4 USB and
**Release backup drive** unmounts it. Under **Prepare encrypted storage**,
choose a saved backup to restore it onto a new drive. The whole backup is
authenticated before anything is erased, and it is only read. Restore accepts
backups made on the USB backups page and stored on the backup drive; it does
not upload from a computer. An unencrypted backup drive still needs swap off.
If a setup is interrupted, cancel it, reformat the half-prepared drive on a
computer and start again.
