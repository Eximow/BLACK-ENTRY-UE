#include "graphics/HudRenderer.h"
#include <d3dcompiler.h>
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

namespace be {
namespace {
constexpr int kAtlasW = 1024, kAtlasH = 512, kCellW = 48, kCellH = 48, kColumns = 16;
constexpr int kMaxVertices = 12000;
const char* kHudShader = R"(
cbuffer ScreenCB : register(b0) { float2 screen; float2 pad; };
Texture2D atlas : register(t0);
SamplerState samp : register(s0);
struct VIn { float2 pos : POSITION; float2 uv : TEXCOORD0; float4 col : COLOR0; };
struct VOut { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; float4 col : COLOR0; };
VOut VS(VIn v) { VOut o; o.pos = float4(v.pos.x / screen.x * 2.0 - 1.0, 1.0 - v.pos.y / screen.y * 2.0, 0.0, 1.0); o.uv = v.uv; o.col = v.col; return o; }
float4 PS(VOut v) : SV_TARGET { float a = atlas.Sample(samp, v.uv).a; return float4(v.col.rgb, v.col.a * a); }
)";

bool Compile(ID3D11Device* device, const char* entry, const char* target, ComPtr<ID3DBlob>& blob) {
    ComPtr<ID3DBlob> error;
    HRESULT hr = D3DCompile(kHudShader, strlen(kHudShader), nullptr, nullptr, nullptr, entry, target,
                            D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &error);
    if (FAILED(hr)) {
        std::ofstream log("hud_shader_error.log", std::ios::app);
        if (error) log << static_cast<const char*>(error->GetBufferPointer());
        return false;
    }
    return true;
}
} // namespace

bool HudRenderer::Init(D3DContext* ctx) {
    m_ctx = ctx;
    m_draw.reserve(4096);
    return CreateFontAtlas() && CreatePipeline();
}

bool HudRenderer::CreateFontAtlas() {
    std::vector<uint8_t> pixels(kAtlasW * kAtlasH * 4, 0);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = kAtlasW;
    bmi.bmiHeader.biHeight = -kAtlasH;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap) { DeleteDC(dc); ReleaseDC(nullptr, screen); return false; }
    HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
    HFONT font = CreateFontW(-32, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                             DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    HGDIOBJ oldFont = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    SetTextAlign(dc, TA_LEFT | TA_TOP);
    for (int c = 32; c < 127; ++c) {
        int idx = c - 32;
        int x = (idx % kColumns) * kCellW;
        int y = (idx / kColumns) * kCellH;
        char ch = static_cast<char>(c);
        SIZE size{};
        GetTextExtentPoint32A(dc, &ch, 1, &size);
        if (c != 32) TextOutA(dc, x + 1, y + 1, &ch, 1);
        int width = std::max(1, static_cast<int>(size.cx));
        m_glyphs[c] = {static_cast<float>(x) / kAtlasW, static_cast<float>(y) / kAtlasH,
                       static_cast<float>(width + 2) / kAtlasW, 42.0f / kAtlasH, static_cast<float>(width)};
    }
    GdiFlush();
    const uint8_t* bgra = static_cast<const uint8_t*>(bits);
    for (int i = 0; i < kAtlasW * kAtlasH; ++i) {
        pixels[i * 4 + 0] = 255;
        pixels[i * 4 + 1] = 255;
        pixels[i * 4 + 2] = 255;
        pixels[i * 4 + 3] = bgra[i * 4 + 2];
    }
    pixels[(kAtlasH - 1) * kAtlasW * 4 + (kAtlasW - 1) * 4 + 3] = 255;
    SelectObject(dc, oldFont); DeleteObject(font);
    SelectObject(dc, oldBitmap); DeleteObject(bitmap);
    DeleteDC(dc); ReleaseDC(nullptr, screen);

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = kAtlasW; desc.Height = kAtlasH; desc.MipLevels = 1; desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE; desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data{pixels.data(), kAtlasW * 4, 0};
    ComPtr<ID3D11Texture2D> tex;
    if (FAILED(m_ctx->Device()->CreateTexture2D(&desc, &data, &tex))) return false;
    return SUCCEEDED(m_ctx->Device()->CreateShaderResourceView(tex.Get(), nullptr, &m_font));
}

