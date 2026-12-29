# BLACK ENTRY — Agent Operating Record

**Updated:** 2026-12-29
**Branch:** `arena/10733401-black-entry-ue`
**Branch base:** `41d8dc37f0900712ba738a17f8c2af4d2cc70b3a`
**Current stage:** **Stage 0 audit complete; self-authored vertical-slice source and editor map generator added but not executed/compiled; full original Unreal project with `Content/` still pending**

## Goal

Rebuild the actual BLACK ENTRY game as a professional Unreal Engine 5 first-person atmospheric horror game. Preserve its identity, story, and existing features; do not substitute the procedural sample for the game. The target is Windows 10, tenth-generation Core i7, 16 GB RAM, and GTX 1660 Ti 6 GB.

The required experience includes a police station with reception, main office, interrogation/interview room, corridors, toilets/restroom, storage, and a small natural personal/player room containing a desk, computer, chair, and office telephone. Use an ordinary first-person camera, not Bodycam. The art direction is **Realistic Retro 3D + Atmospheric Horror**.

Core C++ systems should use Blueprint where appropriate, Enhanced Input, Behavior Trees/AI, and Niagara when justified. Movement, interaction with objects/NPCs, missions, phone/calls, dialogue, story events, save/load, and professional UI must be implemented or faithfully rebuilt. Environments, materials, lighting, shadows, reflections, models, realistic human faces/clothing/equipment, standard rigging, and natural Idle/walk/turn/stop animations need production-quality upgrades. Environmental sound, footsteps, doors, equipment, voices, music, and horror audio must be natural; no artificial wind or microphone effects while running.

## Operating rules

- Before each activity, reread the relevant skill guide from the user's skill library. In this sandbox the readable copy was recovered from `/tmp/skillcheck/.agents.rar` into `/tmp/blackentry-skills/.agents/skills`.
- Read this file before starting a new activity and update it after every activity.
- Analyze the complete project before changing it. Do not delete or destroy the original project. Do not delete/rewrite important files or remove features/assets without backup, dependency review, and user approval.
- Do not use fake assets as final production assets. Identify missing assets, software, tools, or access and ask before important technical decisions.
- D-002 authorizes self-authored missing code and temporary procedural blockout only. It does not make placeholders final production assets or replace D-001's requirement for the original project during exact migration.
- Work in small evaluable stages. Test each major section: C++/UBT build, Blueprint compilation, gameplay, FPS, visuals, animation, audio, save/load, and packaging as applicable.
- Never claim completion from file creation alone. Compilation, PIE/runtime behavior, visual quality, performance, and packaging require real evidence.

## Current workspace inventory

Root: `/home/user/BLACK-ENTRY-UE/`

