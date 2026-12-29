# BLACK ENTRY — Police Station Environment Prototype

First-person PC horror environment prototype built entirely from code in **C++20 + Direct3D 11 + Win32 + XAudio2** (zero Unreal/Unity). The Windows x64 executable includes all character meshes and textures; no asset folder or separate download is required.

## Controls
- `W A S D`: Move
- `Mouse`: Look (click window to capture mouse, `ESC` to unlock/exit outside the call; hold `ESC` for one second during the phone call to skip)
- `E`: Sit in the personal-office chair, answer the ringing phone, stand up, alert the officers, call/operate the elevator, collect gear, board or exit the SWAT transport, sit/stand in its empty seat, or open/close the reception exit
- `F`: Toggle flashlight
- `Left Shift`: Sprint
- `Left Ctrl` / `C`: Crouch
- `F1` – `F4`: Switch internal render resolution (`640x360`, `854x480`, `960x540` default, `1280x720`)
- `F11`: Toggle borderless fullscreen

The first mission is shown in the top-right. A general **yellow diamond** points to the current objective; there is no mission map or route overlay. Go to the personal office at the east end of the corridor, sit at your desk, and answer the changed ringtone. The English telephone conversation is embedded in the executable and has timed subtitles; no internet connection or speech runtime is required.

After the call, stand up and alert the officers in the main office. Five officers rush to their computers while the female officer runs to the new elevator behind the office. Follow her, enter the elevator, and press `E` at B1. The moving cab descends for 20 seconds with the female officer; you can walk inside it while it moves. When the doors open, 12 armed SWAT officers in helmets, visors and covered faces are waiting in the enlarged garage. Follow the diamond to the east-wall armory locker to collect body armor and a rifle, then follow it to the transport. Boarding starts the SWAT team’s boarding sequence; all 12 officers enter and take their seats. The empty right-hand seat is marked: approach it and press `E` to sit, then `E` again to stand and walk around. The rear ramp is guarded while moving; after the truck stops, approach its rear doorway and press `E` to exit or reboard. The 12 operators have distinct idle activities; a separate driver sits at the wheel and animates while the vehicle moves. Once everyone is aboard, the roller shutter directly opposite the truck rises and the vehicle drives through rainy nighttime streets. The reception exit remains optional and can be opened separately.

## Build & Run
The prebuilt `BlackEntry.exe` runs on Windows 10/11 x64 with Direct3D 11. Download that single file and double-click it; no separate asset folder is needed. Audio is optional and the game still starts if XAudio2 or a playback device is unavailable.

To build from source, use Visual Studio Build Tools / Community (MSVC + Windows 10/11 SDK) and CMake/Ninja:
```bat
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
cmake -S C:\BLACK_ENTRY\Prototype -B C:\BLACK_ENTRY\Prototype\build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build C:\BLACK_ENTRY\Prototype\build
C:\BLACK_ENTRY\Prototype\build\BlackEntry.exe
```

Run automated walkthrough, collision, mission, performance benchmark, and screenshot capture:
```bat
C:\BLACK_ENTRY\Prototype\build\BlackEntry.exe --qa-tour
```
The QA tour checks the full briefing → 20-second elevator → gear → transport sequence, roller shutter, seated/standing interaction and rainy drive, and saves scenario screenshots to `qa_output`.
