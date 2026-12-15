# Featured Coach

An editor-side structural audit and early automatic-improvement tool for Geometry Dash creators.

## Compatibility

- Geometry Dash Android 2.2081
- Geode SDK 5.11.2
- Android 64-bit

## Use

1. Install the `.geode` package with Geode.
2. Open an editable level in the editor.
3. Tap **FEATURE COACH** near the upper-right corner to run the audit.
4. Use **AUTO FIX DUPLICATES** to review and confirm conservative duplicate-block cleanup.
5. Use **AUTO ADD SKY ACCENTS** to preview and optionally add cloud decorations above the level's highest object.
6. Review the result and playtest your edits.

## Current audit (v0.8.7) 

The palette audit reports target-color references plus separate base-color and detail-color channel usage in the on-screen report. It inventories channel IDs; it does not read final rendered RGB values or automatically recolor the level.

- Total object count and horizontal/vertical level span.
- Object density across eight horizontal segments.
- Per-segment block, standard-spike, and trigger-flagged-object counts.
- Per-section distinct object-type counts and coaching notes for object-heavy sections that use very few types.
- Warnings for unusually dense, sparse, or trigger-heavy sections.
- Neighboring segment density-change checks to flag possible pacing discontinuities.
- Near-identical object-position detection (objects within the same 2-unit position bucket).
- Trigger-flagged objects and effect-trigger object ID inventory.
- Group assignment inventory and missing direct trigger target-group checks, including reference counts.
- Object ID inventory, non-default target-color references, and separate base/detail palette-channel usage.
- Section-by-section base/detail channel diversity, exact counts of channels shared with the previous segment, and adjacent-section palette-break checks. A channel break is a review prompt, not proof of a bad transition.

- Current editor color snapshot: resolves referenced target/base/detail channels to their current RGB hex values using the editor's active color state. Trigger-driven or animated changes can differ during gameplay, so this is a snapshot rather than a full animation preview.
- Active channel opacity is now included alongside each resolved RGB hex value, helping distinguish a vivid color from a partially transparent one. This remains a current-state snapshot, not a gameplay animation preview.
- The section palette table now also lists the top two currently resolved base/detail channel colors and opacity values for each segment, making the global color snapshot useful when comparing individual sections. Animated trigger changes can still differ during play.
- A base/detail readability audit now counts objects that use both explicit channels and flags pairs whose current resolved colors have similar relative brightness. It is a review hint only; opacity, background, texture, and in-game trigger animation can change perceived readability.
- Exact serialized-data duplicate detection for ungrouped standard blocks.
- Coaching notes based on the structural scan.

## Automatic cleanup

- **AUTO FIX DUPLICATES** checks for exact duplicate plain standard blocks (object ID 1) with identical full serialized object data from Geometry Dash's own object serializer.
- It skips grouped blocks, linked-group blocks, and trigger objects, asks for confirmation before changing anything, and calls the editor's normal delete path.
- Back up the level first and inspect the result. Identical copies can still be intentional decoration layering; undo behavior must be verified in-game.

## First automatic decoration action (v0.8.7)

- **AUTO ADD SKY ACCENTS** offers up to three Medium Cloud decoration objects (object ID 129) at spaced, staggered-height positions above the highest non-cloud object in the level.
- Existing clouds close to a planned position are skipped. Existing cloud accents are excluded from the bounds calculation, preventing repeated use from drifting the next set progressively higher.
- A confirmation dialog describes the planned change before anything is added. Each created object uses Geometry Dash's normal editor object-creation path with undo recording enabled; use Undo once per added cloud to reverse it.
- Back up the level first and inspect the placement. This is a simple first decoration preset, not style-aware AI placement or an on-canvas ghost preview. The placement uses a simple geometric pattern; it does not infer a level theme or palette.

## Limitations

This is an early editor assistant, not a fully autonomous AI level creator. The scan cannot judge rendered decoration quality, gameplay fairness, music sync, originality, visual polish, or fun. The sky accent preset does not understand the level's theme or palette. The mod does not predict or guarantee a Featured rating. Playtest the level and get human feedback.