- `UnrealProject/BlackEntryUE.uproject`: UE 5.8 skeleton; Enhanced Input, Modeling Tools, Python Editor Script Plugin, and Editor Scripting Utilities are enabled for their appropriate targets.
- `UnrealProject/Config/DefaultEngine.ini`: selects the self-authored `BlackEntryVerticalSliceGameMode`; both editor startup and game default maps target `/Game/Maps/BlackEntryStation`; rendering baseline includes Lumen, Virtual Shadow Maps, ray tracing, Substrate, and DX12/SM6 settings.
- `UnrealProject/Config/DefaultInput.ini`: selects Enhanced Player Input and Enhanced Input Component.
- `UnrealProject/Source/BlackEntryUE/BlackEntryCharacter.h/.cpp`: untracked, uncompiled third-person cube/sample character with spring arm.
- `UnrealProject/Source/BlackEntryUE/BlackEntryPlayerController.h/.cpp`: untracked, uncompiled C++-created Enhanced Input sample.
- `UnrealProject/Source/BlackEntryUE/BlackEntryGameMode.h/.cpp`: untracked, uncompiled sample pawn/controller selection and environment spawning.
- `UnrealProject/Source/BlackEntryUE/SampleScene/BlackEntryEnvironment.h/.cpp`: untracked, uncompiled procedural sky/light/fog/cloud/ground sample.
- `UnrealProject/Source/BlackEntryUE/BlackEntryFirstPersonCharacter.h/.cpp`: new ordinary first-person camera, capsule movement, and interaction trace; uncompiled.
- `UnrealProject/Source/BlackEntryUE/BlackEntryVerticalSliceController.h/.cpp`: new E interaction binding extending the existing Enhanced Input controller; uncompiled.
- `UnrealProject/Source/BlackEntryUE/Station/BlackEntryStation.h/.cpp`: legacy runtime greybox police-station rooms and personal-office furnishings; retained for comparison, not the default saved-map path or production assets.
- `UnrealProject/Content/Python/BlackEntry/create_station_map.py`: editor-only generator intended to save native greybox mesh/light actors, PlayerStart, interactive props, mission manager, and environment into `/Game/Maps/BlackEntryStation`; not executed in this sandbox.
- `UnrealProject/Source/BlackEntryUE/BlackEntryInteractiveActor.h/.cpp`, `BlackEntryMissionManager.h/.cpp`, and `BlackEntrySaveGame.h/.cpp`: new primitive interaction, phone/console mission states, and basic versioned save/load; uncompiled and not final persistence.
- `UnrealProject/Source/BlackEntryUE/BlackEntryVerticalSliceHUD.h/.cpp` and `BlackEntryVerticalSliceGameMode.h/.cpp`: new temporary canvas HUD and map-driven vertical-slice game mode; the game mode no longer spawns a replacement level and logs missing map actors; uncompiled.
- `UnrealProject/README.md`: updated hand-off for the self-authored vertical slice, map-generation steps, controls, boundaries, and unverified status.
- `BlackEntryUE.rar`: **134-byte Git LFS pointer**, not the 346,952,491-byte archive. Pointer SHA-256: `29d17eb74a0f1bbe942faa7874285e1fbbbca21ab90044becb73d5981b6f7de0`.
- No accessible root `Content/`, `.uasset`, `.umap`, models, textures, sounds, save system, or complete original Unreal project was present in the workspace at the start of this audit.

The sample is not the finished game and must not be represented as such.

## Recovered original-source reference

The public `Eximow/BLACK-ENTRY-UE` repository was audited without switching branches. Current remote `main`: `e9c3ee0d43eae8e12c43a684a57807487347bcbc`; historical archive commit: `d7de1b9aa38fe3fc496cd80405eec197a8f9d877`. All six commit trees, one branch, and zero tags/PRs/releases were reviewed.

The historical remote repository contains `BLACK-ENTRY.zip` (33,735,704 bytes). It was downloaded through the allowed GitHub codeload endpoint and safely extracted only to temporary storage. The latest remote `main` also contains an extracted 196-file `BLACK-ENTRY` tree byte-identical to that archive:

- Archive: `BLACK-ENTRY.zip`
- SHA-256: `2fc4efd1d7847ed26a4a84d457054812634105f126ac15dcf92b669e336a3a75`
- Temporary extraction: `/tmp/blackentry-original/BLACK-ENTRY-main`
- Source URL used for the outer repository snapshot: `https://codeload.github.com/Eximow/BLACK-ENTRY-UE/zip/refs/heads/main`

Recovered contents:

- `Project/BLACK_ENTRY/Source`: 32 Unreal C++ `.cpp` files and 33 headers, including first-person character code, Enhanced Input, interaction/doors, flashlight, weapon components, Bodycam modifier, Horror and Shooter variants, StateTree AI utilities, HUD, and automation tests.
- `Prototype`: a C++20 + Direct3D 11 + Win32 + XAudio2 first-person police-station prototype, with a Windows `BlackEntry.exe` (not executed), mission logic, police officers, procedural station geometry, audio, QA tour, and character assets.
- `Prototype/assets`: officer face/uniform textures, MakeHuman OBJ/skeleton/weights/target files, and license documents.
- `Prototype/README.md`: documents the story route from the personal office phone call through officer briefing, elevator, gear, SWAT transport, and rainy drive.

Important limitation: the recovered archive contains **no `.uproject`, no Unreal `Content/`, no `.uasset`, no `.umap`, and no Unreal `.ini` files**. It is a useful source/reference recovery, not a complete openable Unreal game. No save/load implementation was found in the recovered Unreal source or Prototype gameplay code; screenshot saving in the QA renderer is not game save/load. The recovered source has not been compiled or run.

## Architecture and self-authored vertical slice (original migration not implemented)

See `MIGRATION_PLAN.md` for the full audit, requirements traceability, module proposal, staged roadmap, and test gates.

