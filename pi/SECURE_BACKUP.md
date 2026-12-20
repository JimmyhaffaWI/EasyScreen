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
