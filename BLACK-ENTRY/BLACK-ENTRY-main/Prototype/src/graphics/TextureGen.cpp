#include "graphics/TextureGen.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace be {

namespace {

constexpr int kTexSize = 256;

inline float Clamp01(float v) { return std::max(0.0f, std::min(1.0f, v)); }
inline uint8_t ToU8(float v) { return static_cast<uint8_t>(Clamp01(v) * 255.0f + 0.5f); }

uint32_t HashU32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352d;
    x ^= x >> 15;
    x *= 0x846ca68b;
    x ^= x >> 16;
    return x;
}

float Hash2D(int ix, int iy, uint32_t seed) {
    uint32_t h = HashU32(static_cast<uint32_t>(ix) * 374761393u +
                         static_cast<uint32_t>(iy) * 668265263u + seed * 1442695041u);
    return static_cast<float>(h & 0xFFFFFF) / static_cast<float>(0x1000000);
}

float TileableNoise(float u, float v, int period, uint32_t seed) {
    float fx = u * period;
    float fy = v * period;
    int x0 = static_cast<int>(std::floor(fx));
    int y0 = static_cast<int>(std::floor(fy));
    float tx = fx - x0;
    float ty = fy - y0;
    tx = tx * tx * (3.0f - 2.0f * tx);
    ty = ty * ty * (3.0f - 2.0f * ty);

    int ix0 = ((x0 % period) + period) % period;
    int iy0 = ((y0 % period) + period) % period;
    int ix1 = (ix0 + 1) % period;
    int iy1 = (iy0 + 1) % period;

    float a = Hash2D(ix0, iy0, seed);
    float b = Hash2D(ix1, iy0, seed);
    float c = Hash2D(ix0, iy1, seed);
    float d = Hash2D(ix1, iy1, seed);
    return (a * (1 - tx) + b * tx) * (1 - ty) + (c * (1 - tx) + d * tx) * ty;
}

float FBM(float u, float v, int basePeriod, int octaves, uint32_t seed) {
    float sum = 0.0f;
    float amp = 0.5f;
    float norm = 0.0f;
    int p = basePeriod;
    for (int i = 0; i < octaves; ++i) {
        sum += TileableNoise(u, v, p, seed + i * 97u) * amp;
        norm += amp;
        amp *= 0.5f;
        p *= 2;
    }
    return sum / norm;
}

struct ImageRGBA {
    int w = kTexSize;
    int h = kTexSize;
    std::vector<uint8_t> pixels;

    ImageRGBA() : pixels(kTexSize * kTexSize * 4, 255) {}

    void Set(int x, int y, float r, float g, float b, float a = 1.0f) {
        int idx = (y * w + x) * 4;
        pixels[idx + 0] = ToU8(r);
        pixels[idx + 1] = ToU8(g);
        pixels[idx + 2] = ToU8(b);
        pixels[idx + 3] = ToU8(a);
    }

    void Get(int x, int y, float& r, float& g, float& b, float& a) const {
        x = (x % w + w) % w;
        y = (y % h + h) % h;
        int idx = (y * w + x) * 4;
        r = pixels[idx + 0] / 255.0f;
        g = pixels[idx + 1] / 255.0f;
        b = pixels[idx + 2] / 255.0f;
        a = pixels[idx + 3] / 255.0f;
    }
};

void BuildNormalFromHeight(const std::vector<float>& height, ImageRGBA& outNormal, float strength) {
    for (int y = 0; y < kTexSize; ++y) {
        for (int x = 0; x < kTexSize; ++x) {
            int xm = (x - 1 + kTexSize) % kTexSize;
            int xp = (x + 1) % kTexSize;
            int ym = (y - 1 + kTexSize) % kTexSize;
            int yp = (y + 1) % kTexSize;
            float dx = (height[y * kTexSize + xp] - height[y * kTexSize + xm]) * strength;
            float dy = (height[yp * kTexSize + x] - height[ym * kTexSize + x]) * strength;
            float nx = -dx;
            float ny = -dy;
            float nz = 1.0f;
            float inv = 1.0f / std::sqrt(nx * nx + ny * ny + nz * nz);
            outNormal.Set(x, y, nx * inv * 0.5f + 0.5f, ny * inv * 0.5f + 0.5f, nz * inv * 0.5f + 0.5f, 1.0f);
        }
    }
}

// Subtle retro-PC texture compression/quantization (mild 5-6-5 color feel + tiny block grain)
void ApplyRetroTextureCharacter(ImageRGBA& albedo, float strength = 0.45f) {
    for (int y = 0; y < kTexSize; ++y) {
        for (int x = 0; x < kTexSize; ++x) {
            int idx = (y * kTexSize + x) * 4;
            float dither = (Hash2D(x, y, 991u) - 0.5f) * 0.015f;
            for (int c = 0; c < 3; ++c) {
                float v = albedo.pixels[idx + c] / 255.0f;
                float q = std::floor((v + dither) * 48.0f + 0.5f) / 48.0f;
                float blended = v * (1.0f - strength) + q * strength;
                albedo.pixels[idx + c] = ToU8(blended);
            }
        }
    }
}

// Helper using Windows GDI to draw crisp signage, monitors, posters, clocks onto a 256x256 texture
template <typename DrawFn>
void RenderGDITexture(ImageRGBA& albedo, DrawFn fn) {
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = kTexSize;
    bmi.bmiHeader.biHeight = -kTexSize; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC screenDC = GetDC(nullptr);
    HDC memDC = CreateCompatibleDC(screenDC);
    HBITMAP bmp = CreateDIBSection(memDC, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ oldBmp = SelectObject(memDC, bmp);

    fn(memDC);

    GdiFlush();
    const uint8_t* bgra = static_cast<const uint8_t*>(bits);
    for (int i = 0; i < kTexSize * kTexSize; ++i) {
        albedo.pixels[i * 4 + 0] = bgra[i * 4 + 2]; // R
        albedo.pixels[i * 4 + 1] = bgra[i * 4 + 1]; // G
        albedo.pixels[i * 4 + 2] = bgra[i * 4 + 0]; // B
        albedo.pixels[i * 4 + 3] = 255;
    }

    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
    ReleaseDC(nullptr, screenDC);
}

void DrawRectGDI(HDC hdc, int x0, int y0, int x1, int y1, COLORREF col) {
    HBRUSH br = CreateSolidBrush(col);
    RECT r{x0, y0, x1, y1};
    FillRect(hdc, &r, br);
    DeleteObject(br);
}

void DrawTextGDI(HDC hdc, int x, int y, const wchar_t* txt, int size, COLORREF col, bool bold = false, const wchar_t* fontName = L"Segoe UI", int width = 0) {
    HFONT font = CreateFontW(size, width, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, fontName);
    HGDIOBJ old = SelectObject(hdc, font);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, col);
    int length = static_cast<int>(wcslen(txt));
    if (x < 0) {
        SIZE extent{};
        if (GetTextExtentPoint32W(hdc, txt, length, &extent)) x = -x - extent.cx / 2;
        else x = -x;
    }
    TextOutW(hdc, x, y, txt, length);
    SelectObject(hdc, old);
    DeleteObject(font);
}

} // namespace

