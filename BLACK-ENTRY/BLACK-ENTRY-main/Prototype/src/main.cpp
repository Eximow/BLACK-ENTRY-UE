#include "audio/AudioEngine.h"
#include "core/Input.h"
#include "core/Timer.h"
#include "graphics/D3DContext.h"
#include "graphics/Renderer.h"
#include "game/Mission.h"
#include "npc/PoliceOfficers.h"
#include "player/PlayerController.h"
#include "qa/QARunner.h"
#include "world/PoliceStation.h"
#include <windows.h>
#include <cstdio>
#include <cwchar>
#include <fstream>
#include <string>

namespace {

be::Input g_input;
be::D3DContext* g_d3d = nullptr;
be::MissionSystem* g_mission = nullptr;
bool g_running = true;

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    g_input.ProcessMessage(msg, wParam, lParam);
    switch (msg) {
    case WM_SIZE:
        if (g_d3d && wParam != SIZE_MINIMIZED) {
            g_d3d->ResizeWindow(LOWORD(lParam), HIWORD(lParam));
        }
        return 0;
    case WM_LBUTTONDOWN:
        g_input.SetCursorLocked(true);
        return 0;
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) {
            if (g_mission && g_mission->Stage() == be::MissionStage::InCall) return 0;
            if (lParam & (1 << 30)) return 0;
            if (g_input.IsCursorLocked()) {
                g_input.SetCursorLocked(false);
            } else {
                g_running = false;
                PostQuitMessage(0);
            }
        }
        return 0;
    case WM_DESTROY:
        g_running = false;
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

void ToggleBorderlessFullscreen(HWND hwnd, bool& isFullscreen, WINDOWPLACEMENT& prevPlacement) {
    DWORD style = GetWindowLongW(hwnd, GWL_STYLE);
    if (!isFullscreen) {
        MONITORINFO mi{sizeof(mi)};
        if (GetWindowPlacement(hwnd, &prevPlacement) &&
            GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            SetWindowLongW(hwnd, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
            SetWindowPos(hwnd, HWND_TOP,
                         mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            isFullscreen = true;
        }
    } else {
        SetWindowLongW(hwnd, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(hwnd, &prevPlacement);
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        isFullscreen = false;
    }
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR cmdLine, int nCmdShow) {
    bool qaMode = (cmdLine && wcsstr(cmdLine, L"--qa-tour") != nullptr);
    uint32_t winW = 1280, winH = 720;
    uint32_t intW = 960, intH = 540; // Default subtle retro-realistic internal resolution

    if (cmdLine) {
        if (const wchar_t* resArg = wcsstr(cmdLine, L"--res=")) {
            unsigned rw = 0, rh = 0;
            if (swscanf_s(resArg, L"--res=%ux%u", &rw, &rh) == 2 && rw >= 320 && rh >= 180) {
                intW = rw;
                intH = rh;
            }
        }
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"BlackEntryWindowClass";
    RegisterClassExW(&wc);

    RECT rc{0, 0, static_cast<LONG>(winW), static_cast<LONG>(winH)};
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"BLACK ENTRY — Police Station Prototype",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left, rc.bottom - rc.top,
        nullptr, nullptr, hInst, nullptr
    );
    if (!hwnd) return 1;

    be::D3DContext d3d;
    g_d3d = &d3d;
    if (!d3d.Init(hwnd, winW, winH, intW, intH)) {
        if (!qaMode) MessageBoxW(hwnd, L"Failed to initialize Direct3D 11.", L"BLACK ENTRY", MB_OK | MB_ICONERROR);
        return 1;
    }

    be::Renderer renderer;
    if (!renderer.Init(&d3d)) {
        if (!qaMode) MessageBoxW(hwnd, L"Failed to initialize renderer.", L"BLACK ENTRY", MB_OK | MB_ICONERROR);
        return 1;
    }

    be::StationWorld station;
    station.Build();
    renderer.SetScene(station.objects, station.lights);

    if (qaMode) {
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        UpdateWindow(hwnd);
        int code = be::QARunner::RunAutomatedQA(d3d, renderer, station, L"qa_output");
        renderer.Shutdown();
        d3d.Shutdown();
        return code;
    }

    be::AudioEngine audio;
    audio.Init();

    be::OfficerSystem officers;
    officers.Init();

    be::PlayerController player;
    player.SetPosition({-1.2f, 0.0f, -6.3f}, 0.0f, 0.0f);
    be::MissionSystem mission;
    g_mission = &mission;
    std::vector<be::SceneObject> dynamic;
    dynamic.reserve(768);

    g_input.Init(hwnd);
    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);
    g_input.SetCursorLocked(true);

    be::Timer timer;
    float titleAccum = 0.0f;
    bool isFullscreen = false;
    WINDOWPLACEMENT prevPlacement{sizeof(prevPlacement)};

    MSG msg{};
    while (g_running) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) g_running = false;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!g_running) break;

        float dt = timer.Tick();
        float elapsed = static_cast<float>(timer.Elapsed());
        g_input.BeginFrame();

        // Configurable internal resolution presets: F1=640x360, F2=854x480, F3=960x540, F4=1280x720
        if (g_input.WasPressed(VK_F1)) d3d.SetInternalResolution(640, 360);
        if (g_input.WasPressed(VK_F2)) d3d.SetInternalResolution(854, 480);
        if (g_input.WasPressed(VK_F3)) d3d.SetInternalResolution(960, 540);
        if (g_input.WasPressed(VK_F4)) d3d.SetInternalResolution(1280, 720);
        if (g_input.WasPressed(VK_F11)) ToggleBorderlessFullscreen(hwnd, isFullscreen, prevPlacement);

        officers.Update(dt, elapsed, player.FeetPosition(), renderer.Characters());

        if (g_input.IsCursorLocked()) {
            player.Update(dt, g_input, station.colliders, &officers.DynamicColliders());
            if (player.ConsumeFlashlightToggle()) {
                audio.PlayFlashlightClick(player.IsFlashlightOn());
            }
            if (player.ConsumeFootstepTrigger()) {
                audio.PlayFootstep(station.GetSurfaceAt(player.FeetPosition()), player.IsSprinting());
            }
        }

        mission.UpdateCallSkip(dt, g_input.IsDown(VK_ESCAPE), g_input.WasPressed(VK_ESCAPE), player, &audio, &officers);
        mission.Update(dt, player, station, g_input.IsCursorLocked() && g_input.WasPressed('E'), &audio, &officers);
        station.UpdateTransportLights(elapsed);
        dynamic.clear();
        dynamic.insert(dynamic.end(), officers.PropObjects().begin(), officers.PropObjects().end());
        dynamic.insert(dynamic.end(), station.exitObjects.begin(), station.exitObjects.end());
        dynamic.insert(dynamic.end(), station.elevatorObjects.begin(), station.elevatorObjects.end());
        dynamic.insert(dynamic.end(), station.gearObjects.begin(), station.gearObjects.end());
        dynamic.insert(dynamic.end(), station.garageObjects.begin(), station.garageObjects.end());
        dynamic.insert(dynamic.end(), station.transportObjects.begin(), station.transportObjects.end());
        renderer.SetTransportSpeed(mission.TransportSpeed());
        renderer.SetTransportLight(station.TransportLightIndex(), station.TransportLight());
        renderer.SetTransportLight(station.ElevatorLightIndex(), station.ElevatorLight());
        audio.SetWeather(player.FeetPosition().y < -1.0f && player.FeetPosition().z > be::mission::kGarageGateZ - 3.0f, mission.TransportSpeed());
        be::HudFrame hud = mission.Hud();

        std::string room = station.GetRoomName(player.FeetPosition());
        float aspect = static_cast<float>(d3d.WindowWidth()) / static_cast<float>(d3d.WindowHeight());
        // Normal comfortable first-person perspective (68 deg vertical FOV)
        DirectX::XMMATRIX proj = DirectX::XMMatrixPerspectiveFovLH(
            DirectX::XMConvertToRadians(68.0f), aspect, 0.08f, 65.0f
        );

        renderer.RenderFrame(player.ViewMatrix(), proj, player.EyePosition(), elapsed,
                             player.GetFlashlightState(), &dynamic, &officers.SkinnedCommands(), &hud);
        d3d.Present(true);

        titleAccum += dt;
        if (titleAccum >= 0.35f) {
            titleAccum = 0.0f;
            std::wstring wroom(room.begin(), room.end());
            wchar_t title[256]{};
            swprintf_s(title, L"BLACK ENTRY | %s | Flash[F]: %s | %ux%u | %.0f FPS (%.1f ms) | %s",
                       wroom.c_str(), player.IsFlashlightOn() ? L"ON" : L"OFF",
                       d3d.InternalWidth(), d3d.InternalHeight(),
                       timer.SmoothedFPS(), timer.SmoothedMs(),
                       g_input.IsCursorLocked() ? L"ESC: Unlock" : L"Click: Capture");
            SetWindowTextW(hwnd, title);
        }
    }

    g_mission = nullptr;
    audio.Shutdown();
    renderer.Shutdown();
    d3d.Shutdown();
    return 0;
}
