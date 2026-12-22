# Batch 10A–10C: portable archive-review package contract

## Scope and separation
Batch 9 introduced an optional archival envelope around an existing format-1 automatic report. Its export digest is a consistency check; its timestamp is a claimed export time, not an observation interval. The original evidence is preserved by the EXE importer and its read-only provenance audit. No contributor identity, interval, reset epoch or independent label is invented.

Batch 10 uses a separate inspection-only document; it is neither a raw report nor a firmware/Windows executable update nor a database backup. The existing Pi/EXE updaters and provisioning flow remain unchanged. The EXE builder reads archive-quality counts using the existing audit; no database mutation, automatic package generation, network transmission, installation or runtime configuration change is introduced.

## Versioned contract v1
- `kind`: easyscreen-review-package; `format`: integer 1; `purpose`: offline-archive-review.
- `producer`: product easyscreen-intelligence-manager and bounded software version string (informational, not a compatibility gate or verified identity).
- `report_formats`: unique explicitly supported kind/format pairs. This first payload identifies easyscreen-radar-learning format 1 and, when metadata-consistent snapshots exist, easyscreen-archive-export format 1. Manual reports are not part of these summary counts.
- `payload`: independently versioned kind/format/data. archive-quality-summary format 1 has integer stored_snapshots, valid_snapshots, receipt_linked_snapshots, metadata_consistent_snapshots in nonincreasing order, each in [0, 2^63-1]. These count separate levels of archival evidence completeness, not accuracy or independent observations.
- `content_sha256`: SHA-256 of canonical JSON of every other top-level field. Canonical JSON uses UTF-8, sorted object keys, ASCII escaping, no whitespace, no NaN/Infinity. Array ordering is retained. Unknown keys, unsupported versions, duplicate keys, malformed JSON and documents outside 1–65536 bytes are rejected.

The checksum does not authenticate the producer or provide tamper resistance against a party that can recompute it. All successful inspections explicitly report authenticated=false and install_authorized=false. No path, command, script, device identifier, raw measurement or location is included.

## Extension policy
Keep envelope, source report and payload format versions independent. Add a reviewed kind/version entry for each supported source format and an explicit validator for each supported payload schema, including any payload-specific source compatibility rules. Existing v1 contract behavior stays frozen; unsupported versions fail closed, and an incompatible envelope requires a new envelope handler/version. Producer version changes alone must not invalidate readable formats. Future source-report parsers and evidence translation remain separate from this package inspector; never silently coerce or discard archived submissions. New validators must not loosen old ones.

The pure standard-library review_package module and contract vectors are deliberately mirrored in both repositories for offline operation without cross-repo runtime dependencies. Changes require coordinated tests in both repos; preserve the v1 reference checksum and add new golden vectors for new versions. Local tests cover deterministic encoding, strict parsing, bounds, tampering, compatibility, and the lack of installation authority; the EXE integration tests also exercise unchanged archive contents.

## Deferred
Batch 10D and later: separately review trust and any proposed staging/recovery policy before wiring a package into a UI or workflow. Neither an inspection pass nor archive-quality counts imply deployment approval. No analytical profile or deployment, no archive schema migration, no physical USB/hardware changes.

## Batch 10D: view-only inspection and trust rules

The Intelligence Manager's **Export review package** button saves a v1 package.
The Pi's **Service tools** page opens one and shows the four counts. The Pi
keeps nothing: no staging, storage, database change or configuration change.

A v1 package is unauthenticated: anyone can make one with a matching checksum.
Before any package may change anything on a Pi, a later batch must add, and
have reviewed, all of: a signature verified with a public key shipped in the Pi
software, with the private key kept off the Pi and out of both repositories; a
new format version (v1 stays inspection-only forever); replay and downgrade
protection; a bounded, allow-listed payload with no code or paths; explicit
owner confirmation on the Pi; and a tested rollback of whatever it changes.