bool TextureLibrary::Init(ID3D11Device* device, ID3D11DeviceContext* ctx) {
    std::vector<ImageRGBA> albedos(TEX_COUNT);
    std::vector<ImageRGBA> normals(TEX_COUNT);
    std::vector<ImageRGBA> arms(TEX_COUNT);
    std::vector<float> hmap(kTexSize * kTexSize, 0.5f);

    // 0: VCT Floor (worn institutional speckled tile)
    {
        for (int y = 0; y < kTexSize; ++y) {
            for (int x = 0; x < kTexSize; ++x) {
                float u = x / float(kTexSize), v = y / float(kTexSize);
                int tx = (x / 128) & 1, ty = (y / 128) & 1;
                float tileTone = ((tx ^ ty) ? 0.03f : -0.02f);
                int gx = x % 128, gy = y % 128;
                bool seam = (gx < 2 || gy < 2);
                float speck = FBM(u, v, 32, 3, 101);
                float dirt = FBM(u, v, 6, 4, 202);
                float scuff = std::pow(Clamp01(FBM(u * 2.0f, v * 0.5f, 8, 3, 303) - 0.62f) * 3.0f, 1.5f);

                float base = 0.44f + tileTone + (speck - 0.5f) * 0.12f - dirt * 0.10f - scuff * 0.16f;
                if (seam) base -= 0.18f;
                albedos[TEX_VCT_FLOOR].Set(x, y, base * 0.96f, base * 0.98f, base * 0.94f);
                hmap[y * kTexSize + x] = seam ? 0.15f : 0.5f + (speck - 0.5f) * 0.1f;
                float rough = seam ? 0.85f : Clamp01(0.24f + dirt * 0.25f + scuff * 0.35f);
                arms[TEX_VCT_FLOOR].Set(x, y, seam ? 0.55f : 0.96f, rough, 0.0f);
            }
        }
        BuildNormalFromHeight(hmap, normals[TEX_VCT_FLOOR], 2.2f);
    }

    // 1: Commercial Carpet Tile
    {
        for (int y = 0; y < kTexSize; ++y) {
            for (int x = 0; x < kTexSize; ++x) {
                float u = x / float(kTexSize), v = y / float(kTexSize);
                float weave = ((x % 4 < 2) ^ (y % 4 < 2)) ? 0.03f : -0.02f;
                float pile = FBM(u, v, 32, 4, 404);
                float wear = FBM(u, v, 4, 3, 405);
                bool seam = (x % 128 == 0 || y % 128 == 0);
                float r = 0.16f + weave + (pile - 0.5f) * 0.08f + wear * 0.03f - (seam ? 0.05f : 0.0f);
                float g = 0.18f + weave + (pile - 0.5f) * 0.08f + wear * 0.03f - (seam ? 0.05f : 0.0f);
                float b = 0.21f + weave + (pile - 0.5f) * 0.08f + wear * 0.02f - (seam ? 0.05f : 0.0f);
                albedos[TEX_CARPET].Set(x, y, r, g, b);
                hmap[y * kTexSize + x] = pile * 0.4f + (seam ? 0.0f : 0.2f);
                arms[TEX_CARPET].Set(x, y, seam ? 0.7f : 0.92f, 0.92f, 0.0f);
            }
        }
        BuildNormalFromHeight(hmap, normals[TEX_CARPET], 3.0f);
    }

    // 2: Restroom Ceramic Tile
    {
        for (int y = 0; y < kTexSize; ++y) {
            for (int x = 0; x < kTexSize; ++x) {
                float u = x / float(kTexSize), v = y / float(kTexSize);
                bool grout = (x % 32 < 2 || y % 32 < 2);
                float grime = FBM(u, v, 8, 4, 501);
                float base = grout ? 0.25f : (0.58f - grime * 0.12f);
                albedos[TEX_CERAMIC_TILE].Set(x, y, base * 0.95f, base * 0.98f, base * 0.97f);
                hmap[y * kTexSize + x] = grout ? 0.1f : 0.8f + (grime - 0.5f) * 0.05f;
                arms[TEX_CERAMIC_TILE].Set(x, y, grout ? 0.65f : 0.98f, grout ? 0.90f : (0.20f + grime * 0.22f), 0.0f);
            }
        }
        BuildNormalFromHeight(hmap, normals[TEX_CERAMIC_TILE], 2.5f);
    }

    // 3: Sealed Concrete
    {
        for (int y = 0; y < kTexSize; ++y) {
            for (int x = 0; x < kTexSize; ++x) {
                float u = x / float(kTexSize), v = y / float(kTexSize);
                float n1 = FBM(u, v, 6, 5, 601);
                float stain = std::pow(Clamp01(FBM(u, v, 4, 3, 602) - 0.55f) * 2.5f, 1.5f);
                bool joint = (x == 128 || y == 128);
                float c = 0.28f + (n1 - 0.5f) * 0.14f - stain * 0.12f - (joint ? 0.12f : 0.0f);
                albedos[TEX_CONCRETE].Set(x, y, c, c * 0.99f, c * 0.96f);
                hmap[y * kTexSize + x] = joint ? 0.1f : n1;
                arms[TEX_CONCRETE].Set(x, y, joint ? 0.6f : 0.93f, Clamp01(0.55f + n1 * 0.25f - stain * 0.15f), 0.0f);
            }
        }
        BuildNormalFromHeight(hmap, normals[TEX_CONCRETE], 2.0f);
    }

    // 4: Institutional Drywall
    {
        for (int y = 0; y < kTexSize; ++y) {
            for (int x = 0; x < kTexSize; ++x) {
                float u = x / float(kTexSize), v = y / float(kTexSize);
                float stipple = FBM(u, v, 24, 3, 701);
                float grime = FBM(u, v, 4, 3, 702);
                float c = 0.58f + (stipple - 0.5f) * 0.04f - (grime - 0.5f) * 0.06f;
                albedos[TEX_DRYWALL].Set(x, y, c * 0.96f, c * 0.96f, c * 0.92f);
                hmap[y * kTexSize + x] = stipple * 0.35f;
                arms[TEX_DRYWALL].Set(x, y, 0.96f, 0.72f + (stipple - 0.5f) * 0.12f, 0.0f);
            }
        }
        BuildNormalFromHeight(hmap, normals[TEX_DRYWALL], 1.2f);
    }

    // 5: Painted Cinderblock (CMU)
    {
        for (int y = 0; y < kTexSize; ++y) {
            for (int x = 0; x < kTexSize; ++x) {
                float u = x / float(kTexSize), v = y / float(kTexSize);
                int row = y / 32;
                int xOff = (row & 1) ? 32 : 0;
                int bx = (x + xOff) % 64;
                int by = y % 32;
                bool mortar = (bx < 3 || by < 3);
                float grain = FBM(u, v, 20, 4, 801);
                float smudge = FBM(u, v, 5, 3, 802);
                float c = (mortar ? 0.36f : 0.48f) + (grain - 0.5f) * 0.09f - (smudge - 0.5f) * 0.08f;
                albedos[TEX_CMU_BLOCK].Set(x, y, c * 0.93f, c * 0.96f, c * 0.91f);
                hmap[y * kTexSize + x] = mortar ? 0.15f : 0.65f + (grain - 0.5f) * 0.25f;
                arms[TEX_CMU_BLOCK].Set(x, y, mortar ? 0.68f : 0.94f, mortar ? 0.88f : 0.65f, 0.0f);
            }
        }
        BuildNormalFromHeight(hmap, normals[TEX_CMU_BLOCK], 3.2f);
    }

    // 6: Acoustic Drop Ceiling Tile
    {
        for (int y = 0; y < kTexSize; ++y) {
            for (int x = 0; x < kTexSize; ++x) {
                float u = x / float(kTexSize), v = y / float(kTexSize);
                bool tbar = (x < 4 || x > 251 || y < 4 || y > 251 || (x > 125 && x < 130));
                float pits = FBM(u, v, 32, 3, 901);
                float soot = FBM(u, v, 4, 2, 902);
                float c = tbar ? 0.62f : (0.68f - (pits > 0.62f ? 0.18f : 0.0f) - soot * 0.08f);
                albedos[TEX_CEILING_TILE].Set(x, y, c * 0.98f, c * 0.98f, c * 0.95f);
                hmap[y * kTexSize + x] = tbar ? 0.9f : (pits > 0.62f ? 0.25f : 0.7f);
                arms[TEX_CEILING_TILE].Set(x, y, tbar ? 0.85f : 0.92f, tbar ? 0.45f : 0.90f, tbar ? 0.4f : 0.0f);
            }
        }
        BuildNormalFromHeight(hmap, normals[TEX_CEILING_TILE], 2.0f);
    }

    // 7: Wood Laminate (Desks, Counter, Doors)
    {
        for (int y = 0; y < kTexSize; ++y) {
            for (int x = 0; x < kTexSize; ++x) {
                float u = x / float(kTexSize), v = y / float(kTexSize);
                float warp = FBM(u, v, 4, 3, 1001);
                float rings = std::sin((v * 24.0f + warp * 5.0f) * 3.14159f) * 0.5f + 0.5f;
                float fine = FBM(u * 4.0f, v * 0.5f, 8, 3, 1002);
                float scratch = (Hash2D(x / 8, y, 1003) > 0.985f) ? 0.12f : 0.0f;
                float r = 0.34f + rings * 0.12f + (fine - 0.5f) * 0.06f + scratch;
                float g = 0.22f + rings * 0.08f + (fine - 0.5f) * 0.04f + scratch;
                float b = 0.14f + rings * 0.05f + (fine - 0.5f) * 0.03f + scratch;
                albedos[TEX_WOOD_LAMINATE].Set(x, y, r, g, b);
                hmap[y * kTexSize + x] = rings * 0.3f + fine * 0.3f - scratch * 0.5f;
                arms[TEX_WOOD_LAMINATE].Set(x, y, 0.95f, Clamp01(0.36f + rings * 0.14f + scratch * 1.5f), 0.0f);
            }
        }
        BuildNormalFromHeight(hmap, normals[TEX_WOOD_LAMINATE], 1.5f);
    }

    // 8: Painted Steel (Cabinets, Frames, Shelves)
    {
        for (int y = 0; y < kTexSize; ++y) {
            for (int x = 0; x < kTexSize; ++x) {
                float u = x / float(kTexSize), v = y / float(kTexSize);
                float n = FBM(u, v, 12, 3, 1101);
                float wear = std::pow(Clamp01(FBM(u, v, 6, 3, 1102) - 0.65f) * 3.0f, 1.5f);
                float c = 0.28f + (n - 0.5f) * 0.05f + wear * 0.14f;
                albedos[TEX_PAINTED_STEEL].Set(x, y, c * 0.95f, c * 0.98f, c);
                hmap[y * kTexSize + x] = n * 0.3f + wear * 0.2f;
                arms[TEX_PAINTED_STEEL].Set(x, y, 0.95f, Clamp01(0.45f - wear * 0.15f), wear * 0.5f + 0.15f);
            }
        }
        BuildNormalFromHeight(hmap, normals[TEX_PAINTED_STEEL], 1.2f);
    }

    // 9: Brushed Stainless Steel
    {
        for (int y = 0; y < kTexSize; ++y) {
            for (int x = 0; x < kTexSize; ++x) {
                float u = x / float(kTexSize), v = y / float(kTexSize);
                float brush = FBM(u * 0.25f, v * 8.0f, 16, 3, 1201);
                float smudge = FBM(u, v, 4, 2, 1202);
                float c = 0.64f + (brush - 0.5f) * 0.14f - smudge * 0.08f;
                albedos[TEX_STAINLESS_STEEL].Set(x, y, c, c, c * 1.02f);
                hmap[y * kTexSize + x] = brush * 0.4f;
                arms[TEX_STAINLESS_STEEL].Set(x, y, 0.98f, Clamp01(0.24f + smudge * 0.20f), 0.90f);
            }
        }
        BuildNormalFromHeight(hmap, normals[TEX_STAINLESS_STEEL], 1.4f);
    }

    // 10: Dark Upholstery Fabric
    {
        for (int y = 0; y < kTexSize; ++y) {
            for (int x = 0; x < kTexSize; ++x) {
                float u = x / float(kTexSize), v = y / float(kTexSize);
                float weave = ((x % 3 == 0) || (y % 3 == 0)) ? -0.025f : 0.02f;
                float n = FBM(u, v, 8, 3, 1301);
                float c = 0.13f + weave + (n - 0.5f) * 0.04f;
                albedos[TEX_DARK_FABRIC].Set(x, y, c * 0.95f, c * 0.98f, c * 1.08f);
                hmap[y * kTexSize + x] = weave * 4.0f + n * 0.3f;
                arms[TEX_DARK_FABRIC].Set(x, y, 0.92f, 0.88f, 0.0f);
            }
        }
        BuildNormalFromHeight(hmap, normals[TEX_DARK_FABRIC], 2.2f);
    }

    // 11: Dark Textured ABS Plastic
    {
        for (int y = 0; y < kTexSize; ++y) {
            for (int x = 0; x < kTexSize; ++x) {
                float u = x / float(kTexSize), v = y / float(kTexSize);
                float n = FBM(u, v, 32, 3, 1401);
                float c = 0.11f + (n - 0.5f) * 0.03f;
                albedos[TEX_PLASTIC_DARK].Set(x, y, c, c, c * 1.02f);
                hmap[y * kTexSize + x] = n * 0.25f;
                arms[TEX_PLASTIC_DARK].Set(x, y, 0.96f, 0.42f + (n - 0.5f) * 0.08f, 0.0f);
            }
        }
        BuildNormalFromHeight(hmap, normals[TEX_PLASTIC_DARK], 1.0f);
    }

    // 12: Paper Documents & Manila Folders
    {
        RenderGDITexture(albedos[TEX_PAPER_DOCS], [](HDC hdc) {
            DrawRectGDI(hdc, 0, 0, 256, 256, RGB(214, 208, 192));
            DrawRectGDI(hdc, 18, 18, 238, 32, RGB(45, 58, 76));
            DrawTextGDI(hdc, 24, 18, L"INCIDENT REPORT - FORM 4B", 13, RGB(230, 230, 225), true);
            for (int y = 46; y < 236; y += 14) {
                int len = 140 + ((y * 37) % 70);
                DrawRectGDI(hdc, 22, y, 22 + len, y + 3, RGB(70, 72, 76));
            }
            // Subtle red stamp
            DrawRectGDI(hdc, 155, 195, 225, 220, RGB(155, 48, 44));
            DrawTextGDI(hdc, 162, 200, L"FILED", 14, RGB(235, 220, 215), true);
        });
        for (int i = 0; i < kTexSize * kTexSize; ++i) {
            normals[TEX_PAPER_DOCS].Set(i % kTexSize, i / kTexSize, 0.5f, 0.5f, 1.0f);
            arms[TEX_PAPER_DOCS].Set(i % kTexSize, i / kTexSize, 0.96f, 0.85f, 0.0f);
        }
    }

    // 13: Cork Bulletin Board with Police Memos
    {
        RenderGDITexture(albedos[TEX_CORKBOARD], [](HDC hdc) {
            DrawRectGDI(hdc, 0, 0, 256, 256, RGB(132, 98, 66));
            // Cork speckles
            for (int i = 0; i < 1400; ++i) {
                int px = (i * 73) % 256;
                int py = (i * 137) % 256;
                SetPixel(hdc, px, py, (i & 1) ? RGB(105, 76, 48) : RGB(152, 118, 82));
            }
            // Pinned sheets
            DrawRectGDI(hdc, 16, 20, 96, 120, RGB(222, 218, 205));
            DrawRectGDI(hdc, 18, 22, 94, 34, RGB(145, 36, 34));
            DrawTextGDI(hdc, 24, 21, L"BOLO NOTICE", 11, RGB(240, 235, 230), true);
            DrawRectGDI(hdc, 26, 42, 84, 88, RGB(90, 95, 102));

            DrawRectGDI(hdc, 112, 16, 236, 105, RGB(228, 224, 210));
            DrawTextGDI(hdc, 118, 22, L"SHIFT ROSTER - NIGHT", 11, RGB(35, 42, 52), true);
            for (int y = 40; y < 95; y += 11) DrawRectGDI(hdc, 118, y, 222, y + 2, RGB(85, 85, 90));

            DrawRectGDI(hdc, 28, 138, 130, 232, RGB(232, 222, 165));
            DrawTextGDI(hdc, 36, 146, L"EVIDENCE LOG", 11, RGB(30, 30, 30), true);
            for (int y = 166; y < 220; y += 10) DrawRectGDI(hdc, 36, y, 118, y + 2, RGB(70, 70, 75));

            DrawRectGDI(hdc, 148, 126, 238, 236, RGB(218, 222, 226));
            DrawTextGDI(hdc, 154, 132, L"PRECINCT MAP", 11, RGB(28, 45, 68), true);
            DrawRectGDI(hdc, 158, 150, 228, 222, RGB(175, 185, 195));
            // Pushpins
            DrawRectGDI(hdc, 54, 18, 60, 24, RGB(200, 40, 40));
            DrawRectGDI(hdc, 170, 14, 176, 20, RGB(40, 90, 200));
            DrawRectGDI(hdc, 76, 136, 82, 142, RGB(200, 170, 30));
            DrawRectGDI(hdc, 190, 124, 196, 130, RGB(200, 40, 40));
        });
        for (int i = 0; i < kTexSize * kTexSize; ++i) {
            normals[TEX_CORKBOARD].Set(i % kTexSize, i / kTexSize, 0.5f, 0.5f, 1.0f);
            arms[TEX_CORKBOARD].Set(i % kTexSize, i / kTexSize, 0.94f, 0.88f, 0.0f);
        }
    }

    // 14: Police CAD / Dispatch Terminal Screen
    {
        RenderGDITexture(albedos[TEX_MONITOR_UI], [](HDC hdc) {
            DrawRectGDI(hdc, 0, 0, 256, 256, RGB(16, 26, 36));
            DrawRectGDI(hdc, 0, 0, 256, 26, RGB(26, 52, 82));
            DrawTextGDI(hdc, 8, 5, L"PD-CAD TERMINAL // UNIT 04", 13, RGB(195, 225, 245), true, L"Consolas");
            DrawRectGDI(hdc, 8, 34, 240, 220, RGB(12, 20, 28));
            DrawTextGDI(hdc, 14, 42, L"22:03  DISPATCH  ACTIVE", 12, RGB(110, 210, 165), false, L"Consolas");
            DrawTextGDI(hdc, 14, 62, L"CASE #4092  INTAKE PENDING", 12, RGB(180, 205, 220), false, L"Consolas");
            DrawTextGDI(hdc, 14, 82, L"INTERVIEW A   STANDBY", 12, RGB(210, 190, 110), false, L"Consolas");
            DrawTextGDI(hdc, 14, 102, L"EVIDENCE BAY  LOCKED", 12, RGB(170, 185, 195), false, L"Consolas");
            DrawRectGDI(hdc, 14, 132, 234, 208, RGB(20, 34, 46));
            DrawTextGDI(hdc, 20, 142, L"NIGHT SHIFT LOG:", 11, RGB(140, 175, 205), true, L"Consolas");
            DrawTextGDI(hdc, 20, 162, L"> 21:40 PATROL IN", 11, RGB(150, 170, 185), false, L"Consolas");
            DrawTextGDI(hdc, 20, 180, L"> 21:55 DESK CHECK OK", 11, RGB(150, 170, 185), false, L"Consolas");
            DrawRectGDI(hdc, 0, 232, 256, 256, RGB(22, 34, 48));
            DrawTextGDI(hdc, 10, 236, L"STATUS: ONLINE", 12, RGB(120, 200, 145), true, L"Consolas");
        });
        for (int i = 0; i < kTexSize * kTexSize; ++i) {
            normals[TEX_MONITOR_UI].Set(i % kTexSize, i / kTexSize, 0.5f, 0.5f, 1.0f);
            arms[TEX_MONITOR_UI].Set(i % kTexSize, i / kTexSize, 1.0f, 0.16f, 0.0f);
        }
    }

    // 15: Police Department Wall Plaque / Signage
    {
        RenderGDITexture(albedos[TEX_SIGN_PRECINCT], [](HDC hdc) {
            DrawRectGDI(hdc, 0, 0, 256, 256, RGB(22, 32, 48));
            DrawRectGDI(hdc, 8, 8, 248, 248, RGB(168, 142, 78));
            DrawRectGDI(hdc, 14, 14, 242, 242, RGB(20, 30, 46));
            DrawTextGDI(hdc, 24, 48, L"BLACKRIDGE", 28, RGB(215, 202, 160), true);
            DrawTextGDI(hdc, 24, 88, L"POLICE DEPT.", 24, RGB(225, 225, 220), true);
            DrawRectGDI(hdc, 24, 128, 232, 132, RGB(168, 142, 78));
            DrawTextGDI(hdc, 24, 148, L"PRECINCT 04 // RECEPTION", 15, RGB(185, 195, 210), true);
            DrawTextGDI(hdc, 24, 178, L"REPORT TO DESK ON ENTRY", 13, RGB(155, 165, 178), false);
        });
        for (int i = 0; i < kTexSize * kTexSize; ++i) {
            normals[TEX_SIGN_PRECINCT].Set(i % kTexSize, i / kTexSize, 0.5f, 0.5f, 1.0f);
            arms[TEX_SIGN_PRECINCT].Set(i % kTexSize, i / kTexSize, 0.98f, 0.32f, 0.35f);
        }
    }

    // 16: Emergency Exit Sign
    {
        RenderGDITexture(albedos[TEX_SIGN_EXIT], [](HDC hdc) {
            DrawRectGDI(hdc, 0, 0, 256, 256, RGB(35, 12, 12));
            DrawRectGDI(hdc, 12, 12, 244, 244, RGB(220, 42, 34));
            DrawRectGDI(hdc, 20, 20, 236, 236, RGB(28, 8, 8));
            DrawTextGDI(hdc, 44, 72, L"EXIT", 84, RGB(255, 72, 58), true);
        });
        for (int i = 0; i < kTexSize * kTexSize; ++i) {
            normals[TEX_SIGN_EXIT].Set(i % kTexSize, i / kTexSize, 0.5f, 0.5f, 1.0f);
            arms[TEX_SIGN_EXIT].Set(i % kTexSize, i / kTexSize, 1.0f, 0.25f, 0.0f);
        }
    }

    // 17: Evacuation Plan & Safety Notice
    {
        RenderGDITexture(albedos[TEX_POSTER_EVAC], [](HDC hdc) {
            DrawRectGDI(hdc, 0, 0, 256, 256, RGB(215, 215, 210));
            DrawRectGDI(hdc, 10, 10, 246, 44, RGB(140, 32, 32));
            DrawTextGDI(hdc, 24, 16, L"FIRE EVACUATION PLAN", 17, RGB(240, 240, 235), true);
            DrawRectGDI(hdc, 20, 58, 236, 198, RGB(236, 236, 232));
            DrawRectGDI(hdc, 32, 70, 224, 186, RGB(50, 55, 62));
            DrawRectGDI(hdc, 38, 76, 218, 180, RGB(230, 232, 234));
            DrawRectGDI(hdc, 38, 120, 218, 138, RGB(210, 220, 210)); // corridor highlight
            DrawTextGDI(hdc, 22, 210, L"IN EMERGENCY USE NEAREST EXIT", 12, RGB(40, 40, 45), true);
        });
        for (int i = 0; i < kTexSize * kTexSize; ++i) {
            normals[TEX_POSTER_EVAC].Set(i % kTexSize, i / kTexSize, 0.5f, 0.5f, 1.0f);
            arms[TEX_POSTER_EVAC].Set(i % kTexSize, i / kTexSize, 0.96f, 0.55f, 0.0f);
        }
    }

    // 18: Wall Clock Face (round face inside dark bezel)
    {
        RenderGDITexture(albedos[TEX_CLOCK_FACE], [](HDC hdc) {
            DrawRectGDI(hdc, 0, 0, 256, 256, RGB(28, 30, 34));
            HBRUSH faceBr = CreateSolidBrush(RGB(222, 220, 212));
            HPEN rimPen = CreatePen(PS_SOLID, 10, RGB(36, 38, 42));
            SelectObject(hdc, faceBr);
            SelectObject(hdc, rimPen);
            Ellipse(hdc, 10, 10, 246, 246);
            DeleteObject(faceBr);
            DeleteObject(rimPen);
            for (int k = 0; k < 12; ++k) {
                double ang = k * 3.14159265 / 6.0;
                int x = static_cast<int>(128 + std::sin(ang) * 94);
                int y = static_cast<int>(128 - std::cos(ang) * 94);
                DrawRectGDI(hdc, x - 4, y - 4, x + 4, y + 4, RGB(25, 25, 28));
            }
            // Fixed clean hour/min hands (22:03 -> 10:03) + 3D hands on top or painted
            HPEN penH = CreatePen(PS_SOLID, 6, RGB(25, 25, 28));
            HPEN penM = CreatePen(PS_SOLID, 4, RGB(25, 25, 28));
            HPEN penS = CreatePen(PS_SOLID, 2, RGB(175, 40, 40));
            SelectObject(hdc, penH);
            MoveToEx(hdc, 128, 128, nullptr); LineTo(hdc, 80, 96);
            SelectObject(hdc, penM);
            MoveToEx(hdc, 128, 128, nullptr); LineTo(hdc, 146, 46);
            SelectObject(hdc, penS);
            MoveToEx(hdc, 128, 128, nullptr); LineTo(hdc, 180, 175);
            DeleteObject(penH); DeleteObject(penM); DeleteObject(penS);
        });
        for (int i = 0; i < kTexSize * kTexSize; ++i) {
            normals[TEX_CLOCK_FACE].Set(i % kTexSize, i / kTexSize, 0.5f, 0.5f, 1.0f);
            arms[TEX_CLOCK_FACE].Set(i % kTexSize, i / kTexSize, 0.98f, 0.25f, 0.0f);
        }
    }

    // 19: Cardboard Banker / Evidence Box
    {
        RenderGDITexture(albedos[TEX_CARDBOARD], [](HDC hdc) {
            DrawRectGDI(hdc, 0, 0, 256, 256, RGB(158, 132, 98));
            DrawRectGDI(hdc, 0, 114, 256, 142, RGB(195, 175, 125)); // packing tape
            DrawRectGDI(hdc, 44, 48, 212, 102, RGB(226, 222, 210)); // label
            DrawTextGDI(hdc, 54, 56, L"EVIDENCE // ARCHIVE", 14, RGB(35, 35, 40), true);
            DrawTextGDI(hdc, 54, 78, L"CASE FILE #04-118", 12, RGB(140, 38, 34), true);
        });
        for (int y = 0; y < kTexSize; ++y) {
            for (int x = 0; x < kTexSize; ++x) {
                float u = x / float(kTexSize), v = y / float(kTexSize);
                float rib = std::sin(v * 90.0f) * 0.04f;
                float r, g, b, a;
                albedos[TEX_CARDBOARD].Get(x, y, r, g, b, a);
                albedos[TEX_CARDBOARD].Set(x, y, r + rib, g + rib, b + rib);
                hmap[y * kTexSize + x] = 0.5f + rib * 4.0f;
                arms[TEX_CARDBOARD].Set(x, y, 0.95f, (y > 114 && y < 142) ? 0.35f : 0.85f, 0.0f);
            }
        }
        BuildNormalFromHeight(hmap, normals[TEX_CARDBOARD], 1.5f);
    }

    // 20: Fire Extinguisher Red Enamel
    {
        RenderGDITexture(albedos[TEX_FIRE_EXT], [](HDC hdc) {
            DrawRectGDI(hdc, 0, 0, 256, 256, RGB(168, 28, 24));
            DrawRectGDI(hdc, 78, 60, 178, 196, RGB(225, 220, 210));
            DrawRectGDI(hdc, 82, 64, 174, 88, RGB(28, 28, 32));
            DrawTextGDI(hdc, 90, 68, L"ABC DRY CHEM", 12, RGB(235, 220, 90), true);
            DrawTextGDI(hdc, 92, 102, L"1. PULL PIN", 11, RGB(30, 30, 30), true);
            DrawTextGDI(hdc, 92, 120, L"2. AIM LOW", 11, RGB(30, 30, 30), true);
            DrawTextGDI(hdc, 92, 138, L"3. SQUEEZE", 11, RGB(30, 30, 30), true);
        });
        for (int i = 0; i < kTexSize * kTexSize; ++i) {
            normals[TEX_FIRE_EXT].Set(i % kTexSize, i / kTexSize, 0.5f, 0.5f, 1.0f);
            arms[TEX_FIRE_EXT].Set(i % kTexSize, i / kTexSize, 0.96f, 0.28f, 0.15f);
        }
    }

    // 21: Smudged / Fingerprinted Glass (subtle smudges, not milky)
    {
        for (int y = 0; y < kTexSize; ++y) {
            for (int x = 0; x < kTexSize; ++x) {
                float u = x / float(kTexSize), v = y / float(kTexSize);
                float smudge = FBM(u, v, 4, 3, 2101);
                float printSpot = std::pow(Clamp01(FBM(u, v, 9, 3, 2102) - 0.68f) * 3.0f, 1.8f);
                float dust = Clamp01(1.0f - v * 2.2f) * 0.05f;
                float rough = Clamp01(0.02f + smudge * 0.05f + printSpot * 0.22f + dust);
                albedos[TEX_GLASS_SMUDGE].Set(x, y, 0.55f, 0.62f, 0.66f, 1.0f);
                normals[TEX_GLASS_SMUDGE].Set(x, y, 0.5f, 0.5f, 1.0f);
                arms[TEX_GLASS_SMUDGE].Set(x, y, 1.0f, rough, 0.0f);
            }
        }
    }

    // 22: Fluorescent Diffuser Panel
    {
        for (int y = 0; y < kTexSize; ++y) {
            for (int x = 0; x < kTexSize; ++x) {
                float u = x / float(kTexSize), v = y / float(kTexSize);
                bool rib = ((x % 16 < 2) || (y % 16 < 2));
                float tubeGlow = std::exp(-std::pow((u - 0.32f) * 4.5f, 2.0f)) +
                                 std::exp(-std::pow((u - 0.68f) * 4.5f, 2.0f));
                float c = Clamp01(0.62f + tubeGlow * 0.35f - (rib ? 0.14f : 0.0f));
                albedos[TEX_FLUORESCENT].Set(x, y, c * 0.96f, c * 0.99f, c);
                normals[TEX_FLUORESCENT].Set(x, y, 0.5f, 0.5f, 1.0f);
                arms[TEX_FLUORESCENT].Set(x, y, 1.0f, rib ? 0.5f : 0.25f, 0.0f);
            }
        }
    }

    // 23: Electrical Panel
    {
        RenderGDITexture(albedos[TEX_ELEC_PANEL], [](HDC hdc) {
            DrawRectGDI(hdc, 0, 0, 256, 256, RGB(96, 102, 106));
            DrawRectGDI(hdc, 12, 12, 244, 244, RGB(112, 118, 122));
            DrawRectGDI(hdc, 84, 34, 172, 66, RGB(215, 178, 32));
            DrawTextGDI(hdc, 92, 42, L"HIGH VOLTAGE", 12, RGB(25, 25, 25), true);
            DrawRectGDI(hdc, 198, 112, 224, 152, RGB(46, 48, 52)); // latch
            for (int y = 186; y <= 216; y += 8) {
                DrawRectGDI(hdc, 54, y, 202, y + 3, RGB(58, 62, 66)); // louver vents
            }
        });
        for (int i = 0; i < kTexSize * kTexSize; ++i) {
            normals[TEX_ELEC_PANEL].Set(i % kTexSize, i / kTexSize, 0.5f, 0.5f, 1.0f);
            arms[TEX_ELEC_PANEL].Set(i % kTexSize, i / kTexSize, 0.96f, 0.42f, 0.55f);
        }
    }

    // 24: Police Uniform Navy Fabric (woven wool-poly with subtle seam creases)
    {
        for (int y = 0; y < kTexSize; ++y) {
            for (int x = 0; x < kTexSize; ++x) {
                float u = x / float(kTexSize), v = y / float(kTexSize);
                float weave = ((x % 3 == 0) ^ (y % 3 == 0)) ? 0.015f : -0.01f;
                float fold = FBM(u, v, 5, 3, 2401);
                float r = 0.09f + weave + (fold - 0.5f) * 0.035f;
                float g = 0.12f + weave + (fold - 0.5f) * 0.04f;
                float b = 0.18f + weave + (fold - 0.5f) * 0.05f;
                albedos[TEX_UNIFORM_NAVY].Set(x, y, r, g, b);
                hmap[y * kTexSize + x] = fold * 0.5f + weave * 3.0f;
                arms[TEX_UNIFORM_NAVY].Set(x, y, 0.94f, 0.78f, 0.0f);
            }
        }
        BuildNormalFromHeight(hmap, normals[TEX_UNIFORM_NAVY], 1.6f);
    }

    // 25: Natural Human Skin Tone (warm neutral base, tinted per officer)
    {
        for (int y = 0; y < kTexSize; ++y) {
            for (int x = 0; x < kTexSize; ++x) {
                float u = x / float(kTexSize), v = y / float(kTexSize);
                float pore = FBM(u, v, 24, 3, 2501);
                float tone = FBM(u, v, 4, 2, 2502);
                float r = 0.74f + (pore - 0.5f) * 0.04f + (tone - 0.5f) * 0.05f;
                float g = 0.56f + (pore - 0.5f) * 0.03f + (tone - 0.5f) * 0.04f;
                float b = 0.45f + (pore - 0.5f) * 0.03f + (tone - 0.5f) * 0.03f;
                albedos[TEX_SKIN_TONE].Set(x, y, r, g, b);
                hmap[y * kTexSize + x] = pore * 0.25f;
                arms[TEX_SKIN_TONE].Set(x, y, 0.96f, 0.62f, 0.0f);
            }
        }
        BuildNormalFromHeight(hmap, normals[TEX_SKIN_TONE], 0.8f);
    }

    // 26: Tactical Duty Belt / Leather / Boots
    {
        for (int y = 0; y < kTexSize; ++y) {
            for (int x = 0; x < kTexSize; ++x) {
                float u = x / float(kTexSize), v = y / float(kTexSize);
                float grain = FBM(u, v, 28, 3, 2601);
                float c = 0.20f + (grain - 0.5f) * 0.065f;
                albedos[TEX_TACTICAL_GEAR].Set(x, y, c, c, c * 1.04f);
                hmap[y * kTexSize + x] = grain * 0.45f;
                arms[TEX_TACTICAL_GEAR].Set(x, y, 0.95f, 0.36f + (grain - 0.5f) * 0.08f, 0.05f);
            }
        }
        BuildNormalFromHeight(hmap, normals[TEX_TACTICAL_GEAR], 1.4f);
    }

    // 27: Personal office / officer nameplate
    {
        RenderGDITexture(albedos[TEX_OFFICE_NAME], [](HDC hdc) {
            DrawRectGDI(hdc, 0, 0, 256, 256, RGB(24, 34, 45));
            DrawRectGDI(hdc, 8, 8, 248, 248, RGB(173, 147, 91));
            DrawRectGDI(hdc, 13, 13, 243, 243, RGB(24, 34, 45));
            DrawTextGDI(hdc, 27, 57, L"OFFICER  /  07", 23, RGB(224, 216, 190), true);
            DrawRectGDI(hdc, 27, 116, 228, 119, RGB(173, 147, 91));
            DrawTextGDI(hdc, 27, 144, L"PERSONAL OFFICE", 20, RGB(208, 216, 220), true);
        });
        for (int i = 0; i < kTexSize * kTexSize; ++i) {
            normals[TEX_OFFICE_NAME].Set(i % kTexSize, i / kTexSize, 0.5f, 0.5f, 1.0f);
            arms[TEX_OFFICE_NAME].Set(i % kTexSize, i / kTexSize, 0.98f, 0.35f, 0.18f);
        }
    }

    // 28: Elevator floor / call panel signage.
    {
        RenderGDITexture(albedos[TEX_ELEVATOR_SIGN], [](HDC hdc) {
            DrawRectGDI(hdc, 0, 0, 256, 256, RGB(15, 25, 32));
            DrawRectGDI(hdc, 8, 8, 248, 248, RGB(190, 158, 75));
            DrawRectGDI(hdc, 14, 14, 242, 242, RGB(18, 30, 38));
            DrawTextGDI(hdc, 39, 40, L"LIFT", 52, RGB(240, 221, 146), true);
            DrawRectGDI(hdc, 30, 125, 226, 129, RGB(160, 180, 190));
            DrawTextGDI(hdc, 36, 151, L"G  /  B1", 34, RGB(225, 239, 243), true);
        });
        for (int i = 0; i < kTexSize * kTexSize; ++i) {
            normals[TEX_ELEVATOR_SIGN].Set(i % kTexSize, i / kTexSize, 0.5f, 0.5f, 1.0f);
            arms[TEX_ELEVATOR_SIGN].Set(i % kTexSize, i / kTexSize, 0.98f, 0.32f, 0.20f);
        }
    }

    // 29: SWAT transport / basement identification.
    {
        RenderGDITexture(albedos[TEX_SWAT_SIGN], [](HDC hdc) {
            DrawRectGDI(hdc, 0, 0, 256, 256, RGB(13, 22, 29));
            DrawRectGDI(hdc, 8, 8, 248, 248, RGB(205, 164, 55));
            DrawRectGDI(hdc, 14, 14, 242, 242, RGB(18, 30, 38));
            DrawTextGDI(hdc, 29, 42, L"SWAT", 61, RGB(244, 219, 137), true);
            DrawTextGDI(hdc, 30, 151, L"TACTICAL", 30, RGB(220, 236, 242), true);
            DrawTextGDI(hdc, 64, 190, L"UNIT", 25, RGB(220, 236, 242), true);
        });
        for (int i = 0; i < kTexSize * kTexSize; ++i) {
            normals[TEX_SWAT_SIGN].Set(i % kTexSize, i / kTexSize, 0.5f, 0.5f, 1.0f);
            arms[TEX_SWAT_SIGN].Set(i % kTexSize, i / kTexSize, 0.98f, 0.34f, 0.16f);
        }
    }

    // 30: Armory locker label.
    {
        RenderGDITexture(albedos[TEX_LOCKER_SIGN], [](HDC hdc) {
            DrawRectGDI(hdc, 0, 0, 256, 256, RGB(17, 28, 35));
            DrawRectGDI(hdc, 8, 8, 248, 248, RGB(180, 149, 66));
            DrawRectGDI(hdc, 14, 14, 242, 242, RGB(20, 32, 39));
            DrawTextGDI(hdc, 29, 47, L"ARMORY", 39, RGB(241, 220, 143), true);
            DrawTextGDI(hdc, 29, 148, L"ARMOR", 29, RGB(222, 237, 241), true);
            DrawTextGDI(hdc, 64, 190, L"RIFLE", 29, RGB(222, 237, 241), true);
        });
        for (int i = 0; i < kTexSize * kTexSize; ++i) {
            normals[TEX_LOCKER_SIGN].Set(i % kTexSize, i / kTexSize, 0.5f, 0.5f, 1.0f);
            arms[TEX_LOCKER_SIGN].Set(i % kTexSize, i / kTexSize, 0.98f, 0.34f, 0.16f);
        }
    }

    // 31: Wet asphalt, with broad puddles and small aggregate; deliberately smooth in the wet patches.
    {
        for (int y = 0; y < kTexSize; ++y) for (int x = 0; x < kTexSize; ++x) {
            float u = x / float(kTexSize), v = y / float(kTexSize);
            float aggregate = FBM(u, v, 48, 3, 3101), puddle = FBM(u, v, 6, 4, 3102);
            float wet = Clamp01(puddle * 1.5f - 0.36f); wet = wet * wet * (3.0f - 2.0f * wet);
            float c = 0.095f + (aggregate - 0.5f) * 0.06f + wet * 0.025f;
            albedos[TEX_WET_ASPHALT].Set(x, y, c * 0.78f, c * 0.91f, c * 1.08f);
            hmap[y * kTexSize + x] = aggregate * (0.36f - wet * 0.27f);
            arms[TEX_WET_ASPHALT].Set(x, y, 0.97f, 0.75f - wet * 0.56f, 0.02f + wet * 0.08f);
        }
        BuildNormalFromHeight(hmap, normals[TEX_WET_ASPHALT], 2.0f);
    }

    // 32: Repeating urban windows; some warm occupied rooms, others dark or cool.
    {
        for (int y = 0; y < kTexSize; ++y) for (int x = 0; x < kTexSize; ++x) {
            int col = x / 32, row = y / 32, lx = x % 32, ly = y % 32;
            float grain = Hash2D(x, y, 3201), occupied = Hash2D(col, row, 3202);
            bool frame = lx < 3 || lx > 28 || ly < 3 || ly > 28;
            bool mullion = (lx == 15 || ly == 16);
            float c = frame ? 0.075f : (0.025f + grain * 0.025f);
            float r = c, g = c * 1.08f, b = c * 1.18f;
            if (!frame && occupied > 0.51f) {
                float bright = 0.35f + 0.35f * occupied;
                if (occupied > 0.82f) { r = bright * 0.70f; g = bright * 0.88f; b = bright; }
                else { r = bright; g = bright * 0.70f; b = bright * 0.36f; }
            }
            if (mullion && !frame) { r *= 0.40f; g *= 0.40f; b *= 0.40f; }
            albedos[TEX_CITY_WINDOWS].Set(x, y, r, g, b);
            normals[TEX_CITY_WINDOWS].Set(x, y, 0.5f, 0.5f, 1.0f);
            arms[TEX_CITY_WINDOWS].Set(x, y, 0.97f, frame ? 0.62f : 0.19f, frame ? 0.08f : 0.18f);
        }
    }

    // 33: Industrial corrugated roller shutter and its fine steel grain.
    {
        for (int y = 0; y < kTexSize; ++y) for (int x = 0; x < kTexSize; ++x) {
            float u = x / float(kTexSize), v = y / float(kTexSize);
            int slat = y % 32; float grain = FBM(u, v, 26, 2, 3301);
            float ridge = slat < 3 ? -0.10f : (slat > 27 ? 0.08f : 0.025f * std::sin(slat / 32.0f * 6.28318f));
            float c = 0.25f + ridge + (grain - 0.5f) * 0.06f;
            albedos[TEX_SHUTTER].Set(x, y, c * 0.82f, c * 0.95f, c * 1.08f);
            hmap[y * kTexSize + x] = 0.50f + ridge + grain * 0.06f;
            arms[TEX_SHUTTER].Set(x, y, 0.96f, 0.40f, 0.45f);
        }
        BuildNormalFromHeight(hmap, normals[TEX_SHUTTER], 2.4f);
    }

    // 34: Fine dark knit balaclava, including a subtle woven grid.
    {
        for (int y = 0; y < kTexSize; ++y) for (int x = 0; x < kTexSize; ++x) {
            float grain = Hash2D(x, y, 3401);
            float knit = ((x % 4 == 0) || (y % 4 == 0)) ? 0.018f : -0.012f;
            float c = 0.12f + knit + (grain - 0.5f) * 0.022f;
            albedos[TEX_BALACLAVA].Set(x, y, c * 0.78f, c * 0.91f, c * 1.04f);
            hmap[y * kTexSize + x] = 0.5f + knit * 2.0f + grain * 0.04f;
            arms[TEX_BALACLAVA].Set(x, y, 0.97f, 0.88f, 0.0f);
        }
        BuildNormalFromHeight(hmap, normals[TEX_BALACLAVA], 1.8f);
    }

    // 35: Matte, lightly mottled tactical helmet shell.
    {
        for (int y = 0; y < kTexSize; ++y) for (int x = 0; x < kTexSize; ++x) {
            float u = x / float(kTexSize), v = y / float(kTexSize);
            float grain = FBM(u, v, 34, 3, 3501), wear = FBM(u, v, 7, 2, 3502);
                float c = 0.25f + (grain - 0.5f) * 0.055f + (wear - 0.5f) * 0.045f;
            albedos[TEX_HELMET].Set(x, y, c * 0.84f, c * 0.93f, c * 1.02f);
            hmap[y * kTexSize + x] = grain * 0.25f;
            arms[TEX_HELMET].Set(x, y, 0.98f, 0.60f, 0.05f);
        }
        BuildNormalFromHeight(hmap, normals[TEX_HELMET], 1.0f);
    }

    // 36: Condensed painted agency livery for the armored transport (no fake sign frame).
    {
        RenderGDITexture(albedos[TEX_SWAT_LIVERY], [](HDC hdc) {
            DrawRectGDI(hdc, 0, 0, 256, 256, RGB(19, 27, 34));
            DrawRectGDI(hdc, 13, 32, 243, 36, RGB(158, 174, 181));
            DrawRectGDI(hdc, 13, 218, 243, 222, RGB(158, 174, 181));
            DrawTextGDI(hdc, -128, 48, L"SWAT", 87, RGB(232, 238, 234), true, L"Arial", 24);
            DrawTextGDI(hdc, -128, 155, L"POLICE", 36, RGB(202, 219, 225), true, L"Arial", 15);
        });
        for (int i = 0; i < kTexSize * kTexSize; ++i) {
            normals[TEX_SWAT_LIVERY].Set(i % kTexSize, i / kTexSize, 0.5f, 0.5f, 1.0f);
            arms[TEX_SWAT_LIVERY].Set(i % kTexSize, i / kTexSize, 0.96f, 0.36f, 0.06f);
        }
    }

    // 37: Dark curved tactical lens with restrained, non-mirrored highlight.
    {
        for (int y = 0; y < kTexSize; ++y) for (int x = 0; x < kTexSize; ++x) {
            float u = x / float(kTexSize), v = y / float(kTexSize);
            float reflection = std::exp(-std::pow((v - 0.25f) * 8.0f, 2.0f)) * (0.40f + 0.60f * u);
            float c = 0.06f + reflection * 0.10f + (Hash2D(x, y, 3701) - 0.5f) * 0.012f;
            albedos[TEX_TACTICAL_VISOR].Set(x, y, c * 0.70f, c * 0.87f, c * 1.08f);
            normals[TEX_TACTICAL_VISOR].Set(x, y, 0.5f, 0.5f, 1.0f);
            arms[TEX_TACTICAL_VISOR].Set(x, y, 0.98f, 0.18f, 0.18f);
        }
    }

    // Apply subtle retro texture quantization to all non-glass textures
    for (int t = 0; t < TEX_COUNT; ++t) {
        if (t != TEX_GLASS_SMUDGE && t != TEX_FLUORESCENT) {
            ApplyRetroTextureCharacter(albedos[t], 0.42f);
        }
    }

    auto createTexArray = [&](const std::vector<ImageRGBA>& imgs, bool srgb, ComPtr<ID3D11ShaderResourceView>& outSRV) -> bool {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = kTexSize;
        desc.Height = kTexSize;
        desc.MipLevels = 0; // generate full mip chain
        desc.ArraySize = TEX_COUNT;
        desc.Format = srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;

        ComPtr<ID3D11Texture2D> tex;
        if (FAILED(device->CreateTexture2D(&desc, nullptr, &tex))) return false;

        D3D11_TEXTURE2D_DESC createdDesc{};
        tex->GetDesc(&createdDesc);

        for (int slice = 0; slice < TEX_COUNT; ++slice) {
            UINT subres = D3D11CalcSubresource(0, slice, createdDesc.MipLevels);
            ctx->UpdateSubresource(tex.Get(), subres, nullptr, imgs[slice].pixels.data(), kTexSize * 4, 0);
        }

        D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
        srvDesc.Format = desc.Format;
        srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
        srvDesc.Texture2DArray.MostDetailedMip = 0;
        srvDesc.Texture2DArray.MipLevels = createdDesc.MipLevels;
        srvDesc.Texture2DArray.FirstArraySlice = 0;
        srvDesc.Texture2DArray.ArraySize = TEX_COUNT;
        if (FAILED(device->CreateShaderResourceView(tex.Get(), &srvDesc, &outSRV))) return false;
        ctx->GenerateMips(outSRV.Get());
        return true;
    };

    if (!createTexArray(albedos, true, m_albedoSRV)) return false;
    if (!createTexArray(normals, false, m_normalSRV)) return false;
    if (!createTexArray(arms, false, m_armSRV)) return false;
    return true;
}

} // namespace be
