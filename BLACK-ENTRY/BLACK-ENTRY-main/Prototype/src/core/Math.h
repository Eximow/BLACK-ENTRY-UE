#pragma once
#include <DirectXMath.h>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace be {

using namespace DirectX;

struct Vec2 {
    float x = 0.0f, y = 0.0f;
};

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;

    Vec3() = default;
    Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}

    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3 operator/(float s) const { return {x / s, y / s, z / s}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
};

inline float Dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline Vec3 Cross(const Vec3& a, const Vec3& b) {
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
}

inline float LengthSq(const Vec3& v) { return Dot(v, v); }
inline float Length(const Vec3& v) { return std::sqrt(LengthSq(v)); }

inline Vec3 Normalize(const Vec3& v) {
    float len = Length(v);
    if (len < 1e-6f) return {0.0f, 0.0f, 0.0f};
    return v / len;
}

inline float Clamp(float v, float lo, float hi) {
    return std::max(lo, std::min(hi, v));
}

inline float Lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

struct AABB {
    Vec3 min{0, 0, 0};
    Vec3 max{0, 0, 0};

    static AABB FromCenterSize(const Vec3& c, const Vec3& size) {
        Vec3 h = size * 0.5f;
        return {c - h, c + h};
    }

    bool Intersects(const AABB& o) const {
        return (min.x <= o.max.x && max.x >= o.min.x) &&
               (min.y <= o.max.y && max.y >= o.min.y) &&
               (min.z <= o.max.z && max.z >= o.min.z);
    }

    Vec3 Center() const { return (min + max) * 0.5f; }
    Vec3 Extents() const { return (max - min) * 0.5f; }
};

struct Frustum {
    XMFLOAT4 planes[6]{};

    void ExtractFromViewProj(const XMMATRIX& vp) {
        XMFLOAT4X4 m{};
        XMStoreFloat4x4(&m, vp);

        // Left
        planes[0] = {m._14 + m._11, m._24 + m._21, m._34 + m._31, m._44 + m._41};
        // Right
        planes[1] = {m._14 - m._11, m._24 - m._21, m._34 - m._31, m._44 - m._41};
        // Bottom
        planes[2] = {m._14 + m._12, m._24 + m._22, m._34 + m._32, m._44 + m._42};
        // Top
        planes[3] = {m._14 - m._12, m._24 - m._22, m._34 - m._32, m._44 - m._42};
        // Near (DirectX NDC z in [0, 1])
        planes[4] = {m._13, m._23, m._33, m._43};
        // Far
        planes[5] = {m._14 - m._13, m._24 - m._23, m._34 - m._33, m._44 - m._43};

        for (auto& p : planes) {
            float len = std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
            if (len > 1e-6f) {
                p.x /= len; p.y /= len; p.z /= len; p.w /= len;
            }
        }
    }

    bool TestAABB(const AABB& box) const {
        for (const auto& p : planes) {
            Vec3 pv{
                p.x >= 0.0f ? box.max.x : box.min.x,
                p.y >= 0.0f ? box.max.y : box.min.y,
                p.z >= 0.0f ? box.max.z : box.min.z
            };
            if (p.x * pv.x + p.y * pv.y + p.z * pv.z + p.w < 0.0f) {
                return false;
            }
        }
        return true;
    }
};

inline AABB TransformAABB(const AABB& local, const XMMATRIX& world) {
    Vec3 corners[8] = {
        {local.min.x, local.min.y, local.min.z},
        {local.max.x, local.min.y, local.min.z},
        {local.min.x, local.max.y, local.min.z},
        {local.max.x, local.max.y, local.min.z},
        {local.min.x, local.min.y, local.max.z},
        {local.max.x, local.min.y, local.max.z},
        {local.min.x, local.max.y, local.max.z},
        {local.max.x, local.max.y, local.max.z}
    };
    Vec3 bmin{1e30f, 1e30f, 1e30f};
    Vec3 bmax{-1e30f, -1e30f, -1e30f};
    for (const auto& c : corners) {
        XMVECTOR v = XMVector3TransformCoord(XMVectorSet(c.x, c.y, c.z, 1.0f), world);
        XMFLOAT3 t{};
        XMStoreFloat3(&t, v);
        bmin.x = std::min(bmin.x, t.x);
        bmin.y = std::min(bmin.y, t.y);
        bmin.z = std::min(bmin.z, t.z);
        bmax.x = std::max(bmax.x, t.x);
        bmax.y = std::max(bmax.y, t.y);
        bmax.z = std::max(bmax.z, t.z);
    }
    return {bmin, bmax};
}

} // namespace be
