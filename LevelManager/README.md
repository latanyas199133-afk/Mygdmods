# Level Manager

A second Geometry Dash Geode mod project, targeting Android64 / Geometry Dash 2.2081 / Geode 5.0.0.

## Planned features

- Empty Level Cleaner with strict empty-level detection, a preview/selection step, a Recycle Bin, and verified restore support.
- Follower Counter using supported Geometry Dash profile data.
- Pinned User Levels with a persistent local pin list.

## Safety requirements

- The initial cleaner is detection-only.
- Never classify a level as empty unless its saved level data can be read and parsed successfully and the object data is positively confirmed empty.
- Unknown, malformed, or unreadable data is never eligible for cleanup.
- Every candidate must be backed up and the backup verified before any removal is even considered.
- Restore must be tested, including across game restarts, before removal is enabled.
- No automatic deletion and no permanent deletion without a separate explicit confirmation.
- If any safety precondition fails, skip the level and explain why.
- No saved levels may be deleted or modified during current development.

## Current state

The starter mod adds a Level Manager button to the main menu. It performs no level deletion, level modification, or online requests yet. The three feature panels are still under development.

Starter project branch: `level-manager-start`.

## Build status and blocker

The latest Android64 workflow run (run 50316929761, December 18, 2026) confirms that the SDK-selection fix worked: CMake configured and the build began compiling. The workflow then failed while compiling the Geode bindings, before the Level Manager source was compiled.

Exact compiler error:
`Geode/cocos/platform/win32/CCFileUtilsWin32.h:58:18: error: class member cannot be redeclared`
The same header declares `bool init();` at line 50 and `virtual bool init();` at line 58. The failing translation unit is the generated GeodeBindings unity source, which includes `CCFileUtilsWin32.cpp`. This is a conflict inside the SDK/bindings build, not an error reported from Level Manager's `src/main.cpp`.

The workflow uses `sdk: given`, which selects the SDK version declared in `mod.json`. The declared minimum remains Geode 5.0.0; Geometry Dash remains 2.2081; target remains Android64. Do not raise the minimum runtime or patch third-party SDK headers as a workaround without proving compatibility and identifying a supported upstream fix.

Current blocker: Android64 compilation of Geode's generated bindings fails on the duplicate `CCFileUtilsWin32::init` declaration. No installable `.geode` artifact has been confirmed. No in-game test has been performed. The Level Manager source has not yet been reached by the compiler.

The starter mod remains non-destructive. The Empty Level Cleaner is read-only; no saved levels are touched.

## Development milestones

### Milestone 1 — safe shell
- Main-menu entry point.
- Separate feature sections.
- No destructive or network behavior.

### Milestone 2 — empty-level inspection (read-only)
- Enumerate only the local saved-level records exposed by the supported GD/Geode API.
- Read each candidate's saved object data without changing it.
- Report only positively confirmed zero-object levels.
- Treat missing, malformed, encrypted/unknown, or unreadable data as **unknown**, never empty.
- Show a review list with level name and stable local identifier.
- Re-scan before any later action so stale results cannot be used.

### Milestone 3 — Recycle Bin before any removal
- Define a versioned backup record containing the complete original saved-level payload and metadata needed to restore it.
- Write backup atomically to mod-owned storage.
- Read it back and verify its checksum and required fields.
- Only then consider removing the original record through a verified supported API.
- If the API cannot safely remove one record without affecting others, do not implement deletion.
- Restore creates the original level from the backup, verifies the restored payload, and only then marks the bin entry restored.
- Never auto-empty the bin. Permanent deletion requires a separate confirmation.

### Milestone 4 — follower information
- Identify supported profile/follower endpoints and rate limits before implementation.
- Display unavailable/error states honestly; do not scrape credentials or bypass access controls.

### Milestone 5 — pinned user levels
- Store pins locally with level ID, creator ID/name snapshot, and timestamp.
- Re-fetch level details when opening a pin; handle deleted/private/unavailable levels.
- Pinning must not modify or re-upload the original level.

## Required safety test matrix

- Empty level versus one-object level.
- Level with editor metadata but no placed objects.
- Unreadable and malformed level data.
- Duplicate names with different IDs.
- Large level collection and interrupted scan.
- Backup write failure, partial write, and checksum mismatch.
- App shutdown/restart after backup but before any removal.
- Restore after restart; verify original data and metadata.
- Existing level with same name during restore.
- Storage full / permission failure.
- Repeated restore and repeated cleanup attempts.
- Verify unrelated saved levels remain byte-for-byte unchanged.

**Release gate:** destructive cleanup remains disabled until all backup/restore tests pass on supported Android and desktop targets, and the implementation uses a confirmed per-level save API. A successful compile alone is not a safety test.
