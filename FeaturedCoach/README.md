# Featured Coach

A Geometry Dash editor-side level audit and coaching tool.

## Compatibility

- Geometry Dash Android 2.2081
- Geode SDK 5.11.2
- Android 64-bit

## How to use

1. Install the built `.geode` package with Geode.
2. Open an editable level in the Geometry Dash editor.
3. Tap **FEATURE COACH** in the upper-right area of the editor.
4. Read the report and use the notes as a checklist while revising and playtesting.

## Current audit

- Total object count and horizontal/vertical level span.
- Object density across eight horizontal sections.
- Counts for standard blocks and standard spikes.
- Trigger-flagged objects and effect-trigger object IDs.
- Group assignment inventory and missing trigger target-group checks.
- Object ID inventory.
- Non-default color-channel usage.
- Coaching notes based on the structural scan.

## Important limitations

This is an editor-side structural audit, not an AI that can see or play the level. Object counts cannot reliably judge decoration quality, gameplay fairness, sync, originality, atmosphere, or fun. The report intentionally avoids claiming to predict or guarantee a Featured rating. Playtest the level and get feedback from other players.

The tool checks group-target references conservatively; trigger systems can intentionally use indirect chains, so every flagged group should be reviewed manually before changing it.