D-001 remains the direction for exact migration: the full original Unreal project will be authoritative once supplied. D-002 separately authorizes a self-authored, non-final vertical slice so missing code and temporary blockout can be built now. The recovered Prototype and Unreal C++ remain secondary reference material only. The final Unreal project must have its own authored maps and production assets; procedural greybox geometry is only a temporary blockout.

Proposed module boundaries:

- Player/local input and ordinary first-person camera.
- Interaction interface and interactive world objects.
- Mission/story state machine, phone/dialogue data, and checkpoint/save data.
- Police-station level and reusable environment actors.
- NPC perception, navigation, and Behavior Tree/StateTree decisions.
- UMG/HUD/menu/audio services.
- Rendering/performance profiles and packaging configuration.

Bodycam and the separate Shooter variant must not silently become the default player experience. Any removal or replacement requires dependency review and user approval.

## Skills read

The following guides were read from the recovered skill archive, with `router` used to select them:

- `router`
- `game-loop`
- `unreal-blueprints`
- `unreal-cpp-gameplay`
- `unreal-behavior-trees`
- `unreal-enhanced-input`
- `unreal-niagara`
- `unreal-packaging`
- `game-docs` and its architecture/doc-rules/workflow references
- `game-ai`
- `audio-design`
- `camera-systems`
- `performance-optimization`
- `game-visuals`
- `create-game-assets`
- `game-ui-ux`
- `dialogue-systems`
- `save-systems`
- `level-design`

The Windows path `C:\Users\Amir\.agents\skills` is not mounted in this Linux sandbox; the extracted archive copy is the readable equivalent used for this audit.

## Actions taken

