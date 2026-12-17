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

## Current state

The starter mod adds a Level Manager button to the main menu. It performs no level deletion, level modification, or online requests yet. The three feature panels are still under development.

Starter project branch: `level-manager-start`.
