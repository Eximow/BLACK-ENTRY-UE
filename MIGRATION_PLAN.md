# BLACK ENTRY — Source Audit, Architecture Proposal, and Migration Roadmap

**Updated:** 2026-12-29
**Status:** Stage 0 audit complete; a self-authored vertical-slice source set and an editor-only native-actor map generator have been added but are uncompiled/unexecuted/unplayed. The full original Unreal project with `Content/` remains pending for authoritative migration. No original source import, Unreal compilation, map generation, or runtime validation has been completed.

## 1. Executive finding

The workspace initially contained an Unreal Engine 5.8 skeleton and an uncompiled procedural sample, not the original game. A complete audit of the public `Eximow/BLACK-ENTRY-UE` repository found one branch (`main`), six commits, and no tags, pull requests, or releases. The current `main` commit is `e9c3ee0d43eae8e12c43a684a57807487347bcbc`; it contains extracted `BLACK-ENTRY` source and two `BlackEntryUE`/`UnrealProject` skeletons.

The extracted `BLACK-ENTRY` tree contains substantial original-source reference material:

- Unreal C++ under `Project/BLACK_ENTRY/Source` (32 `.cpp`, 33 `.h`, and 3 `.cs` files).
- A Windows C++20/Direct3D 11 police-station Prototype under `Prototype`.
- Character models/textures and license files under `Prototype/assets`.
- A documented story/mission route in `Prototype/README.md`.

This is real BLACK ENTRY source/reference material, but it is **not a complete openable Unreal project**: the original `Project/BLACK_ENTRY` tree has no `.uproject`, `Content/`, `.uasset`, `.umap`, or Unreal configuration files. The two `.uproject` files elsewhere in `main` declare the generic `BlackEntryUE` module and are skeletons, not the authoritative original project. The existing sample must remain clearly separate from the game migration.

The user has selected the full original Unreal project as the authoritative source (D-001). It has not been supplied yet, so no original import or rewrite will occur until it is received.

D-002 separately records the user's instruction to build missing items directly. A non-final vertical slice now exists in source form: ordinary first-person camera, an editor-only native-actor greybox map generator, primitive interaction, phone/console mission states, basic save/load, and a temporary HUD. The generator is intended to save `/Game/Maps/BlackEntryStation` with editor-visible mesh/light/gameplay actors, but it has not been run here and no `.umap` is claimed. These are self-authored placeholders, not replacements for the original `Content/` or production assets. The slice is uncompiled and unplayed. See §7–§10.

## 2. Current workspace audit

| Area | Evidence | Assessment |
|---|---|---|
| Engine | `UnrealProject/BlackEntryUE.uproject` declares `EngineAssociation: 5.8` | Skeleton targets UE 5.8; no engine installation is available locally |
| Module | `Source/BlackEntryUE/BlackEntryUE.Build.cs` | Dependencies currently include Core, CoreUObject, Engine, InputCore, EnhancedInput; AI/UMG/Niagara/etc. must be added only when used |
| Player | `BlackEntryFirstPersonCharacter.h/.cpp`; older `BlackEntryCharacter.h/.cpp` retained | New ordinary first-person camera and interaction trace; uncompiled vertical slice, not final player implementation |
| Input | `BlackEntryPlayerController.h/.cpp` plus `BlackEntryVerticalSliceController.h/.cpp` | Existing WASD/mouse/jump sample plus new E interaction binding; uncompiled, no authored IA/IMC assets |
| Game mode | `BlackEntryVerticalSliceGameMode.h/.cpp`; older `BlackEntryGameMode.h/.cpp` retained | New default selects first-person pawn/controller/HUD and validates saved-map actors; it no longer spawns a replacement level; uncompiled |
| Environment | `Content/Python/BlackEntry/create_station_map.py`, legacy `Station/BlackEntryStation.h/.cpp`, and older `SampleScene/BlackEntryEnvironment.h/.cpp` | Editor generator is designed to place native greybox rooms/furnishings and lights in the map; legacy runtime station retained for comparison; uncompiled/unexecuted, not a production map |
| Interaction/mission | `BlackEntryInteractiveActor`, `BlackEntryMissionManager` | New primitive phone/console interaction and two checkpoint states; uncompiled, not the full story route |
| Persistence/UI | `BlackEntrySaveGame`, `BlackEntryVerticalSliceHUD` | New basic versioned slot and temporary canvas HUD; uncompiled, not crash-safe persistence or final UMG |
| Map/Content | No authored `.umap`/`.uasset`; `UnrealProject/Content/Python/BlackEntry/create_station_map.py` is a new text-only editor generator | No map has been generated or verified yet; native greybox actors are planned for the saved map, not final Content |
| Archive | `BlackEntryUE.rar` is a 134-byte LFS pointer | Not the expected 346,952,491-byte archive; do not treat the pointer as source |
| Rendering config | `DefaultEngine.ini` | Lumen/VSM/ray tracing/Substrate/DX12 baseline exists, but no measured target-hardware result |
| Default map | `EditorStartupMap` and `GameDefaultMap` now target `/Game/Maps/BlackEntryStation` | Configuration points to the intended temporary map, but the `.umap` must still be generated and verified in Unreal Editor |
| Tests | No runnable Unreal test environment | Source-level checks only; no build, Blueprint, PIE, FPS, visual, or animation proof |