1. Inspected Git status, tracked tree, configs, C++ sample, LFS pointer, and available toolchain.
2. Listed and safely extracted `/tmp/skillcheck/.agents.rar` using a temporary `unrar-binaries` tool; read the requested Unreal and related guides.
3. Confirmed the initial workspace had only the UE sample/skeleton and a LFS pointer.
4. Inspected public GitHub metadata and downloaded the remote repository snapshot without changing branches.
5. Found and safely extracted the nested `BLACK-ENTRY.zip`; inventoried its Unreal source, Prototype source, assets, story documentation, and missing Unreal metadata/content.
6. Audited the recovered source for first-person camera code, mission stages, room names, phone/dialogue data, AI, UI, and save/load references.
7. Created this operating record and the migration audit/architecture/roadmap document; updated the sample README to remove stale source-unavailable guidance.
8. Ran current static validation: `.uproject` JSON parsing, Markdown trailing-whitespace checks, local Markdown link checks, nested archive safety/hash verification, and `git diff --check`; all passed.
9. Recorded user decision D-001: the full original Unreal project is the authoritative migration source. No source import or rewrite was performed; the project files are still pending.
10. Verified the user-provided `BlackEntryUE.rar` GitHub link: remote and local pointers are byte-identical (134 bytes), and the API raw response is the same pointer. Git LFS batch found the object, but its signed download host and the raw redirect host are outside the sandbox allowlist; no actual RAR was downloaded.
11. Checked the user's mentioned Windows `C:\BLACK-ENTRY` location and common mount points. `C:\BLACK-ENTRY`, `/mnt/c`, `/mnt/c/BLACK-ENTRY`, and `/c/BLACK-ENTRY` are absent; no Windows drive mount is available in this Linux sandbox. No files were read from or written to the user's C drive.
12. Rechecked the workspace and performed a broader filesystem search for source/archive candidates. No new game project, `.uasset`, `.umap`, or real RAR was found. The only RAR files found were the 134-byte LFS pointer, the skills archive, and three single-file skill archives; `/tmp/blackentry-original` remains the earlier temporary reference extraction.
13. After the user selected `workspace_upload`, rechecked the workspace and source-candidate paths. No newly uploaded game source, archive, `.uproject`, `.uasset`, or `.umap` was visible; `BlackEntryUE.rar` remains the known 134-byte LFS pointer. No source import was performed.
14. Audited the public `Eximow/BLACK-ENTRY-UE` repository at the user's request: one branch (`main` at `e9c3ee0d43eae8e12c43a684a57807487347bcbc`), six commits, no tags, pull requests, or releases. Reviewed every commit tree and downloaded/inspected the available archives without changing the working branch.
15. The latest remote `main` contains 232 files, including the extracted `BLACK-ENTRY` tree (196 files, byte-identical to the earlier nested ZIP) and two `BlackEntryUE`/`UnrealProject` skeletons. The original `Project/BLACK_ENTRY` tree still has no `.uproject`, `Content/`, `.uasset`, `.umap`, or Unreal `.ini`; the two `.uproject` files are generic `BlackEntryUE` skeletons. The actual RAR object was not obtained here; its signed download hosts remain outside the sandbox allowlist.
16. Recorded user decision D-002: build missing vertical-slice code and temporary procedural blockout directly. D-001 remains authoritative for exact original migration; placeholders are not final production assets.
17. Created a separate, uncompiled vertical slice: first-person character/controller, runtime station greybox, primitive interaction, phone/console mission states, basic save/load, temporary HUD, and vertical-slice game mode. Preserved the older sample classes and backed up files before config/documentation edits.
18. Updated `DefaultEngine.ini` to select the vertical-slice game mode and rewrote `UnrealProject/README.md` with controls, boundaries, and verification status. Ran static C++/config checks and `git diff --check`; no Unreal build or runtime test was run.
19. Attempted the requested test activity. Confirmed that UnrealEditor, UnrealEditor-Cmd, UnrealBuildTool, .NET/Mono, CMake, Ninja, and Clang are unavailable in the sandbox. Ran the static project test instead: 2053/2053 checks passed, including project JSON, required files, generated-header ordering, local includes, delimiter balance, config, Markdown links/whitespace, and `git diff --check`. Unreal compile/PIE/runtime testing remains blocked by the missing toolchain; no Windows executable was run.
20. Diagnosed the missing-map report: the workspace has no `.umap` or `.uasset`, `DefaultEngine.ini` still selected the engine OpenWorld template, and the station was spawned only at runtime. A workspace-wide inventory confirmed that no authored map was available to open.
21. Backed up the affected project/config/documentation/station/GameMode files, added the safeguarded editor-only `create_station_map.py` generator, enabled the editor Python plugins, and pointed editor/game startup to `/Game/Maps/BlackEntryStation`. The generator is designed to place native mesh/light/gameplay actors in the saved map when run in UE; the vertical-slice GameMode no longer hides a missing map by spawning a replacement station.
22. Ran static project JSON parsing, Python syntax compilation, whitespace/diff checks, and source/config inspections after the map-fix edits. A mock-Unreal Python logic run then passed with 70 managed actors and 58 unique mesh actors, including the revised door/corridor layout and editor-camera framing call; an initial mock-only assertion used an incorrect label and was corrected before the successful rerun. No Unreal build, real map generation, editor reopen, or PIE test was possible because the Unreal toolchain is unavailable.
23. The user requested actual Unreal execution and several screenshots. Rechecked PATH, common Unreal installation locations, running processes, display variables, screenshot utilities, and GPU devices. No UnrealEditor, UnrealEditor-Cmd, UnrealBuildTool, .NET/Mono, display server, or GPU device was available; no real `.umap` existed. Did not execute the Windows prototype or fabricate screenshots. An accessible Unreal Editor 5.8 environment or installation path is required for the requested run and screenshots.
24. Re-read `AGENT.md`, `router`, all six requested Unreal skills, `level-design`, `game-loop`, `game-docs`, and the relevant graphics/assets/AI/audio/camera/performance/UI/dialogue/save guides. Rechecked the requested Windows skill path and workspace upload candidates: the Windows path is not mounted and no newly uploaded source/archive is visible. Re-inventoried the recovered source and key systems: 68 Unreal source files (32 `.cpp`, 33 `.h`, 3 `.cs`), 127 Prototype files, and 86 Prototype asset files (28,538,353 bytes). The recovered original has zero `.uproject`, `.uasset`, `.umap`, or `.ini` files. Reviewed the original Build.cs dependencies, first-person/Bodycam/interaction/AI code, Prototype mission/room/audio code, and foundation tests. No source import, code change, executable run, or destructive action occurred. Initial review report: `/tmp/blackentry-initial-review.txt`.
25. Repaired documentation-only edit corruption in `AGENT.md` and `MIGRATION_PLAN.md`: removed truncated/duplicate EOF fragments, restored the complete C++ convention and final newline, and retained the intended audit updates after comparing with the pre-refresh backups. No gameplay source or assets changed.

## Created, modified, and deleted files

