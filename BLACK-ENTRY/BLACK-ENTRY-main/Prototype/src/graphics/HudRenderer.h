#pragma once
#include "core/Math.h"
#include "graphics/D3DContext.h"
#include <array>
#include <string>
#include <vector>

namespace be {

struct HudFrame {
    const char* title = "MISSION 01  /  THE CALL";
    const char* objective = "Go to your personal office";
    const char* detail = "East corridor: sit in your desk chair.";
    const char* status = "OBJECTIVE 01";
    const char* prompt = nullptr;
    const char* speaker = nullptr;
    const char* subtitle = nullptr;
    bool ringing = false;
    bool caller = false;
    bool showGoal = false;
    bool showWorldMarker = false;
    bool hasGear = false;
    bool elevatorRide = false;
    bool shutterOpen = false;
    bool transportMoving = false;
    bool truckSeated = false;
    bool skipAvailable = false;
    float skipProgress = 0.0f;
    float transportSpeed = 0.0f;
    int swatBoarded = 0;
    int elevatorSeconds = 0;
    float elevatorProgress = 0.0f;
    Vec3 playerPos{};
    Vec3 playerEye{};
    float playerYaw = 0.0f;
    float playerPitch = 0.0f;
    Vec3 target{};
    Vec3 waypoint{};
    float distance = 0.0f;
};

class HudRenderer {
public:
    bool Init(D3DContext* ctx);
    void Shutdown();
    void Draw(const HudFrame& frame);

private:
    struct Glyph { float x = 0, y = 0, w = 0, h = 0, advance = 0; };
    struct Vertex { float x, y, u, v, r, g, b, a; };
    struct Color { float r, g, b, a; };
    bool CreateFontAtlas();
    bool CreatePipeline();
    void Quad(float x, float y, float w, float h, float u0, float v0, float u1, float v1, Color color);
    void Rect(float x, float y, float w, float h, Color color);
    void Triangle(Vec2 a, Vec2 b, Vec2 c, Color color);
    void Line(Vec2 a, Vec2 b, float width, Color color, float dash = 0.0f, float gap = 0.0f);
    void Diamond(Vec2 p, float radius, Color color, float outline = 0.0f);
    void DrawWorldMarker(float scale, const HudFrame& hud, float w, float h);
    void Text(const char* text, float x, float y, float scale, Color color, float maxWidth = 0.0f, bool center = false);
    float TextWidth(const char* text, float scale) const;
    std::vector<std::string> Wrap(const char* text, float scale, float maxWidth) const;

    D3DContext* m_ctx = nullptr;
    ComPtr<ID3D11VertexShader> m_vs;
    ComPtr<ID3D11PixelShader> m_ps;
    ComPtr<ID3D11InputLayout> m_layout;
    ComPtr<ID3D11Buffer> m_vertices;
    ComPtr<ID3D11Buffer> m_screen;
    ComPtr<ID3D11ShaderResourceView> m_font;
    std::array<Glyph, 128> m_glyphs{};
    std::vector<Vertex> m_draw;
};

} // namespace be