## 3. Recovered source audit

Current remote snapshot: public `Eximow/BLACK-ENTRY-UE` `main`, commit `e9c3ee0d43eae8e12c43a684a57807487347bcbc` (232 files; 283 tree entries). Its extracted `BLACK-ENTRY` tree is at `/tmp/blackentry-remote-audit/main-extracted/BLACK-ENTRY-UE-main/BLACK-ENTRY/BLACK-ENTRY-main` and is byte-identical to the earlier nested archive extraction.

Historical archive: `BLACK-ENTRY.zip`, 33,735,704 bytes, SHA-256 `2fc4efd1d7847ed26a4a84d457054812634105f126ac15dcf92b669e336a3a75`, present in commits `8726a6a...` and `d7de1b9...` with the same Git blob. It has 237 entries and no unsafe paths. The earlier temporary inspection path is `/tmp/blackentry-original/BLACK-ENTRY-main`; neither inspection path was imported into the workspace.

All six commit trees were reviewed. The older commits contain only the same skeleton, LFS pointers, and the historical ZIP; no additional `.uproject`, `.uasset`, `.umap`, or `Content/` files were found.

Follow-up on the user-provided `BlackEntryUE.rar` GitHub link: the remote Git blob and the local file are the same 134-byte LFS pointer. The API raw response is also that pointer. Git LFS batch found the expected object (`29d17eb7...f7de0`, 346,952,491 bytes), but its signed download URL is on `github-cloud.githubusercontent.com`, and the raw URL redirects to `media.githubusercontent.com`; neither host is permitted by this sandbox. The actual RAR was therefore not downloaded or inspected. A direct workspace upload is required if this archive is to be used.

| Recovered area | What is present | What is missing or needs review |
|---|---|---|
| Unreal C++ | 68 files: 32 `.cpp`, 33 `.h`, and 3 `.cs`; original `BLACK_ENTRY.Build.cs` also declares AIModule, StateTreeModule, GameplayStateTreeModule, UMG, Slate, and PhysicsCore | No `.uproject`, `Content/`, `.uasset`, `.umap`, or `.ini`; cannot be opened as a complete project as archived. Dependencies require UE 5.8 review before import |
| First-person base | `BLACK_ENTRYCharacter` creates first-person mesh/camera and Enhanced Input bindings | Existing derived player code also contains Bodycam and tactical weapon logic; default camera/variant must be reviewed against the explicit no-Bodycam requirement |
| Player systems | Sprint/stamina, crouch/sneak, flashlight, interaction trace, weapon components, runtime input fallbacks | No complete mission/phone/story/save implementation found; assets referenced by path are absent |
| Interaction | `IBlackEntryInteractable`, `ABlackEntryDoorActor` | Door currently uses an engine cube as a placeholder; production door assets and dependency review needed |
| UI | `ABlackEntryHUD`, Horror/Shooter UI classes | HUD includes Bodycam/chest-camera stamp; professional UMG flow and assets are not present |
| AI | Shooter AIController, NPC, spawner, EQS context, StateTree utilities | No recovered BT/BB/EQS/StateTree assets; AI must be validated in Unreal, and the desired horror NPC behavior must be defined |
| Story/Prototype | `MissionSystem`, `MissionLocations`, `PoliceStation`, `PoliceOfficers`, `AudioEngine`, `PhoneCall.h` | Prototype is C++20/D3D11/XAudio2, not Unreal; its geometry/audio must be ported or rebuilt deliberately, not assumed to be Unreal assets. `AudioEngine.cpp` synthesizes several sounds; `PhoneCall.h` contains embedded phone dialogue text/timing and PCM data |
| Prototype rooms | `GetRoomName` includes Reception Area, Main Office, Personal Office, Corridor, Restroom, Storage Room, Evidence Storage, Observation Booth, Interview Room, elevator/basement/transport/street | Required room list is represented in Prototype logic, but no Unreal map exists to verify geometry or natural player-room furnishings |
| Prototype story | Personal office chair/phone call → alert main-office officers → follow female officer → elevator/B1 → collect armor/rifle → board SWAT transport → sit/stand/exit/reboard → shutter opens → rainy drive | This is a documented reference route; exact story, dialogue, and feature preservation still need user confirmation against the authoritative original |
| Prototype assets | 86 files (28,538,353 bytes): officer PNGs and `officers.bin`, MakeHuman OBJ/skeleton/weights/54 targets, and license documents | Prototype-specific formats, not Unreal `.uasset` assets or a complete environment/animation/audio/UI set. Conversion, rig/UV/topology/LOD/collision review, provenance approval, and Unreal validation are required |
| Save/load | No game save/load implementation found in recovered gameplay source | Must be designed and tested; QA screenshot output is not save/load |
| Tooling | Prototype has CMake/QA tour and a prebuilt Windows executable | Executable was not run; no Windows/D3D11 toolchain or target device is available here |

