#pragma once
#include <windows.h>

namespace be {

class Timer {
public:
    Timer() {
        LARGE_INTEGER freq{};
        QueryPerformanceFrequency(&freq);
        m_invFreq = 1.0 / static_cast<double>(freq.QuadPart);
        QueryPerformanceCounter(&m_prev);
        m_start = m_prev;
    }

    float Tick() {
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        double dt = static_cast<double>(now.QuadPart - m_prev.QuadPart) * m_invFreq;
        m_prev = now;
        if (dt > 0.1) dt = 0.1;
        if (dt < 0.0) dt = 0.0;
        m_elapsed = static_cast<double>(now.QuadPart - m_start.QuadPart) * m_invFreq;

        m_smoothDt = m_smoothDt * 0.92 + dt * 0.08;
        return static_cast<float>(dt);
    }

    double Elapsed() const { return m_elapsed; }
    float SmoothedMs() const { return static_cast<float>(m_smoothDt * 1000.0); }
    float SmoothedFPS() const { return m_smoothDt > 1e-6 ? static_cast<float>(1.0 / m_smoothDt) : 0.0f; }

private:
    double m_invFreq = 0.0;
    LARGE_INTEGER m_prev{};
    LARGE_INTEGER m_start{};
    double m_elapsed = 0.0;
    double m_smoothDt = 1.0 / 60.0;
};

} // namespace be
