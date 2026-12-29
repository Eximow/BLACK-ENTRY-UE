#pragma once
#include <windows.h>
#include <array>

namespace be {

class Input {
public:
    void Init(HWND hwnd);
    void BeginFrame();
    void ProcessMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    bool IsDown(int vk) const;
    bool WasPressed(int vk) const;

    float MouseDeltaX() const { return m_mouseDX; }
    float MouseDeltaY() const { return m_mouseDY; }

    void SetCursorLocked(bool locked);
    bool IsCursorLocked() const { return m_cursorLocked; }

private:
    HWND m_hwnd = nullptr;
    std::array<bool, 256> m_down{};
    std::array<bool, 256> m_prevDown{};
    float m_accumDX = 0.0f;
    float m_accumDY = 0.0f;
    float m_mouseDX = 0.0f;
    float m_mouseDY = 0.0f;
    bool m_cursorLocked = false;
};

} // namespace be
