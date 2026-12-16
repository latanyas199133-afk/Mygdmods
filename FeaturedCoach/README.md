# Featured Coach

An editor-side structural and palette coach for Geometry Dash, with an autonomous editor-side level designer and automatic review tools.

## Compatibility

- Geometry Dash Android 2.2081
- Geode SDK 5.11.2
- Android 64-bit

## Use

1. Install the `.geode` package with Geode.
2. Open the Geometry Dash editor.
3. Tap **FEATURE COACH** to run the full audit.
4. Use **CYCLE LEVEL STYLE** to select Auto Detect or a creator style profile.
5. Use **AUTO BUILD FULL LEVEL** in an empty editor to let Featured Coach design and place a level directly in the editor.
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

### AUTO BUILD FULL LEVEL

Runs only when the editor contains no placed objects other than a normal Start Position marker. After confirmation, the designer composes one level in a single forward pass from section briefs and gameplay-phrase decisions. It does not create a tournament of competing candidate layouts.

The current autonomous design and review process includes:

- A continuous 112-block floor and eight intent-driven sections.
- Gameplay phrases selected and arranged according to each section's role, with transitions informed by the preceding section.
- Post-composition phrase-sequence review that can redesign neighboring phrases to improve contrast and pacing.
- Recovery and resolution review that revises hazard-heavy phrases rather than simply deleting their space.
- Geometry-aware review of raised-platform contours and short gaps between adjacent phrases.
- A whole-level progression pass compares hazard-bearing phrase counts across adjacent sections and redesigns the smallest excess phrases as traversal features when a non-climax section jumps too sharply. Deliberate climax, recovery, and resolution sections are preserved. This is a phrase-count pacing heuristic, not a difficulty or physics measurement.
- A lightweight platform-route graph review that scans elevated platform columns in spatial order, including across empty or non-platform phrases and section boundaries. Spike-occupied platform columns are excluded as unsafe route nodes. It can also bridge a lone platform component between two larger groups when both gaps are exactly three columns, height changes are modest, and neither gap contains a spike. These are geometric heuristics, not physics checks.
- Protected style landmarks added after phrase revision so that phrase redesign does not erase them.
- Structural validation before the build is accepted. If validation fails, the fallback is a simple continuous floor lane, not a finished designed level.

The current object vocabulary is deliberately limited to standard block (ID 1), spike (ID 8), and cloud (ID 129) objects. The route checks inspect object geometry; they do not simulate Geometry Dash physics, player hitboxes, jump arcs, collision timing, or actual playability. A geometrically connected route is not proof that every jump is possible. Review the result and playtest it in Geometry Dash. Each object is created through the normal editor object-creation path with undo recording enabled; use Undo once per object to reverse the build. Back up your level first.
### v0.64.24
- Added whole-level difficulty-progression review. Non-climax sections that jump more than two hazard-bearing phrases above the preceding section have their smallest excess phrases redesigned as traversal features; intentional climax, recovery, and resolution beats are left intact. This is a structural pacing heuristic, not gameplay simulation.

### v0.64.23
- Extended route-component repair to evaluate a chain of short one- or two-platform-node components between two larger groups. Every gap in the chain must be exactly three columns, have a modest height difference, and contain no spike; otherwise the entire chain is left untouched.

### v0.64.22
- Extended conservative component repair to isolated one- or two-platform-node groups between larger route groups. Both side gaps must remain exactly three columns, height changes must remain modest, and neither gap may contain a spike.

### v0.64.21
- Added component-level platform-route review. A lone elevated platform group can be connected to larger groups on both sides only when both gaps are exactly three columns, the height changes are modest, and neither gap contains a spike. Other disconnected groups are left unchanged; this is still a geometry heuristic, not physics validation.

### v0.64.20
- Platform-route review now excludes elevated platform columns occupied by spikes, preventing a hazardous column from being treated as a safe route connection. This remains a geometry heuristic, not physics or playability validation.

### v0.26.0
- Shortened the Auto Build confirmation text so key information fits better in the standard confirmation dialog on mobile screens.
- Retains the candidate-selection summary and physics-testing warning without long implementation details.


### v0.27.0
- Removed the custom scrollable information popup that could render blank on Android and switched informational results to Geometry Dash's native FLAlertLayer text layout.
- Shortened the duplicate-cleanup, sky-decoration, and Nature-decoration confirmations to keep their important details concise on phone screens.
- Auto Build confirmation remains compact from v0.26.0.


### v0.28.0
- Expanded Auto Build candidate scoring to reward variety in hazard-group sizes and raised-structure heights, and to discourage layouts made entirely of single-spike groups.
- This is heuristic self-review only; it does not simulate collisions or replace in-game playtesting.


