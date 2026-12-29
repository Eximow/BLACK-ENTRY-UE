"""Create the temporary BLACK ENTRY greybox map inside Unreal Editor 5.8.

Run this from Unreal Editor's Python console after compiling the C++ project:
    py "<absolute-project-path>\\Content\\Python\\BlackEntry\\create_station_map.py"

The script creates /Game/Maps/BlackEntryStation and saves native StaticMeshActor,
PointLight, PlayerStart, and project gameplay actors into that map. It does not
rely on BeginPlay to make the editor view visible. Existing labelled greybox
actors are updated in place; other actors are not deleted.

Safety: PIE and dirty map packages stop the script before any level is changed.
Back up an existing map before using the repair path. This is a temporary
blockout, not the original BLACK ENTRY Content or a production environment.
"""

import os

import unreal


MAP_PATH = "/Game/Maps/BlackEntryStation"
MAP_RELATIVE_FILE = os.path.join("Content", "Maps", "BlackEntryStation.umap")
CUBE_PATH = "/Engine/BasicShapes/Cube.Cube"
ZERO = unreal.Vector(0.0, 0.0, 0.0)
ZERO_ROTATOR = unreal.Rotator(0.0, 0.0, 0.0)
PLAYER_SPAWN = unreal.Vector(-16000.0, -1500.0, 250.0)

REQUIRED_LABELS = []
BOX_LABELS = []


def vec(values):
    if all(hasattr(values, axis) for axis in ("x", "y", "z")):
        values = (values.x, values.y, values.z)
    else:
        values = tuple(values)
    return unreal.Vector(float(values[0]), float(values[1]), float(values[2]))


def resolve_class(class_or_type):
    """Accept both UE Python class wrappers and reflected UClass objects."""
    static_class = getattr(class_or_type, "static_class", None)
    return static_class() if callable(static_class) else class_or_type


def require_class(class_path):
    native_class = unreal.load_class(None, class_path)
    if native_class is None:
        raise RuntimeError(
            "Could not load {}. Compile the C++ project in Unreal Editor first.".format(
                class_path
            )
        )
    return native_class


def get_editor_world():
    editor_subsystem = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    if editor_subsystem is None:
        raise RuntimeError("UnrealEditorSubsystem is unavailable; run in the full editor.")
    world = editor_subsystem.get_editor_world()
    if world is None:
        raise RuntimeError("The editor world is not loaded.")
    return world


def world_is_target(world):
    if world is None:
        return False
    path = world.get_path_name()
    return path == MAP_PATH or path.startswith(MAP_PATH + ".")


def map_file_exists():
    if unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH):
        return True
    project_directory = unreal.SystemLibrary.get_project_directory()
    return os.path.isfile(os.path.join(project_directory, MAP_RELATIVE_FILE))


def check_editor_safety(level_subsystem):
    if level_subsystem.is_in_play_in_editor():
        raise RuntimeError("Exit PIE before creating or repairing the editor map.")
    dirty_packages = unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages()
    if len(dirty_packages) > 0:
        names = [package.get_name() for package in dirty_packages]
        raise RuntimeError(
            "Save or close dirty map packages before running this script; "
            "refusing to discard unsaved editor work: {}".format(names)
        )


def open_or_create_map(level_subsystem):
    world = get_editor_world()
    if map_file_exists():
        if not world_is_target(world):
            # UE 5.8 has no unsaved-changes policy argument here. The dirty-map
            # guard above is therefore required before this level switch.
            if not level_subsystem.load_level(MAP_PATH):
                raise RuntimeError("Could not load {}".format(MAP_PATH))
        action = "loaded"
    else:
        # Explicit False keeps this a conventional, non-partitioned greybox map.
        if not level_subsystem.new_level(MAP_PATH, False):
            raise RuntimeError("Could not create {}".format(MAP_PATH))
        action = "created"

    world = get_editor_world()
    if not world_is_target(world):
        raise RuntimeError(
            "Editor did not open the requested map. Current level: {}".format(
                world.get_path_name()
            )
        )
    return action