### Story and room evidence to preserve

The recovered Prototype documents these mission beats:

1. Go to the personal office and sit at the desk/chair.
2. Wait for and answer the changed telephone ring; listen to the embedded call with timed subtitles.
3. Stand and alert officers in the main office.
4. Follow the female officer to the elevator and press B1.
5. Ride the elevator for 20 seconds to B1.
6. Collect body armor and a rifle from the armory locker.
7. Board the SWAT transport; officers board and take seats.
8. Use the empty player seat, stand/walk, exit or reboard at the rear ramp.
9. Open the roller shutter and drive through rainy nighttime streets.

The Prototype room-name function also identifies the requested station spaces. These are useful requirements for the room graph, but they do not prove that the corresponding Unreal geometry or assets exist.

## 4. Requirements traceability

| Requirement | Current evidence | Status / required work |
|---|---|---|
| Actual BLACK ENTRY, not sample | Latest `main` contains the extracted real `BLACK-ENTRY` source/reference; D-001 remains authoritative and D-002 permits a separate self-authored slice | **Full original project files, including `Content/`, remain pending; no original import has occurred** |
| Preserve identity, story, existing features | Prototype README and mission/room code provide a reference route | Need authoritative story/feature inventory and user confirmation |
| Reception, main office, interrogation/interview, corridors, toilets, storage | Prototype `GetRoomName` includes corresponding spaces; the editor Python generator defines native greybox room primitives | Need generate/reopen the map and validate room graph, reachability, and collision in Unreal; generator is unexecuted |
| Small natural player room with desk, computer, chair, office telephone | Prototype reference plus greybox desk/computer/chair/phone placeholders in the editor map generator | Need map generation and in-engine scale/reachability review; no final assets assumed |
| Ordinary first-person camera, not Bodycam | New `BlackEntryFirstPersonCharacter` uses a capsule-attached camera without spring arm/Bodycam; recovered derived code still has Bodycam reference | New path is uncompiled; test it in Unreal and keep Bodycam out of the default path |
| Realistic Retro 3D + atmospheric horror | No Unreal production art/map in recovered archive | Need asset manifest, art-direction approval, blockout, materials, lighting, and in-engine visual review |
| Models, faces/clothing/equipment, rigging, Idle/walk/turn/stop animations | Prototype has character assets and skinning code; Unreal source references animation paths | Need complete production model/rig/animation inventory and Unreal import/validation |
| Movement and interaction with objects/NPCs | Recovered C++ reference plus new first-person movement/trace and primitive interactive actor | Need compile and test in Unreal; NPC interaction and production doors remain |
| Missions, phone/calls, dialogue, story events | Prototype reference plus new phone → main-office-console state machine | Need full dialogue/audio/story route and automated route tests; slice is uncompiled |
| Save/load | No game save/load implementation found in recovered Unreal or Prototype gameplay code; new basic versioned `BlackEntrySaveGame` slot exists in source | Need compile and round-trip/corruption tests, then atomic writes, backup, migration, and checkpoint validation |
| Professional UI | Recovered HUD reference plus new temporary canvas objective/prompt HUD | Need UMG screens, focus/input flow, readability, and visual testing; slice HUD is not final |
| C++ core, Blueprint, Enhanced Input, BT/AI, Niagara | Recovered C++ uses several of these; no assets | Need module/dependency audit and small compile/test stages |
| Environmental/footstep/door/equipment/voice/music/horror audio | Prototype audio and embedded phone audio exist | Need Unreal audio assets, bus/mixer design, natural variation, and listening tests; no artificial wind/mic running effects |
| Windows 10 / i7-10th / 16 GB / GTX 1660 Ti 6 GB | Target is specified by user | Need target-hardware profile, VRAM/streaming/LOD/load/FPS measurements; no claims yet |
| Lumen/Nanite only when justified | Current config enables Lumen and VSM/ray tracing | Need before/after target-device measurements; Nanite must not be enabled blindly |
| Stage-by-stage testing | No Unreal runtime available | Every stage needs explicit build/runtime/visual/performance evidence or an identified blocker |