### v0.29.0
- Added four rounds of iterative local refinement after initial candidate selection. The builder identifies complete contiguous hazard groups, tests small shifts within each group's existing pacing section, and keeps only score-improving changes.
- Group shapes are preserved during mutation; shifts that leave the section bounds or collide with another hazard group are rejected.
- This is a real local hill-climbing improvement pass, but it still uses heuristic scoring and does not simulate player movement, jump arcs, collisions, or actual playability.


### v0.30.0
- Improved Auto Build's layout reviewer to penalize hazard placements sharing a horizontal grid column with raised structures.
- Local hazard-group refinement now rejects shifts that would move a spike group into a raised-structure column.
- This is a conservative geometry-conflict check, not hitbox analysis, jump simulation, or proof of playability.


### v0.31.0
- Added section-level weakness diagnosis to Auto Build refinement. It compares hazard-group coverage, hazard-size variety, elevated-structure presence, and section crowding.
- Refinement now prioritizes movable hazard groups in the weakest eligible section instead of choosing groups uniformly across the whole level.
- Accepted improvements still must increase the overall heuristic score, and existing section boundaries and geometry-conflict checks remain in place.
- This is targeted heuristic refinement, not player simulation or proof of jump fairness.


### v0.32.0
- Added a second refinement pass that targets a raised structure in the weakest refinable section.
- It tests alternate existing height bands while keeping the structure column fixed; it does not increase the number of hazards.
- The heuristic accepts only a change that improves the overall layout score. This does not simulate player physics or certify playability.


### v0.33.0
- Added whole-feature rebuilding in the weakest refinable section.
- The reviewer tests alternate raised-block silhouettes (flat, rising, falling, and peaked) while preserving the feature's horizontal span.
- A replacement is kept only when it improves the overall heuristic score; existing hazard columns are excluded.
- This remains geometry/score-based review, not live player-physics simulation.


### v0.34.0
- Auto Build now tests relocating complete raised-block features within their original pacing section.
- Relocation preserves each block's relative height and spacing, and rejects hazard/structure-column conflicts.
- Candidate moves are retained only when the heuristic reviewer scores the full layout higher.


### v0.35.0
- Added section-level feature-spacing review.
- The scorer now groups contiguous raised blocks into structures before comparing their spacing with hazard groups.
- Crowded feature starts are penalized; moderate separation is rewarded.
- This is a layout heuristic and does not simulate the player's hitbox or jump physics.


### v0.40.0
- Added middle-section feature coverage scoring.
- The reviewer rewards sections that contain at least one gameplay feature and penalizes sections that become overloaded.
- This works alongside the section-level spacing checks to encourage a more deliberate full-level rhythm.


### v0.40.0
- Auto Build now tests complete replacements for its weakest pacing section using fresh independently generated feature layouts.
- The floor lane is preserved; only hazards and raised structures in the selected section are replaced.
- A rebuilt section is kept only when the full-level heuristic score improves. This remains heuristic review, not jump-physics validation.


### v0.40.0
- Added structural validation before accepting Auto Build refinements and whole-section replacements.
- Rejects malformed grid coordinates, unsupported object placements, duplicate placements, hazard/raised-structure column conflicts, and unusually long adjacent spike runs.
- This is a conservative geometry sanity check, not a collision or jump-physics simulator.


### v0.40.0
- Initial Auto Build candidates are now checked by the structural validator before scoring.
- If every random candidate fails validation, Auto Build falls back to a safe 112-block floor lane instead of returning an empty or malformed build.


### v0.40.0
- Obstacle pacing now measures clear recovery blocks after the previous spike group, not only distance between group starts.
- Very short recovery gaps are penalized; moderate recovery gaps are rewarded. This is a pacing heuristic, not a physics simulation.


Section rebuilding evaluates empty sections too, allowing the reviewer to consider missing gameplay coverage instead of only revisiting sections that already contain hazards.


Whole-section rebuilding now focuses on the six middle gameplay sections. It can select an empty middle section for added coverage while preserving the deliberately quieter opening and ending sections.


### v0.44.0
- Connected empty-middle-section selection to the final whole-section rebuild pass, not just the earlier structure-height pass.
- Whole-section rebuilding can now actually propose fresh hazards and raised structures for an empty middle gameplay section while leaving the opening and ending breathing rooms alone.
- The complete level must still pass structural checks and score better before the replacement is kept. This remains heuristic review, not physics simulation.


### v0.45.0
- Fixed the combined Nature + Underwater creator profile so Auto Build receives Nature-style cloud accents as well as its breathing-room gameplay pacing.
- The standalone Nature profile keeps the same behavior; no new or unverified object IDs were introduced.


### v0.46.0
- Auto Build's self-review now evaluates the widths and simple height silhouettes of complete raised-block structures, rewarding structural variety and discouraging repeated identical platforms.
- This is a layout-variety heuristic, not jump-physics validation.


### v0.47.0
- Raised structures are now compared using their complete per-column height profiles, distinguishing flat, stepped, rising, falling and peaked silhouettes rather than checking only the first column's height.
- The reviewer still uses conservative layout heuristics and does not simulate player physics.
