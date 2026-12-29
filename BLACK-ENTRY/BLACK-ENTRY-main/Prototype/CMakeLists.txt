cmake_minimum_required(VERSION 3.20)
project(BlackEntry LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(BlackEntry WIN32
    src/main.cpp
    src/core/Input.cpp
    src/graphics/D3DContext.cpp
    src/graphics/ShaderLibrary.cpp
    src/graphics/TextureGen.cpp
    src/graphics/MeshGen.cpp
    src/graphics/Renderer.cpp
    src/graphics/HudRenderer.cpp
    src/world/PoliceStation.cpp
    src/player/PlayerController.cpp
    src/npc/SkinnedCharacter.cpp
    src/npc/PoliceOfficers.cpp
    src/audio/AudioEngine.cpp
    src/game/Mission.cpp
    src/qa/QARunner.cpp
    EmbeddedAssets.rc
)

target_include_directories(BlackEntry PRIVATE src "${CMAKE_CURRENT_SOURCE_DIR}")

target_compile_definitions(BlackEntry PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

if(MSVC)
    target_compile_options(BlackEntry PRIVATE /W3 /permissive- /MP)
endif()

target_link_libraries(BlackEntry PRIVATE
    d3d11
    dxgi
    d3dcompiler
    dxguid
    winmm
    gdi32
    user32
    windowscodecs
    ole32
    shlwapi
)
