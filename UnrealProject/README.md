# BLACK-ENTRY UE — self-authored vertical slice (unverified)

This project contains a small, self-authored Unreal Engine 5.8 C++ vertical
slice. It is **not the original BLACK ENTRY game**, not a saved `.umap`, and not
final production content. The original-source audit and migration roadmap are
in `../MIGRATION_PLAN.md`; the operating record is in `../AGENT.md`.

## Implemented in this slice

- `Source/BlackEntryUE/BlackEntryFirstPersonCharacter.h/.cpp`
  - Ordinary first-person camera attached to the capsule; no spring arm or
    Bodycam in this path.
  - Hidden sample body, capsule movement, jump, and a short interaction trace.
- `Source/BlackEntryUE/BlackEntryVerticalSliceController.h/.cpp`
  - Extends the existing Enhanced Input controller without replacing it.
  - Adds the **E** interaction action to the existing native mapping context.
- `Source/BlackEntryUE/Station/BlackEntryStation.h/.cpp`
  - Runtime greybox geometry for Reception, Main Office, Personal Office,
    Corridor, Restroom, Storage, Evidence Storage, and Interview Room.
  - Personal-office desk, computer, chair, and telephone placeholders.
  - Engine primitive meshes and point lights only; no production assets.
- `Source/BlackEntryUE/BlackEntryInteractiveActor.h/.cpp`
  - Reusable primitive interaction actor and prompt.
- `Source/BlackEntryUE/BlackEntryMissionManager.h/.cpp`
  - Small phone → main-office-console mission state machine.
  - Basic versioned save/load through the `BlackEntryVerticalSlice` slot.
- `Source/BlackEntryUE/BlackEntryVerticalSliceHUD.h/.cpp`
  - Temporary canvas objective and interaction prompt; this is not final UMG.
- `Source/BlackEntryUE/BlackEntryVerticalSliceGameMode.h/.cpp`
  - Selects the new pawn, controller, and HUD and spawns the vertical slice.
- `Config/DefaultEngine.ini`
  - Selects `BlackEntryVerticalSliceGameMode` as the global default game mode.

The older sample classes (`BlackEntryCharacter`, `BlackEntryGameMode`, and
`SampleScene/BlackEntryEnvironment`) remain in the source tree for comparison;
they are not the new default pawn/game mode.

## Open and test in Unreal Editor 5.8

1. Open `UnrealProject/BlackEntryUE.uproject` with Unreal Engine 5.8 and allow
   the C++ project to compile and generate project files.
2. Open a blank level. The global default game mode is already set to
   `BlackEntryVerticalSliceGameMode`; if a level has an override, clear it or
   select that class under **World Settings → GameMode Override**.
3. Press **Play**. The game mode spawns the station and mission manager at
   runtime. No authored map or binary input assets are required for this slice.
4. Controls:
   - **W/A/S/D** — move
   - **Mouse** — look
   - **Space** — jump
   - **E** — interact with the focused telephone/console
5. The mission manager loads the basic save slot when it begins play and saves
   at the two vertical-slice checkpoints. This is not the final atomic,
   crash-safe save system required by the migration plan.

## Important boundaries

- The station is a **temporary greybox**, not the original police-station map.
- Engine cubes and lights are placeholders, not final models, materials,
  animation, audio, UI, AI, or Niagara content.
- Unreal `.uasset` and `.umap` files must be authored/finalized in Unreal Editor;
  they are not created by these text files.
- The original full Unreal project selected in D-001 is still missing. This
  slice does not replace or validate that source.
- No Unreal Editor, UBT, Blueprint compilation, PIE, visual, audio, FPS,
  save/load round-trip, or packaging test has been run in this sandbox.

## Verification status

Only source-level/static checks are performed here. The new C++ has **not been
compiled** and the slice has **not been played**. Use the Unreal Editor build
and test gates in `../MIGRATION_PLAN.md` before making any runtime claim.
