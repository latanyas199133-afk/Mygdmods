# Featured Coach

An editor-side structural and palette coach for Geometry Dash, with experimental automatic editing and automatic procedural level generation.

## Compatibility

- Geometry Dash Android 2.2081
- Geode SDK 5.11.2
- Android 64-bit

## Use

1. Install the `.geode` package with Geode.
2. Open the Geometry Dash editor.
3. Tap **FEATURE COACH** to run the full audit.
4. Use **CYCLE LEVEL STYLE** to select Auto Detect or a creator style profile.
5. Use **AUTO BUILD FULL LEVEL** in an empty editor to generate a fresh layout automatically.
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

Runs only when the editor contains no placed objects other than a normal Start Position marker. After confirmation, it procedurally generates a fresh layout each time:

- A continuous 112-block floor.
- Automatically selected single- and paired-spike challenges with varied spacing and recovery runways sized to the preceding hazard group.
- Raised block steps, short elevated platforms with independently varied lengths/heights, stepped shapes, and overhead block motifs.
- Style-dependent accents: Nature adds cloud objects; other styles add restrained raised block motifs.

- Automatic candidate cleanup: the builder now removes exact duplicate same-type placements from generated candidates before scoring, and compares 48 independently generated layouts instead of 16. Cleanup is conservative and does not remove different object types that happen to overlap.
- Creator-profile pacing: Boss Fight profiles bias the eight sections toward an opening tell, attack waves, recovery windows, a climax, and an exit; Dark/Hell, Nature/Underwater, and Tech/Glow profiles apply different gameplay-rhythm weights. These are pacing profiles, not complete visual themes or functional boss mechanics.

The generator makes its own layout decisions; there are no user-selectable hazard presets. It currently uses standard block (ID 1), spike (ID 8), and cloud (ID 129) objects. Before placing anything, it generates 48 candidate layouts and selects one using heuristic checks for hazard-group spacing, size-aware recovery runways, distribution across the level, and the amount of raised structure. This is automatic self-review and candidate selection, not machine learning, not a physics simulator, and not proof that every jump is possible. It now performs iterative local refinement by moving complete hazard groups within their original pacing sections and retaining only mutations that improve the heuristic score. This is not physics-based playtesting. It is not yet a full themed boss-fight creator. It does not yet synchronize to music or validate jump trajectories and hitboxes. Each object is created through the normal editor object-creation path with undo recording enabled; use Undo once per object to reverse the build. Back up your level first.

## Popup layout

Information popups use a screen-adaptive Geode popup with wrapped text inside a vertically scrollable area. Body text uses a smaller scale suitable for phone screens, and the wrapping width is compensated for that scale so short messages remain visible and long audits fit the scroll viewport. Confirmation dialogs still use the game's standard alert layer. This layout change needs in-game confirmation on the target device.

## Important limitations

Featured Coach is still an experimental editor assistant, not a fully autonomous AI creator. It cannot reliably judge gameplay fairness, actual jump timing, hitbox interactions, music sync, decoration quality, originality, or fun. The procedural starter has not been validated through in-game playtesting. No tool can guarantee a Featured rating. Review and playtest all generated content.

- Better candidate scoring: the automatic reviewer now distinguishes single-spike, double-spike, and larger spike bursts when measuring gameplay variety across sections, rather than treating every hazard group as identical.

- Combined creator-profile pacing: Dark + Glow, Nature + Underwater, Space + Glow, and Hell + Glow now receive the same corresponding pacing logic as their base profiles, rather than falling back to generic pacing.


## Editor menu
Featured Coach uses a compact collapsible editor menu. The launcher remains visible while the six actions (Level Audit, Auto Fix Duplicates, Add Sky Accents, Change Level Style, Nature Accents, and Auto Build Level) stay hidden until opened. Menu width and row spacing adapt to the current viewport. The menu origin is positioned using its full width (rather than half-width) because its child items extend from the left edge; this corrects right-edge clipping seen on some Android screen layouts.


- Feature geometry variation: each generated raised structure independently rolls among alternate step shapes, platform lengths/heights, and spike-to-platform offsets. The generator still uses only standard verified object IDs and retains conservative spacing rules; these variations increase structural variety but are not physics-validated.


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