def find_actor(actor_subsystem, label):
    for actor in actor_subsystem.get_all_level_actors():
        if actor and actor.get_actor_label() == label:
            return actor
    return None


def ensure_actor(actor_subsystem, actor_class, label, location, rotation=ZERO_ROTATOR):
    actor = find_actor(actor_subsystem, label)
    if actor is None:
        actor = actor_subsystem.spawn_actor_from_class(
            resolve_class(actor_class), location, rotation, False
        )
        if actor is None:
            raise RuntimeError("Could not spawn {}".format(label))
    actor.set_actor_label(label)
    actor.set_actor_location(location)
    actor.set_actor_rotation(rotation)
    REQUIRED_LABELS.append(label)
    return actor


def ensure_box(actor_subsystem, cube, label, location, size):
    actor = ensure_actor(
        actor_subsystem, unreal.StaticMeshActor, label, vec(location)
    )
    component = actor.get_component_by_class(resolve_class(unreal.StaticMeshComponent))
    if component is None:
        raise RuntimeError("{} has no StaticMeshComponent".format(label))
    component.set_static_mesh(cube)
    actor.set_actor_scale3d(vec(value / 100.0 for value in size))
    # The engine cube supplies simple collision. Keep the explicit profile so
    # the blockout has predictable blocking collision when placed in the map.
    component.set_editor_property("collision_profile_name", "BlockAll")
    component.set_editor_property(
        "collision_enabled", unreal.CollisionEnabled.QUERY_AND_PHYSICS
    )
    BOX_LABELS.append(label)
    return actor


def ensure_light(actor_subsystem, label, location):
    actor = ensure_actor(
        actor_subsystem, unreal.PointLight, label, vec(location)
    )
    component = actor.get_component_by_class(resolve_class(unreal.PointLightComponent))
    if component is None:
        raise RuntimeError("{} has no PointLightComponent".format(label))
    component.set_editor_property("intensity", 800.0)
    component.set_editor_property("attenuation_radius", 6000.0)
    return actor


def ensure_project_actor(
    actor_subsystem, actor_class, label, location, scale=None, properties=None
):
    actor = ensure_actor(actor_subsystem, actor_class, label, vec(location))
    if scale is not None:
        actor.set_actor_scale3d(vec(value / 100.0 for value in scale))
    for property_name, value in (properties or {}).items():
        actor.set_editor_property(property_name, value)
    return actor


def add_room(actor_subsystem, cube, name, center, size, door_at_back=False):
    cx, cy, cz = center
    sx, sy, height = size
    half_width = sx * 0.5
    half_depth = sy * 0.5
    wall_thickness = 200.0
    door_width = min(1800.0, sx * 0.35)
    door_height = min(220.0, height * 0.75)
    segment_width = (sx - door_width) * 0.5

    # Bottom rooms open north into the central corridor; upper rooms open
    # south into it. The opposite wall remains solid on the exterior side.
    if door_at_back:
        door_y = cy + half_depth
        solid_y = cy - half_depth
        solid_label = name + "_FrontWall"
        left_label = name + "_BackLeft"
        right_label = name + "_BackRight"
        lintel_label = name + "_BackLintel"
    else:
        door_y = cy - half_depth
        solid_y = cy + half_depth
        solid_label = name + "_BackWall"
        left_label = name + "_FrontLeft"
        right_label = name + "_FrontRight"
        lintel_label = name + "_Lintel"

    ensure_box(
        actor_subsystem,
        cube,
        name + "_Floor",
        (cx, cy, cz - 100.0),
        (sx, sy, 200.0),
    )
    ensure_box(
        actor_subsystem,
        cube,
        solid_label,
        (cx, solid_y, cz + height * 0.5),
        (sx, wall_thickness, height),
    )
    ensure_box(
        actor_subsystem,
        cube,
        name + "_LeftWall",
        (cx - half_width, cy, cz + height * 0.5),
        (wall_thickness, sy, height),
    )
    ensure_box(
        actor_subsystem,
        cube,
        name + "_RightWall",
        (cx + half_width, cy, cz + height * 0.5),
        (wall_thickness, sy, height),
    )
    ensure_box(
        actor_subsystem,
        cube,
        left_label,
        (cx - door_width * 0.5 - segment_width * 0.5, door_y, cz + height * 0.5),
        (segment_width, wall_thickness, height),
    )
    ensure_box(
        actor_subsystem,
        cube,
        right_label,
        (cx + door_width * 0.5 + segment_width * 0.5, door_y, cz + height * 0.5),
        (segment_width, wall_thickness, height),
    )
    lintel_height = height - door_height
    ensure_box(
        actor_subsystem,
        cube,
        lintel_label,
        (cx, door_y, cz + door_height + lintel_height * 0.5),
        (door_width, wall_thickness, lintel_height),
    )