- Created/updated: `AGENT.md` (this operating record).
- Created: `MIGRATION_PLAN.md`.
- Created: `docs/decisions.md` (D-001 source-path decision and D-002 self-authored vertical-slice scope).
- Modified: `MIGRATION_PLAN.md` (recorded the selected source, pending input, LFS-link verification, full remote-repository audit, and vertical-slice status).
- Modified: `UnrealProject/README.md` (vertical-slice hand-off, editor map-generation steps, controls, boundaries, and unverified status).
- Modified: `UnrealProject/Config/DefaultEngine.ini` (selects `BlackEntryVerticalSliceGameMode` and `/Game/Maps/BlackEntryStation` for editor/game startup; older sample files retained).
- Modified: `UnrealProject/BlackEntryUE.uproject` (editor-only Python scripting plugins enabled).
- Modified: `BlackEntryVerticalSliceGameMode.h/.cpp` (saved-map actors are required; replacement runtime level spawning removed).
- Created: `UnrealProject/Content/Python/BlackEntry/create_station_map.py` (safeguarded native-actor greybox map generator).
- Created: new vertical-slice C++ files under `UnrealProject/Source/BlackEntryUE/`, including the legacy `Station/BlackEntryStation.h/.cpp` retained for comparison.
- Deleted: none.
- Existing sample/config changes from earlier work remain untracked or modified as shown by Git; they were not overwritten by this audit.

## Problems, errors, and solutions

- The RAR archive initially could not be extracted because no compatible backend was installed; old 7-Zip 16.02 did not support its RAR format. **Solution:** temporary `unrar-binaries` extraction succeeded; all listed entries reported `All OK`.
- `BlackEntryUE.rar` locally is only a LFS pointer. **Solution for the nested source reference:** retrieved the newer public repository snapshot and its non-LFS `BLACK-ENTRY.zip`; the original pointer was not altered.
- The user-provided `BlackEntryUE.rar` link also resolves to that pointer. Git LFS batch found the real object, but its signed download host (`github-cloud.githubusercontent.com`) and the raw redirect host (`media.githubusercontent.com`) are not permitted in this sandbox. The official git-lfs binary download likewise redirected to an unpermitted host. **Result:** the actual 346,952,491-byte RAR cannot be fetched here; a direct workspace upload is required.
- The user's Windows C drive is not mounted in this Linux sandbox. **Result:** `C:\BLACK-ENTRY` cannot be accessed directly for reading or writing; the source must be uploaded into the workspace or supplied through an accessible mount.
- No Unreal Editor, UnrealBuildTool, .NET/Mono, CMake/Ninja, MSVC, GPU, PIE, or target-hardware test environment is available. **Result:** no Unreal compilation, map generation, or runtime claim is made.
- The missing editor map was caused by absent authored `.umap`/`.uasset` files plus the OpenWorld default and runtime-only station spawning. **Result:** a generator and startup-map configuration were added, but the actual `.umap` must still be created and verified in Unreal Editor 5.8.
- The recovered archive and the latest remote `BLACK-ENTRY` extraction lack the original Unreal project descriptor and authored Content. The two remote `.uproject` files are generic `BlackEntryUE` skeletons, not the complete original project. **Result:** importing/rebuilding the actual map and production assets requires the full original project or its missing `Content/`; the source-only snapshot remains reference material.

## Unfinished features

The self-authored vertical slice is source-only and uncompiled: it includes a first-person camera, an editor-only native-actor greybox map generator, primitive interaction, two mission checkpoints, basic save/load, and a temporary HUD. The generator has not been run, so no `.umap` is present yet. The original map/Content import, complete authored police station, production assets/animation/audio, full dialogue/story route, professional UMG UI, NPC AI, crash-safe persistence, performance validation, and packaged Windows build remain unfinished. The older sample and the new slice have not been compiled or run.

## Tests and results

