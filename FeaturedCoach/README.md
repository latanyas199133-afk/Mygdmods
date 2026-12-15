# Featured Coach

An editor-side structural audit and coaching tool for Geometry Dash creators.

## Compatibility

- Geometry Dash Android 2.2081
- Geode SDK 5.11.2
- Android 64-bit

## Use

1. Install the `.geode` package with Geode.
2. Open an editable level in the editor.
3. Tap **FEATURE COACH** near the upper-right corner.
4. Use **AUTO FIX DUPLICATES** beneath the scan button to preview and confirm the conservative duplicate-block cleanup.
5. Review the report and playtest your edits.

## Current audit (v0.7.6)

- Total object count and horizontal/vertical level span.
- Object density across eight horizontal segments.
- Per-segment block, standard-spike, and trigger-flagged-object counts.
- Per-section distinct object-type counts to help spot repetitive sections, with coaching notes for object-heavy sections that use very few types.
- Warnings for unusually dense, sparse, or trigger-heavy sections.
- Neighboring segment density-change checks to flag possible pacing discontinuities.
- Near-identical object-position detection (objects within the same 2-unit position bucket), to help spot possible accidental duplicates or stacked gameplay objects.
- Trigger-flagged objects and effect-trigger object ID inventory.
- Group assignment inventory and missing direct trigger target-group checks, including reference counts.
- Object ID inventory and non-default color-channel usage.
- Exact serialized-data duplicate detection for ungrouped standard blocks, included directly in the audit report.
- Coaching notes based on the structural scan.

## First automatic improvement (v0.7.6)

- **AUTO FIX DUPLICATES** checks for exact duplicate plain standard blocks (object ID 1) with identical full serialized object data from Geometry Dash's own object serializer.
- It skips grouped blocks, linked-group blocks, and trigger objects, asks for confirmation before changing anything, and calls the editor's normal delete path. Back up the level first and inspect the result; undo behavior still needs in-game verification.
- This is deliberately conservative: it does not delete spikes, decorations, triggers, grouped blocks, or objects that merely look close together. It compares Geometry Dash's serialized object data rather than only position and transform values. The audit now reports the same duplicate count before cleanup is run.

## First automatic decoration action (v0.7.6)

- **AUTO ADD SKY ACCENTS** offers up to three Medium Cloud decoration objects (object ID 129) at spaced positions above the level's current highest object.
- Existing clouds close to a planned position are skipped, so repeated use does not keep stacking the same accents.
- A confirmation dialog describes the planned change before anything is added. Each created object is passed through Geometry Dash's normal editor object-creation path with undo recording enabled; use Undo once per added cloud to reverse it. Back up the level first and inspect the placement. This is a simple first decoration preset, not style-aware AI placement or an on-canvas ghost preview.

## First automatic decoration action (v0.7.6)

- **AUTO ADD SKY ACCENTS** offers up to three Medium Cloud decoration objects (object ID 129) at spaced positions above the level's current highest object.
- Existing clouds close to a planned position are skipped, so repeated use does not keep stacking the same accents.
- A confirmation dialog describes the planned change before anything is added. Each created object uses Geometry Dash's normal editor object-creation path with undo recording enabled; use Undo once per added cloud to reverse it. Back up the level first and inspect the placement. This is a first decoration preset, not style-aware AI placement or an on-canvas ghost preview.

## Limitations

This is a structural audit with one conservative automatic cleanup action, not an AI that sees or plays the level. Position overlap and density checks are review prompts, not proof of a bug or quality issue. Intentional decoration layering can create co-located objects. The group-target check only detects direct references and may flag intentional indirect trigger setups.

It cannot judge rendered decoration quality, gameplay fairness, music sync, originality, visual polish, or fun. It does not predict or guarantee a Featured rating. Playtest the level and get human feedback.