def build_greybox(actor_subsystem, cube):
    rooms = [
        ("Reception", (0.0, 0.0, 0.0), (8000.0, 6000.0, 300.0), True),
        ("MainOffice", (14000.0, 0.0, 0.0), (8000.0, 6000.0, 300.0), True),
        ("PersonalOffice", (-14000.0, 0.0, 0.0), (8000.0, 6000.0, 300.0), True),
        ("Restroom", (-14000.0, 10000.0, 0.0), (6000.0, 5000.0, 300.0), False),
        ("Storage", (0.0, 10000.0, 0.0), (6000.0, 5000.0, 300.0), False),
        ("EvidenceStorage", (14000.0, 10000.0, 0.0), (6000.0, 5000.0, 300.0), False),
        ("Interview", (0.0, 18000.0, 0.0), (6000.0, 5000.0, 300.0), False),
    ]
    for name, center, size, door_at_back in rooms:
        add_room(actor_subsystem, cube, name, center, size, door_at_back)

    ensure_box(
        actor_subsystem,
        cube,
        "CentralCorridorFloor",
        (0.0, 9250.0, -110.0),
        (36000.0, 12500.0, 200.0),
    )

    lights = [
        ("ReceptionLight", (0.0, 0.0, 250.0)),
        ("MainOfficeLight", (14000.0, 0.0, 250.0)),
        ("PersonalOfficeLight", (-14000.0, 0.0, 250.0)),
        ("RestroomLight", (-14000.0, 10000.0, 250.0)),
        ("StorageLight", (0.0, 10000.0, 250.0)),
        ("EvidenceLight", (14000.0, 10000.0, 250.0)),
        ("InterviewLight", (0.0, 18000.0, 250.0)),
    ]
    for label, location in lights:
        ensure_light(actor_subsystem, label, location)

    furnishings = [
        ("PersonalOffice_Desk", (-14000.0, 0.0, 75.0), (2400.0, 1200.0, 150.0)),
        ("PersonalOffice_Computer", (-14000.0, -300.0, 350.0), (700.0, 400.0, 500.0)),
        ("PersonalOffice_Chair", (-14000.0, 1400.0, 60.0), (1000.0, 1000.0, 120.0)),
        ("Reception_Desk", (0.0, 0.0, 75.0), (2400.0, 1000.0, 150.0)),
        ("Restroom_Sink", (-14000.0, 10000.0, 100.0), (1200.0, 600.0, 200.0)),
        ("Storage_Shelf", (0.0, 10000.0, 150.0), (2400.0, 800.0, 300.0)),
        ("Evidence_Cabinet", (14000.0, 10000.0, 150.0), (1600.0, 800.0, 300.0)),
        ("Interview_Table", (0.0, 18000.0, 75.0), (2200.0, 1000.0, 150.0)),
    ]
    for label, location, size in furnishings:
        ensure_box(actor_subsystem, cube, label, location, size)