## 5. Proposed Unreal architecture

This is the target architecture. The D-002 vertical slice implements only a small subset of these boundaries; the remaining classes/systems are proposals, not claims of existence.

### 5.1 Module and ownership boundaries

```text
BlackEntryGameMode / GameState
  owns match/session rules and checkpoint boundaries

BlackEntryPlayerController
  owns local Enhanced Input contexts, UI input mode, camera/session flow

BlackEntryPlayerCharacter
  owns capsule, movement, ordinary first-person eye camera, interaction trace
  (no Bodycam modifier in the default path)

BlackEntryInteractionComponent / IBlackEntryInteractable
  owns focus/prompt and object/NPC interaction contracts

BlackEntryMissionComponent / UBlackEntryMissionData
  owns mission stage, story flags, phone/call state, dialogue commands, objectives

BlackEntrySaveSubsystem / UBlackEntrySaveGame
  owns versioned plain-data snapshots, atomic writes, backup and migration

BlackEntryNPCController / UBlackEntryPerceptionComponent
  owns AI possession, perception facts, navigation requests
  BT/StateTree assets own decisions; C++ owns reusable tasks/services

BlackEntryHUD / UMG screens
  subscribe to gameplay events; do not poll gameplay every frame

BlackEntryAudioComponent / audio bus layout
  owns footsteps, doors, equipment, ambience, voices, music, horror cues
```

### 5.2 Data and content flow

```text
IA_* / IMC_* (Enhanced Input assets)
  -> PlayerController / Character
  -> InteractionComponent -> Interactable actors/NPCs
  -> MissionComponent -> story events -> HUD/audio/NPC/save checkpoints

Station map (.umap) + Data assets
  -> room/door/prop/NPC placements
  -> navigation and mission validation

Dialogue/mission data (Unreal data assets or validated JSON)
  -> line IDs, speakers, conditions, commands, checkpoints
  -> string tables for localized display text
```

### 5.3 Conventions

- Keep core gameplay in C++; use Blueprint classes for designer-facing actors, widgets, and level-specific wiring rather than a Level Blueprint dependency web.
- Use interfaces for interaction and event dispatchers for one-to-many notifications; avoid unnecessary casts and hard asset references.
- Keep `UObject` pointers GC-visible with `UPROPERTY`/`TObjectPtr`; use weak pointers for non-owning references where appropriate.
- Add Enhanced Input contexts at a valid local-player/possession point and bind discrete actions with `Started`/`Completed`, continuous axes with `Triggered`.
- Use a typed Blackboard for AI facts and run Behavior Trees from the AIController; use StateTree only after reviewing the recovered implementation and user approval for a second AI system.
- Use Niagara only for justified effects, with explicit User parameters, bounds, lifetime, pooling, and renderer/performance checks.
- Save IDs, flags, numbers, and RNG state—not live UObject references. Use a versioned schema, temporary file plus backup/atomic replacement, defensive loading, and checkpoint autosaves.
- Keep production assets separate from greybox placeholders and record source/license/provenance for every asset.

## 6. Rendering and target-hardware plan