bool HudRenderer::CreatePipeline() {
    ComPtr<ID3DBlob> vs, ps;
    if (!Compile(m_ctx->Device(), "VS", "vs_5_0", vs) || !Compile(m_ctx->Device(), "PS", "ps_5_0", ps)) return false;
    if (FAILED(m_ctx->Device()->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &m_vs))) return false;
    if (FAILED(m_ctx->Device()->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &m_ps))) return false;
    D3D11_INPUT_ELEMENT_DESC layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0}
    };
    if (FAILED(m_ctx->Device()->CreateInputLayout(layout, _countof(layout), vs->GetBufferPointer(), vs->GetBufferSize(), &m_layout))) return false;
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = kMaxVertices * sizeof(Vertex); desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_VERTEX_BUFFER; desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(m_ctx->Device()->CreateBuffer(&desc, nullptr, &m_vertices))) return false;
    desc.ByteWidth = 16; desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    return SUCCEEDED(m_ctx->Device()->CreateBuffer(&desc, nullptr, &m_screen));
}

void HudRenderer::Shutdown() {
    m_font.Reset(); m_screen.Reset(); m_vertices.Reset(); m_layout.Reset(); m_ps.Reset(); m_vs.Reset();
}

void HudRenderer::Quad(float x, float y, float w, float h, float u0, float v0, float u1, float v1, Color c) {
    if (m_draw.size() + 6 > kMaxVertices) return;
    m_draw.push_back({x, y, u0, v0, c.r, c.g, c.b, c.a});
    m_draw.push_back({x + w, y, u1, v0, c.r, c.g, c.b, c.a});
    m_draw.push_back({x, y + h, u0, v1, c.r, c.g, c.b, c.a});
    m_draw.push_back({x, y + h, u0, v1, c.r, c.g, c.b, c.a});
    m_draw.push_back({x + w, y, u1, v0, c.r, c.g, c.b, c.a});
    m_draw.push_back({x + w, y + h, u1, v1, c.r, c.g, c.b, c.a});
}

void HudRenderer::Rect(float x, float y, float w, float h, Color c) {
    constexpr float u = (kAtlasW - 0.5f) / kAtlasW, v = (kAtlasH - 0.5f) / kAtlasH;
    Quad(x, y, w, h, u, v, u, v, c);
}

void HudRenderer::Triangle(Vec2 a, Vec2 b, Vec2 c, Color color) {
    if (m_draw.size() + 3 > kMaxVertices) return;
    constexpr float u = (kAtlasW - 0.5f) / kAtlasW, v = (kAtlasH - 0.5f) / kAtlasH;
    m_draw.push_back({a.x, a.y, u, v, color.r, color.g, color.b, color.a});
    m_draw.push_back({b.x, b.y, u, v, color.r, color.g, color.b, color.a});
    m_draw.push_back({c.x, c.y, u, v, color.r, color.g, color.b, color.a});
}

void HudRenderer::Line(Vec2 a, Vec2 b, float width, Color color, float dash, float gap) {
    float dx = b.x - a.x, dy = b.y - a.y, length = std::sqrt(dx * dx + dy * dy);
    if (length < 0.01f) return;
    Vec2 dir{dx / length, dy / length}, normal{-dir.y * width * 0.5f, dir.x * width * 0.5f};
    auto segment = [&](float from, float to) {
        Vec2 p{a.x + dir.x * from, a.y + dir.y * from}, q{a.x + dir.x * to, a.y + dir.y * to};
        Vec2 p0{p.x + normal.x, p.y + normal.y}, p1{p.x - normal.x, p.y - normal.y};
        Vec2 q0{q.x + normal.x, q.y + normal.y}, q1{q.x - normal.x, q.y - normal.y};
        Triangle(p0, q0, p1, color); Triangle(p1, q0, q1, color);
    };
    if (dash <= 0.0f || gap <= 0.0f) { segment(0.0f, length); return; }
    for (float offset = 0.0f; offset < length; offset += dash + gap) segment(offset, std::min(length, offset + dash));
}

void HudRenderer::Diamond(Vec2 p, float radius, Color color, float outline) {
    if (outline > 0.0f) Diamond(p, radius + outline, {0.025f, 0.035f, 0.045f, 0.98f});
    Vec2 top{p.x, p.y - radius}, right{p.x + radius, p.y}, bottom{p.x, p.y + radius}, left{p.x - radius, p.y};
    Triangle(top, right, bottom, color); Triangle(top, bottom, left, color);
}