def build_gameplay_actors(
    actor_subsystem, interactive_class, mission_class, environment_class
):
    ensure_project_actor(
        actor_subsystem,
        interactive_class,
        "PersonalOffice_Phone",
        (-13000.0, -400.0, 200.0),
        (500.0, 350.0, 180.0),
        {"prompt": "Answer telephone [E]", "interaction_id": "Phone"},
    )
    ensure_project_actor(
        actor_subsystem,
        interactive_class,
        "MainOffice_Console",
        (14000.0, 0.0, 200.0),
        (600.0, 400.0, 400.0),
        {"prompt": "Inspect console [E]", "interaction_id": "MainOfficeConsole"},
    )
    ensure_project_actor(
        actor_subsystem, mission_class, "BlackEntryMissionManager", ZERO
    )
    ensure_project_actor(
        actor_subsystem,
        environment_class,
        "BlackEntryEnvironment",
        (0.0, 0.0, -200.0),
    )
    player_start = ensure_actor(
        actor_subsystem, unreal.PlayerStart, "PlayerStart_BlackEntry", PLAYER_SPAWN
    )
    player_start.set_actor_rotation(ZERO_ROTATOR)


def verify_actors(actor_subsystem):
    actors = actor_subsystem.get_all_level_actors()
    by_label = {}
    for actor in actors:
        if actor:
            by_label[actor.get_actor_label()] = actor
    missing = [label for label in REQUIRED_LABELS if label not in by_label]
    if missing:
        raise RuntimeError("Map verification failed; missing actors: {}".format(missing))
    for label in BOX_LABELS:
        actor = by_label[label]
        if actor.get_component_by_class(resolve_class(unreal.StaticMeshComponent)) is None:
            raise RuntimeError("Map verification failed; {} has no mesh".format(label))


def main():
    # Reset lists when the script is executed more than once in one interpreter.
    del REQUIRED_LABELS[:]
    del BOX_LABELS[:]

    level_subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if level_subsystem is None or actor_subsystem is None:
        raise RuntimeError(
            "Editor level/actor subsystems are unavailable. Enable the built-in "
            "Python Editor Script Plugin and Editor Scripting Utilities, then restart."
        )
    check_editor_safety(level_subsystem)

    # Resolve everything before changing the level, so a missing C++ build cannot
    # leave a newly-created blank map behind.
    interactive_class = require_class(
        "/Script/BlackEntryUE.BlackEntryInteractiveActor"
    )
    mission_class = require_class("/Script/BlackEntryUE.BlackEntryMissionManager")
    environment_class = require_class("/Script/BlackEntryUE.BlackEntryEnvironment")
    cube = unreal.EditorAssetLibrary.load_asset(CUBE_PATH)
    if cube is None:
        raise RuntimeError("Could not load the engine cube mesh: " + CUBE_PATH)

    action = open_or_create_map(level_subsystem)
    print("BLACK ENTRY map {}: {}".format(action, MAP_PATH))
    build_greybox(actor_subsystem, cube)
    build_gameplay_actors(
        actor_subsystem, interactive_class, mission_class, environment_class
    )
    verify_actors(actor_subsystem)

    if not level_subsystem.save_current_level():
        raise RuntimeError("Could not save {}. Check the Output Log.".format(MAP_PATH))
    if not map_file_exists():
        raise RuntimeError("Save returned true but {} was not found on disk.".format(MAP_PATH))

    invalidate = getattr(level_subsystem, "editor_invalidate_viewports", None)
    if callable(invalidate):
        invalidate()

    # Frame the whole non-partitioned blockout in the primary editor viewport.
    # This changes only the editor camera; it is not a rendering/PIE test.
    editor_subsystem = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    editor_subsystem.set_level_viewport_camera_info(
        unreal.Vector(0.0, 9000.0, 30000.0),
        unreal.Rotator(pitch=-90.0, yaw=0.0, roll=0.0),
    )

    print(
        "Saved {} with {} labelled greybox mesh actors and {} total managed actors.".format(
            MAP_PATH, len(BOX_LABELS), len(REQUIRED_LABELS)
        )
    )
    print(
        "Temporary blockout only. Reopen the map and run PIE in UE 5.8 to verify "
        "persistence, collision, controls, and gameplay."
    )


if __name__ == "__main__":
    main()