- Skill archive extraction: passed (`All OK`).
- Nested source archive listing and safe extraction: passed; 237 entries, no unsafe paths.
- Recovered source inventory: passed; missing Unreal metadata/content explicitly recorded.
- Earlier source/config checks passed `.uproject` JSON parsing, Git whitespace checks, delimiter checks, and trailing-whitespace checks for the sample C++ files.
- Current documentation/config checks passed: `.uproject` JSON parsing, no trailing whitespace in the new/updated Markdown files, local Markdown links resolved, nested archive has 237 entries and no unsafe paths, expected archive SHA-256 matched, and `git diff --check` passed.
- LFS-link verification passed as an audit check: local and remote pointer bytes match; API raw returned 134 pointer bytes; LFS batch returned the expected OID/size but an inaccessible download host. The actual RAR was not obtained or inspected.
- Broad filesystem recheck found no new game source or Unreal assets; only the known pointer, skill archives, and earlier temporary reference snapshot were present.
- Post-selection workspace recheck found no newly uploaded source; the LFS pointer and earlier reference files remain unchanged.
- Full GitHub audit passed: all six commit trees, all available archive entries, one branch, zero tags/PRs/releases, and safe archive paths were checked. Latest `main` has 232 files; its 196-file `BLACK-ENTRY` extraction matches the earlier nested ZIP byte-for-byte; no original `Content/` or Unreal asset/map files were found.
- Vertical-slice static checks passed: `.uproject` JSON, generated-header ordering, local include presence, delimiter balance, required class files, config selection, Markdown whitespace, and `git diff --check`. These checks do not prove C++ compilation or gameplay behavior.
- Requested test activity: static test passed 2053/2053 checks and `git diff --check` passed; report saved at `/tmp/blackentry-static-test-report.txt`. Unreal build/PIE/runtime tests were blocked because UnrealEditor, UBT, and .NET are not installed.
- Map-fix static checks: **51/51** targeted checks passed (`.uproject` JSON, Python syntax, startup-map configuration, required actor definitions, C++ delimiter/include checks, Markdown whitespace/links, and `git diff --check`); report saved at `/tmp/blackentry-map-fix-static-report.txt`.
- A mock-Unreal Python logic test passed with 70 managed actors and 58 unique native greybox mesh actors, including the revised door/corridor layout and editor-camera framing call. This tested script control flow only; it did not execute Unreal Python, create a real `.umap`, compile C++, render, or run PIE.
- Requested actual Unreal execution and screenshots: **blocked** because no Unreal Editor/UBT/.NET, display server, or GPU device is available in the sandbox. No screenshots were captured and no Windows prototype executable was run.
- Initial review refresh: read the requested and related guides again; inventoried 68 recovered Unreal source files, 127 Prototype files, and 86 Prototype asset files (28,538,353 bytes); confirmed zero recovered `.uproject`/`.uasset`/`.umap`/`.ini` files. Reviewed source dependencies and representative player/AI/mission/audio/test files only as source audit. Report: `/tmp/blackentry-initial-review.txt`. This is not an import or runtime validation.
- Documentation repair verification: compared both documents with their pre-refresh backups, removed duplicate/truncated EOF text, and passed 18/18 documentation-integrity checks including local Markdown links. Refreshed the targeted static suite to 51/51 and reran `git diff --check`; these are static checks only.
- **Not run:** Unreal/UBT compile, Blueprint compilation, DataValidation, automation tests, editor map generation/reopen, PIE, gameplay, FPS, visuals, animation, audio listening, save/load round-trip, or packaged-build smoke test.

## Current stage and exact next step

**Current stage:** Stage 0 audit is complete and D-002's self-authored vertical-slice source plus an editor-only native-actor map generator have been added, but neither has been compiled/executed in Unreal. D-001 remains authoritative for exact original migration; the full original project with `Content/` is still pending, and no original source import has occurred.

**Exact next step:** obtain (1) the complete original Unreal project (`.uproject`, `Content/`, maps/assets, and available source/config) or the real `BlackEntryUE.rar` for D-001 Stage 1, and (2) an accessible Unreal Editor 5.8/UBT environment with display/GPU for real validation. Once the source arrives, back up and inventory it before import. For the already added D-002 slice, compile `UnrealProject/BlackEntryUE.uproject` in UE 5.8, run `Content/Python/BlackEntry/create_station_map.py` after saving/closing dirty maps, confirm/reopen `Content/Maps/BlackEntryStation.umap`, then test controls, the telephone → main-office-console route, and save/relaunch. Record actual results; do not claim the slice or map works from file creation alone.

The mentioned `C:\BLACK-ENTRY` folder is not mounted here. For real compile/PIE/visual/FPS testing, an Unreal Editor 5.8 installation or connected Windows editor environment is required; this Linux sandbox has no Unreal toolchain or GPU.
