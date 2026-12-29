#include "core/Input.h"

namespace be {

void Input::Init(HWND hwnd) {
    m_hwnd = hwnd;
    RAWINPUTDEVICE rid{};
    rid.usUsagePage = 0x01; // Generic Desktop Controls
    rid.usUsage = 0x02;     // Mouse
    rid.dwFlags = 0;
    rid.hwndTarget = hwnd;
    RegisterRawInputDevices(&rid, 1, sizeof(rid));
}

void Input::BeginFrame() {
    m_prevDown = m_down;
    for (int vk = 0; vk < 256; ++vk) {
        m_down[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
    }
    m_mouseDX = m_accumDX;
    m_mouseDY = m_accumDY;
    m_accumDX = 0.0f;
    m_accumDY = 0.0f;

    if (m_cursorLocked && m_hwnd && GetForegroundWindow() == m_hwnd) {
        RECT r{};
        GetClientRect(m_hwnd, &r);
        POINT center{(r.right - r.left) / 2, (r.bottom - r.top) / 2};
        ClientToScreen(m_hwnd, &center);
        SetCursorPos(center.x, center.y);
    }
}

void Input::ProcessMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_INPUT && m_cursorLocked) {
        UINT dwSize = 0;
        GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, nullptr, &dwSize, sizeof(RAWINPUTHEADER));
        if (dwSize > 0 && dwSize <= 256) {
            BYTE buffer[256]{};
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, buffer, &dwSize, sizeof(RAWINPUTHEADER)) == dwSize) {
                const RAWINPUT* raw = reinterpret_cast<const RAWINPUT*>(buffer);
                if (raw->header.dwType == RIM_TYPEMOUSE) {
                    m_accumDX += static_cast<float>(raw->data.mouse.lLastX);
                    m_accumDY += static_cast<float>(raw->data.mouse.lLastY);
                }
            }
        }
    } else if (msg == WM_KILLFOCUS) {
        SetCursorLocked(false);
        m_down.fill(false);
    }
}

bool Input::IsDown(int vk) const {
    if (vk < 0 || vk >= 256) return false;
    return m_down[vk];
}

bool Input::WasPressed(int vk) const {
    if (vk < 0 || vk >= 256) return false;
    return m_down[vk] && !m_prevDown[vk];
}

void Input::SetCursorLocked(bool locked) {
    if (m_cursorLocked == locked) return;
    m_cursorLocked = locked;
    if (locked && m_hwnd) {
        RECT r{};
        GetClientRect(m_hwnd, &r);
        POINT tl{r.left, r.top};
        POINT br{r.right, r.bottom};
        ClientToScreen(m_hwnd, &tl);
        ClientToScreen(m_hwnd, &br);
        RECT clip{tl.x, tl.y, br.x, br.y};
        ClipCursor(&clip);
        while (ShowCursor(FALSE) >= 0) {}
    } else {
        ClipCursor(nullptr);
        while (ShowCursor(TRUE) < 0) {}
    }
    m_accumDX = 0.0f;
    m_accumDY = 0.0f;
}

} // namespace be