- Start from the recovered/current UE 5.8 configuration only after a dependency and target-device review.
- Establish a repeatable route and capture CPU/GPU frame time, draw calls, memory, VRAM, streaming/load time, and p95/p99 frame times on the GTX 1660 Ti target.
- Compare Lumen, VSM, ray-traced shadows/reflections, Substrate, and DX12/SM6 settings against a cheaper fallback. Enable a feature only when its visual benefit justifies its cost.
- Do not enable Nanite by default. Evaluate it only for suitable static geometry after measuring memory, streaming, and LOD behavior.
- Use LODs, texture streaming, instancing, material sharing, fixed Niagara bounds where needed, and loading screens based on measured bottlenecks.
- Test the same route at 1280×720 and 1920×1080, with the intended quality preset, and report actual hardware/build/scene numbers.

## 7. Migration roadmap and evaluation gates

### Stage 0 — Recovery and audit (complete)

- Read skills and current project.
- Recover and inventory the real source archive.
- Record missing Unreal metadata/Content and proposed architecture.
- **Exit evidence:** this document and `AGENT.md`; no runtime claim.

### Stage 0b — Self-authored vertical slice and editor map generator (source added; verification blocked)

- Added separate first-person character/controller, editor-only native-actor station greybox generator, primitive interaction, phone/console mission states, basic save/load, temporary HUD, and map-driven vertical-slice game mode under D-002.
- Enabled editor Python scripting and pointed editor/game startup maps to `/Game/Maps/BlackEntryStation`; the GameMode no longer spawns a replacement station/environment to conceal a missing map.
- Preserved the older sample classes and legacy runtime station for dependency review; kept all placeholders explicitly non-final.
- **Exit gate (not met):** Unreal Editor 5.8 compile, run the Python generator, verify `Content/Maps/BlackEntryStation.umap` exists and reopens with actors, then test PIE, WASD/mouse/Space/E controls, room reachability, phone/console route, save/relaunch, and visual review with actual logs/results.

### Stage 1 — Authoritative source import and backup (waiting for source delivery)

- Receive the full original Unreal project selected in D-001, including `.uproject` and `Content/`.
- Preserve a backup of the current project and the recovered archive.
- Import without deleting existing files; produce a dependency/asset manifest.
- **Exit gate:** file inventory, hashes, backup path, and dependency review are documented; no overwritten original assets.

### Stage 2 — Project restoration and compile foundation

- Restore/create the UE 5.8 `.uproject`, module targets, config, and required plugins based on the selected source.
- Import only the selected original C++ initially; keep the sample isolated.
- Run UBT Editor target build and fix every error/warning in touched files.
- Run existing automation tests where available; confirm the expected test names actually ran.
- **Exit gate:** successful build log and test report; otherwise remain blocked.

### Stage 3 — Ordinary first-person player and input

- Implement/verify capsule movement, mouse look, walk/sprint/crouch/sneak, interaction, and natural first-person eye camera.
- Create/author IA/IMC assets; remove Bodycam from the default path only after dependency review and approval.
- Test physical mappings, respawn/possession, UI/game input transitions, and movement metrics.
- **Exit gate:** compile + PIE input/movement tests and recorded results.

### Stage 4 — Police-station blockout and room graph

- Run the editor-only generator in UE 5.8 and save/reopen `/Game/Maps/BlackEntryStation`; verify native mesh/light actors are present without relying on `BeginPlay`.
- Author reception, main office, interview/interrogation room, corridors, restroom/toilets, storage/evidence storage, observation booth, and personal office.
- Include desk, computer, chair, and office telephone in the personal room; verify scale and reachability.
- Use greybox only as a temporary blockout; test collisions, doors, navigation, and critical path before dressing.
- **Exit gate:** confirmed `.umap` persistence plus room-by-room PIE walkthrough and reachability/soft-lock checks.

### Stage 5 — Interaction, missions, phone, dialogue, and story

- Port the documented mission route into data-driven Unreal systems.
- Implement object/NPC interaction, telephone ringing/call, timed dialogue/subtitles, objectives, officer briefing, elevator, gear, transport, shutter, and rainy drive.
- Add checkpoints at safe boundaries.
- **Exit gate:** automated mission route test plus manual PIE playthrough; no skipped stages.

### Stage 6 — NPCs, animation, audio, and UI

- Import/validate production models, faces/clothing/equipment, standard rigs, and Idle/walk/turn/stop animations.
- Implement NPC perception/navigation and the selected BT/StateTree approach; test decisions and pathfinding.
- Port natural environmental/footstep/door/equipment/voice/music/horror audio; mix and listen.
- Build professional UMG HUD, pause/settings/save/load screens with focus and input-mode handling.
- **Exit gate:** asset validation, AI functional tests, animation review, audio listening, UI size/focus tests.

