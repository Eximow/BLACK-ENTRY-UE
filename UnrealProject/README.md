# BLACK-ENTRY UE — self-authored vertical slice (unverified)

This project contains a small, self-authored Unreal Engine 5.8 C++ vertical
slice and an editor-only Python greybox map generator. It is **not the original
BLACK ENTRY game**, not final production content, and not a substitute for the
original `.uproject` and `Content/` required by D-001. The original-source audit
and migration roadmap are in `../MIGRATION_PLAN.md`; the operating record is in
`../AGENT.md`.

## Implemented in this slice

- `Source/BlackEntryUE/BlackEntryFirstPersonCharacter.h/.cpp`
  - Ordinary first-person camera attached to the capsule; no spring arm or
    Bodycam in this path.
  - Hidden sample body, capsule movement, jump, and a short interaction trace.
- `Source/BlackEntryUE/BlackEntryVerticalSliceController.h/.cpp`
  - Extends the existing Enhanced Input controller without replacing it.
  - Adds the **E** interaction action to the existing native mapping context.
- `Content/Python/BlackEntry/create_station_map.py`
  - Editor-only generator for `/Game/Maps/BlackEntryStation`.
  - Places native mesh actors for Reception, Main Office, Personal Office,
    Corridor, Restroom, Storage, Evidence Storage, and Interview Room.
  - Places personal-office desk, computer, chair, and telephone placeholders,
    native point lights, a PlayerStart, mission manager, and sample environment.
  - When executed in UE, saves those actors into a real `.umap`; editor
    visibility does not depend on runtime station spawning.
- `Source/BlackEntryUE/BlackEntryInteractiveActor.h/.cpp`
  - Reusable primitive interaction actor and prompt. The generated map places
    the telephone and console as saved actors.
- `Source/BlackEntryUE/BlackEntryMissionManager.h/.cpp`
  - Small phone → main-office-console mission state machine.
  - Basic versioned save/load through the `BlackEntryVerticalSlice` slot.
- `Source/BlackEntryUE/BlackEntryVerticalSliceHUD.h/.cpp`
  - Temporary canvas objective and interaction prompt; this is not final UMG.
- `Source/BlackEntryUE/BlackEntryVerticalSliceGameMode.h/.cpp`
  - Selects the new pawn, controller, and HUD.
  - Does **not** spawn a replacement station or environment. It checks that the
    saved map contains the mission manager and interactive actors and logs an
    error if they are missing.
- `Config/DefaultEngine.ini`
  - Selects `BlackEntryVerticalSliceGameMode` as the global default game mode.
  - Sets both `EditorStartupMap` and `GameDefaultMap` to
    `/Game/Maps/BlackEntryStation`.

The older sample classes and the older runtime `Station/BlackEntryStation`
implementation remain in the source tree for comparison/dependency review; they
are not the default map-generation path.

## Create and open the map in Unreal Editor 5.8

The binary map is **not generated in this Linux sandbox**. Run these steps in a
real Unreal Editor 5.8 environment:

1. Open `UnrealProject/BlackEntryUE.uproject` and allow the C++ project to
   compile. The project enables the built-in Python Editor Script Plugin and
   Editor Scripting Utilities for editor targets.
2. Exit PIE and save or close any dirty maps. The generator deliberately stops
   rather than discarding unsaved editor work.
3. Open the editor Python console (the **Cmd** dropdown can be changed to
   **Python**) and run:

   ```text
   py "<absolute-project-path>\Content\Python\BlackEntry\create_station_map.py"
   ```

   Replace `<absolute-project-path>` with the actual folder containing
   `BlackEntryUE.uproject`. If Unreal reports that a project class cannot be
   loaded, compile the C++ project first and run the script again.
4. The script creates or repairs `/Game/Maps/BlackEntryStation`, saves it,
   frames a top-down editor camera, and prints the managed actor count. Confirm
   that `UnrealProject/Content/Maps/BlackEntryStation.umap` exists and that the
   Output Log contains no script error.
5. Open **Content → Maps → BlackEntryStation** (or reopen the editor). Both
   editor startup and game default now point to this map. Press **Play** only
   after the map has been saved and reopened successfully.

Controls:

- **W/A/S/D** — move
- **Mouse** — look
- **Space** — jump
- **E** — interact with the focused telephone/console

The mission manager loads the basic save slot when it begins play and saves at
the two vertical-slice checkpoints. This is not the final atomic, crash-safe
save system required by the migration plan.

## Important boundaries

- The generated station is a **temporary native greybox**, not the original
  police-station map or final production assets.
- Engine cubes and lights are placeholders, not final models, materials,
  animation, audio, UI, AI, or Niagara content.
- The original full Unreal project selected in D-001 is still missing. This
  slice does not replace, import, or validate that source.
- No Unreal Editor, UBT, Blueprint compilation, PIE, visual, audio, FPS,
  save/load round-trip, or packaging test has been run in this sandbox.
- The Python generator has not been executed here; no `.umap` or `.uasset` is
  claimed to exist until it is run in Unreal Editor.

## Verification status

Only source-level/static checks are performed here. The new C++ and Python have
**not been compiled or executed by Unreal**, and the slice has **not been
played**. Use the Unreal Editor build and test gates in `../MIGRATION_PLAN.md`
before making any runtime claim.