float HudRenderer::TextWidth(const char* text, float scale) const {
    if (!text) return 0.0f;
    float width = 0.0f;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(text); *p; ++p) {
        int c = *p < 128 ? *p : '?';
        width += (c >= 32 ? m_glyphs[c].advance : 0.0f) * scale;
    }
    return width;
}

std::vector<std::string> HudRenderer::Wrap(const char* text, float scale, float maxWidth) const {
    std::vector<std::string> lines;
    if (!text || !*text) return lines;
    std::istringstream in(text);
    std::string word, line;
    while (in >> word) {
        std::string next = line.empty() ? word : line + " " + word;
        if (!line.empty() && TextWidth(next.c_str(), scale) > maxWidth) { lines.push_back(line); line = word; }
        else line = next;
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

void HudRenderer::Text(const char* text, float x, float y, float scale, Color color, float maxWidth, bool center) {
    if (!text) return;
    auto lines = maxWidth > 0.0f ? Wrap(text, scale, maxWidth) : std::vector<std::string>{text};
    for (size_t line = 0; line < lines.size(); ++line) {
        const std::string& value = lines[line];
        float px = center ? x - TextWidth(value.c_str(), scale) * 0.5f : x;
        for (unsigned char c : value) {
            if (c < 32 || c >= 127) c = '?';
            const Glyph& g = m_glyphs[c];
            if (c != ' ') Quad(px, y + line * 32.0f * scale, g.w * kAtlasW * scale, g.h * kAtlasH * scale,
                               g.x, g.y, g.x + g.w, g.y + g.h, color);
            px += g.advance * scale;
        }
    }
}

void HudRenderer::DrawWorldMarker(float s, const HudFrame& hud, float w, float h) {
    if (!hud.showWorldMarker) return;
    const Color yellow{1.0f, 0.91f, 0.10f, 1.0f};
    Vec3 d = hud.waypoint - hud.playerEye;
    float sy = std::sin(hud.playerYaw), cy = std::cos(hud.playerYaw);
    float sp = std::sin(hud.playerPitch), cp = std::cos(hud.playerPitch);
    float forward = sy * d.x + cy * d.z, right = cy * d.x - sy * d.z;
    float depth = cp * forward + sp * d.y, vertical = -sp * forward + cp * d.y;
    float focal = h / (2.0f * std::tan(XMConvertToRadians(34.0f)));
    float centerX = w * 0.5f, centerY = h * 0.5f;
    float margin = 32.0f * s;
    float x = centerX, y = centerY;
    float horizontal = right, verticalScreen = -vertical;
    if (depth > 0.15f) {
        x += right * focal / depth; y -= vertical * focal / depth;
        if (x >= margin && x <= w - margin && y >= margin && y <= h - margin) {
            // Keep the objective diamond clear of a centered interaction prompt.
            if (hud.prompt && std::abs(x - centerX) < 180.0f * s && y > h * 0.53f && y < h * 0.72f) y = h * 0.48f;
            Diamond({x, y}, 7.5f * s, yellow, 2.0f * s);
            return;
        }
    }
    if (depth <= 0.15f) {
        horizontal = right;
        verticalScreen = forward < 0.0f ? std::max(0.35f, -forward) * 0.75f : -vertical;
        if (std::abs(horizontal) < 0.05f && std::abs(verticalScreen) < 0.05f) verticalScreen = 1.0f;
    }
    if (std::abs(horizontal) < 0.0001f && std::abs(verticalScreen) < 0.0001f) return;
    float scale = std::min((centerX - margin) / std::max(std::abs(horizontal), 0.0001f),
                           (centerY - margin) / std::max(std::abs(verticalScreen), 0.0001f));
    x = centerX + horizontal * scale; y = centerY + verticalScreen * scale;
    x = Clamp(x, margin, w - margin); y = Clamp(y, margin, h - margin);
    if (y < 154.0f * s && x > w - 388.0f * s) x = w - 398.0f * s;
    Diamond({x, y}, 7.0f * s, yellow, 2.0f * s);
    float length = std::sqrt(horizontal * horizontal + verticalScreen * verticalScreen);
    Vec2 dir{horizontal / length, verticalScreen / length};
    Vec2 a{x - dir.x * 15.0f * s, y - dir.y * 15.0f * s};
    Vec2 b{a.x - dir.x * 8.0f * s - dir.y * 4.0f * s, a.y - dir.y * 8.0f * s + dir.x * 4.0f * s};
    Vec2 c{a.x - dir.x * 8.0f * s + dir.y * 4.0f * s, a.y - dir.y * 8.0f * s - dir.x * 4.0f * s};
    Line(a, b, 2.0f * s, yellow); Line(a, c, 2.0f * s, yellow);
}

void HudRenderer::Draw(const HudFrame& frame) {
    if (!m_ctx || !m_font || !m_vertices) return;
    m_draw.clear();
    float w = static_cast<float>(m_ctx->WindowWidth()), h = static_cast<float>(m_ctx->WindowHeight());
    float s = std::clamp(std::min(w / 1280.0f, h / 720.0f), 0.70f, 1.50f);
    const Color panel{0.025f, 0.045f, 0.065f, 0.84f}, border{0.20f, 0.30f, 0.35f, 0.78f};
    const Color amber{0.96f, 0.70f, 0.29f, 1.0f}, cyan{0.62f, 0.86f, 0.92f, 1.0f};
    const Color white{0.93f, 0.96f, 0.96f, 1.0f}, muted{0.63f, 0.72f, 0.76f, 1.0f};

    DrawWorldMarker(s, frame, w, h);
    float panelW = 360.0f * s, panelH = 126.0f * s, margin = 28.0f * s;
    float px = w - margin - panelW, py = margin;
    Rect(px, py, panelW, panelH, panel);
    Rect(px, py, 3.0f * s, panelH, frame.ringing ? amber : cyan);
    Rect(px, py + panelH - 1.0f * s, panelW, 1.0f * s, border);
    Text(frame.title ? frame.title : "MISSION 01  /  THE CALL", px + 18.0f * s, py + 11.0f * s, 0.48f * s, amber);
    Text(frame.status ? frame.status : "OBJECTIVE 01", px + 18.0f * s, py + 34.0f * s, 0.44f * s, muted);
    Text(frame.objective, px + 18.0f * s, py + 54.0f * s, 0.63f * s, white, panelW - 34.0f * s);
    Text(frame.detail, px + 18.0f * s, py + 91.0f * s, 0.52f * s, muted, panelW - 34.0f * s);
    if (frame.hasGear) Text("ARMOR + RIFLE EQUIPPED", px + 18.0f * s, py + panelH + 9.0f * s, 0.43f * s, cyan);

    if (frame.elevatorRide) {
        float bw = 360.0f * s, bh = 86.0f * s, bx = (w - bw) * 0.5f, by = h - 132.0f * s;
        Rect(bx, by, bw, bh, panel); Rect(bx, by, bw, 2.0f * s, amber);
        Text("ELEVATOR  /  DESCENDING", bx + 15.0f * s, by + 8.0f * s, 0.48f * s, white);
        Text("G  >  B1", bx + 15.0f * s, by + 34.0f * s, 0.65f * s, amber);
        const char* transit = "IN TRANSIT";
        Text(transit, bx + bw - 15.0f * s - TextWidth(transit, 0.48f * s), by + 38.0f * s, 0.48f * s, white);
        Rect(bx + 15.0f * s, by + 66.0f * s, bw - 30.0f * s, 5.0f * s, border);
        Rect(bx + 15.0f * s, by + 66.0f * s, (bw - 30.0f * s) * Clamp(frame.elevatorProgress, 0.0f, 1.0f), 5.0f * s, amber);
    }
    if (frame.transportMoving) {
        const char* drive = "NIGHT  /  RAIN  /  SWAT TRANSPORT";
        float tw = TextWidth(drive, 0.48f * s);
        Text(drive, (w - tw) * 0.5f, h - 126.0f * s, 0.48f * s, cyan);
    }
    if (frame.swatBoarded > 0) {
        char count[32]; std::snprintf(count, sizeof(count), "SWAT ABOARD  %02d / 12", frame.swatBoarded);
        float tw = TextWidth(count, 0.60f * s);
        Rect((w - tw) * 0.5f - 15.0f * s, h - 88.0f * s, tw + 30.0f * s, 42.0f * s, panel);
        Text(count, (w - tw) * 0.5f, h - 78.0f * s, 0.60f * s, cyan);
    }

    if (frame.prompt) {
        float key = 34.0f * s, gap = 12.0f * s;
        float textW = TextWidth(frame.prompt, 0.57f * s);
        float pw = key + gap + textW + 30.0f * s, ph = 48.0f * s;
        float x = (w - pw) * 0.5f, y = h * 0.61f;
        Rect(x, y, pw, ph, panel);
        Rect(x, y, pw, 1.0f * s, border);
        Rect(x + 8.0f * s, y + 7.0f * s, key, key, amber);
        Text("E", x + 8.0f * s + key * 0.5f, y + 8.0f * s, 0.62f * s, Color{0.06f, 0.08f, 0.10f, 1.0f}, 0.0f, true);
        Text(frame.prompt, x + key + gap + 8.0f * s, y + 10.0f * s, 0.57f * s, white);
    }

    if (frame.skipAvailable) {
        const char* hint = "HOLD ESC TO SKIP CONVERSATION";
        float tw = TextWidth(hint, 0.48f * s), bw = tw + 30.0f * s;
        float bx = (w - bw) * 0.5f, by = h - 39.0f * s;
        Rect(bx, by, bw, 25.0f * s, panel);
        Text(hint, (w - tw) * 0.5f, by + 3.0f * s, 0.48f * s, frame.skipProgress > 0.0f ? amber : muted);
        Rect(bx, by + 23.0f * s, bw, 2.0f * s, border);
        if (frame.skipProgress > 0.0f) Rect(bx, by + 23.0f * s, bw * Clamp(frame.skipProgress, 0.0f, 1.0f), 2.0f * s, amber);
    }

    if (frame.subtitle && frame.speaker) {
        auto lines = Wrap(frame.subtitle, 0.62f * s, 760.0f * s);
        if (lines.size() > 3) lines.resize(3);
        float lineH = 29.0f * s, ph = (48.0f + static_cast<float>(lines.size()) * 29.0f) * s;
        float pw = 860.0f * s, x = (w - pw) * 0.5f, y = h - 42.0f * s - ph;
        Color speaker = frame.caller ? amber : cyan;
        Rect(x, y, pw, ph, Color{0.015f, 0.025f, 0.035f, 0.88f});
        Rect(x, y, 3.0f * s, ph, speaker);
        Text(frame.speaker, x + 18.0f * s, y + 8.0f * s, 0.48f * s, speaker);
        for (size_t i = 0; i < lines.size(); ++i) Text(lines[i].c_str(), w * 0.5f, y + 32.0f * s + i * lineH, 0.62f * s, white, 0.0f, true);
    }

    if (m_draw.empty()) return;
    ID3D11DeviceContext* dc = m_ctx->Context();
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(dc->Map(m_vertices.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
    memcpy(mapped.pData, m_draw.data(), m_draw.size() * sizeof(Vertex)); dc->Unmap(m_vertices.Get(), 0);
    if (SUCCEEDED(dc->Map(m_screen.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        float* screen = static_cast<float*>(mapped.pData); screen[0] = w; screen[1] = h; screen[2] = 0; screen[3] = 0;
        dc->Unmap(m_screen.Get(), 0);
    }
    D3D11_VIEWPORT vp{0, 0, w, h, 0, 1}; dc->RSSetViewports(1, &vp);
    ID3D11RenderTargetView* bb = m_ctx->BackbufferRTV(); dc->OMSetRenderTargets(1, &bb, nullptr);
    dc->RSSetState(m_ctx->CullNoneRS()); dc->OMSetDepthStencilState(m_ctx->DepthDisabledDSS(), 0);
    dc->OMSetBlendState(m_ctx->BlendAlphaBS(), nullptr, 0xFFFFFFFF);
    dc->IASetInputLayout(m_layout.Get()); dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    UINT stride = sizeof(Vertex), offset = 0; ID3D11Buffer* vb = m_vertices.Get(); dc->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    dc->VSSetShader(m_vs.Get(), nullptr, 0); dc->PSSetShader(m_ps.Get(), nullptr, 0);
    ID3D11Buffer* cb = m_screen.Get(); dc->VSSetConstantBuffers(0, 1, &cb);
    ID3D11ShaderResourceView* srv = m_font.Get(); dc->PSSetShaderResources(0, 1, &srv);
    ID3D11SamplerState* samp = m_ctx->SamplerClampLinear(); dc->PSSetSamplers(0, 1, &samp);
    dc->Draw(static_cast<UINT>(m_draw.size()), 0);
    srv = nullptr; dc->PSSetShaderResources(0, 1, &srv);
}

} // namespace be