### Stage 7 — Save/load and persistence

- Implement versioned plain-data save slots/autosave, atomic writes, backup, migration, and defensive load.
- Test round-trip, corrupted primary fallback, newer-version refusal, quit/relaunch, and checkpoint restoration.
- **Exit gate:** named save tests and real quit/relaunch evidence.

### Stage 8 — Performance, packaging, and final acceptance

- Profile on the specified target hardware; tune rendering, VRAM, streaming, LOD, loading, and FPS with before/after measurements.
- Validate all assets/Blueprints, cook/package Win64, smoke-run the packaged game, and test the actual target.
- **Exit gate:** successful build/package logs, packaged smoke test, target-hardware performance report, and user-approved visual/gameplay review.

## 8. Decisions and source status

1. **Authoritative source — selected:** the user chose the full original Unreal project, including `.uproject` and `Content/`, for exact asset/story preservation. The remote source-only `BLACK-ENTRY` snapshot has been audited, but the required project files have not been supplied; decision D-001 is recorded in `docs/decisions.md`.
2. **Self-authored slice — D-002:** the user instructed the agent to build missing items directly. A separate, non-final vertical slice may be authored now; it does not replace D-001 or make greybox/placeholder assets final. D-002 is recorded in `docs/decisions.md`.
3. **Variant/camera scope — standing constraint:** the ordinary first-person horror path is canonical; Bodycam and the separate Shooter variant are not the default experience. Any removal will still be dependency-reviewed and approved before deletion.
4. **Missing production assets:** identify which assets/software/access are needed before generating or sourcing final replacements. Self-authored greybox placeholders are allowed only as temporary vertical-slice material; no fake asset will be called final.

## 9. Verification commands for the Unreal environment

Map generation is an interactive editor step, not a headless commandlet claim:
compile the project, save/close dirty maps, then run
`Content/Python/BlackEntry/create_station_map.py` from the UE 5.8 Python console.
Confirm the saved map by reopening it before PIE. The following build/test
commands are planned, not executed here:

```bat
Engine\Build\BatchFiles\Build.bat BlackEntryUEEditor Win64 Development -Project="<absolute path>\UnrealProject\BlackEntryUE.uproject" -WaitMutex
UnrealEditor-Cmd.exe <absolute path>\UnrealProject\BlackEntryUE.uproject -run=CompileAllBlueprints -unattended -nullrhi
UnrealEditor-Cmd.exe <absolute path>\UnrealProject\BlackEntryUE.uproject -run=DataValidation -unattended
UnrealEditor-Cmd.exe <absolute path>\UnrealProject\BlackEntryUE.uproject -ExecCmds="Automation RunTest BLACK_ENTRY;Quit" -unattended -nullrhi -ReportExportPath="<fresh report directory>"
```

For rendered Niagara/visual tests, use `-RenderOffscreen` with a suitable GPU instead of `-nullrhi`. For packaging, use the UE 5.8 UAT `BuildCookRun` path after the project and maps are valid. Read logs and reports; a zero exit code alone is not proof that the intended test ran.

## 10. Immediate next action

Two access gaps remain before the next real validation:

1. **Authoritative source (D-001):** provide the complete original Unreal project, including `.uproject`, `Content/`, maps/assets, and available source/config, or upload the real `BlackEntryUE.rar` into the workspace. The 134-byte Git LFS pointer is not the archive.
2. **Unreal 5.8 runtime:** provide an accessible UE 5.8 Editor/UBT environment or a connected Windows editor with a display/GPU. This sandbox has no Unreal toolchain, display server, or GPU.

Once the original source arrives, perform Stage 1 backup, inventory, hashes, and dependency review before importing anything; do not overwrite existing files. For the separate D-002 slice, the first test in UE 5.8 is to compile `UnrealProject/BlackEntryUE.uproject`, run `Content/Python/BlackEntry/create_station_map.py` from the editor Python console after saving/closing dirty maps, confirm that `Content/Maps/BlackEntryStation.umap` is created and reopens with native greybox actors, then test WASD/mouse/Space/E, the telephone → main-office-console route, and save/relaunch. Record actual build/editor/PIE results. No build, PIE, screenshot, FPS, or packaging claim is made until those tests run.
