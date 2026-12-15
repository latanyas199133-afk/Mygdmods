# Featured Coach

An editor-side structural and palette coach for Geometry Dash, with experimental automatic editing and a first procedural auto-build action.

## Compatibility

- Geometry Dash Android 2.2081
- Geode SDK 5.11.2
- Android 64-bit

## Use

1. Install the `.geode` package with Geode.
2. Open the Geometry Dash editor.
3. Tap **FEATURE COACH** to run the full audit.
4. Use **CYCLE LEVEL STYLE** to choose Auto Detect or a creator style profile.
5. Use **AUTO BUILD STARTER** only in an empty editor to create a starter lane.
6. Review every automatic edit and playtest the level.

## Analysis and coaching

The report includes:

- Object count and horizontal/vertical level span.
- Object density across eight horizontal sections.
- Per-section block, standard-spike, trigger, and object-type counts.
- Density and pacing warnings, plus trigger/group and missing-target checks.
- Near-identical placement and exact serialized duplicate-block detection.
- Base, detail, and target color-channel inventories.
- Current resolved RGB values and opacity for referenced channels.
- Per-section palette continuity and experimental palette-based style hints.
- Whole-level style suggestions for Dark/Horror, Glow, Space, Nature, Tech/Cyberpunk, Hell, Underwater, and a weak Possible Boss Fight structural hint.
- Blended style profiles when two palette signals are both strong.
- Persistent creator style override.

The style classifier uses editor object and color data. It does not recognize screenshots, background art, custom sprites, scenery, or actual boss behavior. Boss Fight is not automatically selected from weak structural hints; the creator must explicitly choose that profile.

## Automatic editing

### AUTO FIX DUPLICATES

Checks for exact duplicate plain standard blocks (object ID 1) with identical full serialized object data. It skips grouped, linked-group, and trigger objects and asks for confirmation before deletion. Identical copies can still be intentional layering.

### AUTO ADD SKY ACCENTS

Adds up to three Medium Cloud decoration objects (object ID 129) above the level, skipping nearby existing clouds. This is a generic geometric decoration preset, not theme recognition.

### NATURE STYLE ACCENTS

Adds up to four cloud accents above populated sections when Nature is explicitly selected or confidently detected from palette data. Placement uses each section's local object height and skips nearby clouds. It does not inspect scenery or the player's route.

### AUTO BUILD STARTER — first procedural builder pass

Runs only when the editor contains no placed objects other than a normal Start Position marker. After confirmation, it creates:

- 48 standard ground blocks (object ID 1).
- Four widely spaced single-spike hazards (object ID 8).
- A clear runway at the beginning and end.

This is a deterministic starter template, not a full level generator. It does not yet create complete themed decoration, sync to music, evaluate physics, or iteratively improve its own layout. Each object is created through the normal editor object-creation path with undo recording enabled; use Undo once per object to reverse the build. Back up your level first.

## Important limitations

Featured Coach is still an experimental editor assistant, not a fully autonomous AI creator. It cannot reliably judge gameplay fairness, actual jump timing, hitbox interactions, music sync, decoration quality, originality, or fun. The procedural starter has not been validated through in-game playtesting. No tool can guarantee a Featured rating. Review and playtest all generated content.
