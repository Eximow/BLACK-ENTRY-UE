#include "graphics/MeshGen.h"
#include <cmath>

namespace be {

namespace {

constexpr float kPi = 3.14159265359f;

void ComputeTangents(std::vector<Vertex>& verts, const std::vector<uint32_t>& indices) {
    for (auto& v : verts) v.tangent = {0, 0, 0};
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        Vertex& v0 = verts[indices[i + 0]];
        Vertex& v1 = verts[indices[i + 1]];
        Vertex& v2 = verts[indices[i + 2]];
        Vec3 e1 = v1.pos - v0.pos;
        Vec3 e2 = v2.pos - v0.pos;
        float du1 = v1.uv.x - v0.uv.x;
        float dv1 = v1.uv.y - v0.uv.y;
        float du2 = v2.uv.x - v0.uv.x;
        float dv2 = v2.uv.y - v0.uv.y;
        float det = du1 * dv2 - du2 * dv1;
        Vec3 t{1, 0, 0};
        if (std::abs(det) > 1e-6f) {
            float inv = 1.0f / det;
            t = {
                (e1.x * dv2 - e2.x * dv1) * inv,
                (e1.y * dv2 - e2.y * dv1) * inv,
                (e1.z * dv2 - e2.z * dv1) * inv
            };
        }
        v0.tangent += t;
        v1.tangent += t;
        v2.tangent += t;
    }
    for (auto& v : verts) {
        if (LengthSq(v.tangent) < 1e-6f) {
            Vec3 up = std::abs(v.normal.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
            v.tangent = Normalize(Cross(up, v.normal));
        } else {
            v.tangent = Normalize(v.tangent);
        }
    }
}

void AppendQuad(std::vector<Vertex>& verts, std::vector<uint32_t>& idx,
                Vec3 p0, Vec3 p1, Vec3 p2, Vec3 p3, Vec3 n,
                Vec2 uv0 = {0, 1}, Vec2 uv1 = {1, 1}, Vec2 uv2 = {1, 0}, Vec2 uv3 = {0, 0}) {
    uint32_t base = static_cast<uint32_t>(verts.size());
    verts.push_back({p0, n, uv0, {1, 0, 0}});
    verts.push_back({p1, n, uv1, {1, 0, 0}});
    verts.push_back({p2, n, uv2, {1, 0, 0}});
    verts.push_back({p3, n, uv3, {1, 0, 0}});
    idx.push_back(base + 0); idx.push_back(base + 1); idx.push_back(base + 2);
    idx.push_back(base + 0); idx.push_back(base + 2); idx.push_back(base + 3);
}

void AppendBox(std::vector<Vertex>& verts, std::vector<uint32_t>& idx, Vec3 c, Vec3 size) {
    Vec3 h = size * 0.5f;
    // +Z front
    AppendQuad(verts, idx, {c.x - h.x, c.y - h.y, c.z + h.z}, {c.x + h.x, c.y - h.y, c.z + h.z},
               {c.x + h.x, c.y + h.y, c.z + h.z}, {c.x - h.x, c.y + h.y, c.z + h.z}, {0, 0, 1});
    // -Z back
    AppendQuad(verts, idx, {c.x + h.x, c.y - h.y, c.z - h.z}, {c.x - h.x, c.y - h.y, c.z - h.z},
               {c.x - h.x, c.y + h.y, c.z - h.z}, {c.x + h.x, c.y + h.y, c.z - h.z}, {0, 0, -1});
    // +X right
    AppendQuad(verts, idx, {c.x + h.x, c.y - h.y, c.z + h.z}, {c.x + h.x, c.y - h.y, c.z - h.z},
               {c.x + h.x, c.y + h.y, c.z - h.z}, {c.x + h.x, c.y + h.y, c.z + h.z}, {1, 0, 0});
    // -X left
    AppendQuad(verts, idx, {c.x - h.x, c.y - h.y, c.z - h.z}, {c.x - h.x, c.y - h.y, c.z + h.z},
               {c.x - h.x, c.y + h.y, c.z + h.z}, {c.x - h.x, c.y + h.y, c.z - h.z}, {-1, 0, 0});
    // +Y top
    AppendQuad(verts, idx, {c.x - h.x, c.y + h.y, c.z + h.z}, {c.x + h.x, c.y + h.y, c.z + h.z},
               {c.x + h.x, c.y + h.y, c.z - h.z}, {c.x - h.x, c.y + h.y, c.z - h.z}, {0, 1, 0});
    // -Y bottom
    AppendQuad(verts, idx, {c.x - h.x, c.y - h.y, c.z - h.z}, {c.x + h.x, c.y - h.y, c.z - h.z},
               {c.x + h.x, c.y - h.y, c.z + h.z}, {c.x - h.x, c.y - h.y, c.z + h.z}, {0, -1, 0});
}

// Chamfered/beveled unit box [-0.5, 0.5]^3 with 12 edge chamfers & 8 corner facets
void BuildBeveledBox(std::vector<Vertex>& verts, std::vector<uint32_t>& idx, float bevel = 0.05f) {
    float a = 0.5f;
    float b = 0.5f - bevel;

    // 6 inner flat faces
    AppendQuad(verts, idx, {-b, -b, a}, {b, -b, a}, {b, b, a}, {-b, b, a}, {0, 0, 1}, {0.05f, 0.95f}, {0.95f, 0.95f}, {0.95f, 0.05f}, {0.05f, 0.05f});
    AppendQuad(verts, idx, {b, -b, -a}, {-b, -b, -a}, {-b, b, -a}, {b, b, -a}, {0, 0, -1}, {0.05f, 0.95f}, {0.95f, 0.95f}, {0.95f, 0.05f}, {0.05f, 0.05f});
    AppendQuad(verts, idx, {a, -b, b}, {a, -b, -b}, {a, b, -b}, {a, b, b}, {1, 0, 0}, {0.05f, 0.95f}, {0.95f, 0.95f}, {0.95f, 0.05f}, {0.05f, 0.05f});
    AppendQuad(verts, idx, {-a, -b, -b}, {-a, -b, b}, {-a, b, b}, {-a, b, -b}, {-1, 0, 0}, {0.05f, 0.95f}, {0.95f, 0.95f}, {0.95f, 0.05f}, {0.05f, 0.05f});
    AppendQuad(verts, idx, {-b, a, b}, {b, a, b}, {b, a, -b}, {-b, a, -b}, {0, 1, 0}, {0.05f, 0.95f}, {0.95f, 0.95f}, {0.95f, 0.05f}, {0.05f, 0.05f});
    AppendQuad(verts, idx, {-b, -a, -b}, {b, -a, -b}, {b, -a, b}, {-b, -a, b}, {0, -1, 0}, {0.05f, 0.95f}, {0.95f, 0.95f}, {0.95f, 0.05f}, {0.05f, 0.05f});

    const float s2 = 0.70710678f;
    // 4 top edge bevels
    AppendQuad(verts, idx, {-b, b, a}, {b, b, a}, {b, a, b}, {-b, a, b}, {0, s2, s2});
    AppendQuad(verts, idx, {b, b, -a}, {-b, b, -a}, {-b, a, -b}, {b, a, -b}, {0, s2, -s2});
    AppendQuad(verts, idx, {a, b, b}, {a, b, -b}, {b, a, -b}, {b, a, b}, {s2, s2, 0});
    AppendQuad(verts, idx, {-a, b, -b}, {-a, b, b}, {-b, a, b}, {-b, a, -b}, {-s2, s2, 0});
    // 4 bottom edge bevels
    AppendQuad(verts, idx, {-b, -a, b}, {b, -a, b}, {b, -b, a}, {-b, -b, a}, {0, -s2, s2});
    AppendQuad(verts, idx, {b, -a, -b}, {-b, -a, -b}, {-b, -b, -a}, {b, -b, -a}, {0, -s2, -s2});
    AppendQuad(verts, idx, {b, -a, b}, {b, -a, -b}, {a, -b, -b}, {a, -b, b}, {s2, -s2, 0});
    AppendQuad(verts, idx, {-b, -a, -b}, {-b, -a, b}, {-a, -b, b}, {-a, -b, -b}, {-s2, -s2, 0});
    // 4 vertical edge bevels
    AppendQuad(verts, idx, {b, -b, a}, {a, -b, b}, {a, b, b}, {b, b, a}, {s2, 0, s2});
    AppendQuad(verts, idx, {-a, -b, b}, {-b, -b, a}, {-b, b, a}, {-a, b, b}, {-s2, 0, s2});
    AppendQuad(verts, idx, {a, -b, -b}, {b, -b, -a}, {b, b, -a}, {a, b, -b}, {s2, 0, -s2});
    AppendQuad(verts, idx, {-b, -b, -a}, {-a, -b, -b}, {-a, b, -b}, {-b, b, -a}, {-s2, 0, -s2});

    // 8 corner triangles
    auto tri = [&](Vec3 p0, Vec3 p1, Vec3 p2, Vec3 n) {
        uint32_t base = static_cast<uint32_t>(verts.size());
        verts.push_back({p0, n, {0.5f, 0.5f}, {1, 0, 0}});
        verts.push_back({p1, n, {0.5f, 0.5f}, {1, 0, 0}});
        verts.push_back({p2, n, {0.5f, 0.5f}, {1, 0, 0}});
        idx.push_back(base); idx.push_back(base + 1); idx.push_back(base + 2);
    };
    const float s3 = 0.57735027f;
    tri({b, b, a}, {a, b, b}, {b, a, b}, {s3, s3, s3});
    tri({-a, b, b}, {-b, b, a}, {-b, a, b}, {-s3, s3, s3});
    tri({a, b, -b}, {b, b, -a}, {b, a, -b}, {s3, s3, -s3});
    tri({-b, b, -a}, {-a, b, -b}, {-b, a, -b}, {-s3, s3, -s3});

    tri({a, -b, b}, {b, -b, a}, {b, -a, b}, {s3, -s3, s3});
    tri({-b, -b, a}, {-a, -b, b}, {-b, -a, b}, {-s3, -s3, s3});
    tri({b, -b, -a}, {a, -b, -b}, {b, -a, -b}, {s3, -s3, -s3});
    tri({-a, -b, -b}, {-b, -b, -a}, {-b, -a, -b}, {-s3, -s3, -s3});
}

// Lathe revolved surface along Y in [-0.5, 0.5]
void BuildLathe(std::vector<Vertex>& verts, std::vector<uint32_t>& idx,
                const std::vector<Vec2>& profile, int segs, bool flipWinding = false) {
    // profile[k].x = radius, profile[k].y = y
    int rings = static_cast<int>(profile.size());
    for (int r = 0; r < rings; ++r) {
        Vec2 p = profile[r];
        Vec2 prev = profile[std::max(0, r - 1)];
        Vec2 next = profile[std::min(rings - 1, r + 1)];
        float dr = next.x - prev.x;
        float dy = next.y - prev.y;
        // Normal in 2D profile plane (dy, -dr)
        float nlen = std::sqrt(dy * dy + dr * dr);
        float nr = nlen > 1e-5f ? dy / nlen : 1.0f;
        float ny = nlen > 1e-5f ? -dr / nlen : 0.0f;
        if (flipWinding) { nr = -nr; ny = -ny; }

        for (int s = 0; s <= segs; ++s) {
            float u = s / float(segs);
            float ang = u * 2.0f * kPi;
            float cx = std::cos(ang);
            float cz = std::sin(ang);
            Vec3 pos{p.x * cx, p.y, p.x * cz};
            Vec3 n = Normalize({nr * cx, ny, nr * cz});
            if (p.x < 1e-4f) n = {0.0f, ny >= 0 ? 1.0f : -1.0f, 0.0f};
            verts.push_back({pos, n, {u, r / float(rings - 1)}, {-cz, 0.0f, cx}});
        }
    }

    int stride = segs + 1;
    for (int r = 0; r < rings - 1; ++r) {
        for (int s = 0; s < segs; ++s) {
            uint32_t a = r * stride + s;
            uint32_t b = a + 1;
            uint32_t c = (r + 1) * stride + s;
            uint32_t d = c + 1;
            if (!flipWinding) {
                idx.push_back(a); idx.push_back(c); idx.push_back(b);
                idx.push_back(b); idx.push_back(c); idx.push_back(d);
            } else {
                idx.push_back(a); idx.push_back(b); idx.push_back(c);
                idx.push_back(b); idx.push_back(d); idx.push_back(c);
            }
        }
    }
}

void AppendCylinder(std::vector<Vertex>& verts, std::vector<uint32_t>& idx,
                    Vec3 p0, Vec3 p1, float r0, float r1, int segs) {
    Vec3 axis = p1 - p0;
    float len = Length(axis);
    if (len < 1e-5f) return;
    Vec3 dir = axis / len;
    Vec3 up = std::abs(dir.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
    Vec3 sideA = Normalize(Cross(up, dir));
    Vec3 sideB = Cross(dir, sideA);

    uint32_t base = static_cast<uint32_t>(verts.size());
    for (int i = 0; i <= segs; ++i) {
        float u = i / float(segs);
        float a = u * 2.0f * kPi;
        Vec3 radial = sideA * std::cos(a) + sideB * std::sin(a);
        Vec3 n = Normalize(radial);
        verts.push_back({p0 + radial * r0, n, {u, 1.0f}, sideB});
        verts.push_back({p1 + radial * r1, n, {u, 0.0f}, sideB});
    }
    for (int i = 0; i < segs; ++i) {
        uint32_t k = base + i * 2;
        idx.push_back(k); idx.push_back(k + 1); idx.push_back(k + 2);
        idx.push_back(k + 2); idx.push_back(k + 1); idx.push_back(k + 3);
    }
    // End caps
    uint32_t c0 = static_cast<uint32_t>(verts.size());
    verts.push_back({p0, dir * -1.0f, {0.5f, 0.5f}, sideA});
    for (int i = 0; i <= segs; ++i) {
        float a = (i / float(segs)) * 2.0f * kPi;
        Vec3 radial = sideA * std::cos(a) + sideB * std::sin(a);
        verts.push_back({p0 + radial * r0, dir * -1.0f, {0.5f + std::cos(a) * 0.5f, 0.5f + std::sin(a) * 0.5f}, sideA});
    }
    for (int i = 0; i < segs; ++i) {
        idx.push_back(c0); idx.push_back(c0 + 1 + i); idx.push_back(c0 + 2 + i);
    }

    uint32_t c1 = static_cast<uint32_t>(verts.size());
    verts.push_back({p1, dir, {0.5f, 0.5f}, sideA});
    for (int i = 0; i <= segs; ++i) {
        float a = (i / float(segs)) * 2.0f * kPi;
        Vec3 radial = sideA * std::cos(a) + sideB * std::sin(a);
        verts.push_back({p1 + radial * r1, dir, {0.5f + std::cos(a) * 0.5f, 0.5f + std::sin(a) * 0.5f}, sideA});
    }
    for (int i = 0; i < segs; ++i) {
        idx.push_back(c1); idx.push_back(c1 + 2 + i); idx.push_back(c1 + 1 + i);
    }
}

void BuildHelmetShell(std::vector<Vertex>& verts, std::vector<uint32_t>& idx) {
    constexpr int rings = 12, segs = 32;
    for (int r = 0; r <= rings; ++r) for (int s = 0; s <= segs; ++s) {
        float t = r / float(rings), a = s / float(segs) * kPi * 2.0f;
        float theta = t * (kPi * 0.5f + 0.10f), radius = std::sin(theta) * 0.5f;
        float front = std::cos(a), lower = -0.12f - 0.10f * std::max(-front, 0.0f) + 0.05f * std::max(front, 0.0f);
        float y = 0.50f * std::cos(theta) + lower * t * t * t * t;
        Vec3 n = Normalize({std::sin(a) * std::sin(theta), std::cos(theta), std::cos(a) * std::sin(theta)});
        verts.push_back({{std::sin(a) * radius, y, std::cos(a) * radius}, n, {s / float(segs), t}, {std::cos(a), 0, -std::sin(a)}});
    }
    for (int r = 0; r < rings; ++r) for (int s = 0; s < segs; ++s) {
        uint32_t a = r * (segs + 1) + s, b = a + 1, c = a + segs + 1, d = c + 1;
        idx.push_back(a); idx.push_back(c); idx.push_back(b); idx.push_back(b); idx.push_back(c); idx.push_back(d);
    }
}

void BuildVisor(std::vector<Vertex>& verts, std::vector<uint32_t>& idx) {
    constexpr int rows = 8, cols = 16;
    for (int r = 0; r <= rows; ++r) for (int c = 0; c <= cols; ++c) {
        float u = c / float(cols), v = r / float(rows), x = u - 0.5f, y = 0.5f - v;
        float z = 0.05f + 0.12f * (1.0f - 4.0f * x * x) + 0.025f * (1.0f - 4.0f * y * y);
        Vec3 n = Normalize({0.96f * x, 0.20f * y, 1.0f});
        verts.push_back({{x, y, z}, n, {u, v}, {1, 0, 0}});
    }
    for (int r = 0; r < rows; ++r) for (int c = 0; c < cols; ++c) {
        uint32_t a = r * (cols + 1) + c, b = a + 1, d = a + cols + 1, e = d + 1;
        idx.push_back(a); idx.push_back(d); idx.push_back(b); idx.push_back(b); idx.push_back(d); idx.push_back(e);
    }
}

} // namespace

bool MeshLibrary::UploadMesh(ID3D11Device* device, MeshId id, const std::vector<Vertex>& verts, const std::vector<uint32_t>& indices) {
    GpuMesh& m = m_meshes[id];
    m.indexCount = static_cast<uint32_t>(indices.size());
    Vec3 bmin{1e30f, 1e30f, 1e30f}, bmax{-1e30f, -1e30f, -1e30f};
    for (const auto& v : verts) {
        bmin.x = std::min(bmin.x, v.pos.x); bmin.y = std::min(bmin.y, v.pos.y); bmin.z = std::min(bmin.z, v.pos.z);
        bmax.x = std::max(bmax.x, v.pos.x); bmax.y = std::max(bmax.y, v.pos.y); bmax.z = std::max(bmax.z, v.pos.z);
    }
    m.localBounds = {bmin, bmax};

    D3D11_BUFFER_DESC vbd{};
    vbd.ByteWidth = static_cast<UINT>(verts.size() * sizeof(Vertex));
    vbd.Usage = D3D11_USAGE_IMMUTABLE;
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vsd{verts.data(), 0, 0};
    if (FAILED(device->CreateBuffer(&vbd, &vsd, &m.vb))) return false;

    D3D11_BUFFER_DESC ibd{};
    ibd.ByteWidth = static_cast<UINT>(indices.size() * sizeof(uint32_t));
    ibd.Usage = D3D11_USAGE_IMMUTABLE;
    ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA isd{indices.data(), 0, 0};
    if (FAILED(device->CreateBuffer(&ibd, &isd, &m.ib))) return false;
    return true;
}

bool MeshLibrary::Init(ID3D11Device* device) {
    // 0: Unit Box
    {
        std::vector<Vertex> v; std::vector<uint32_t> i;
        AppendBox(v, i, {0, 0, 0}, {1, 1, 1});
        ComputeTangents(v, i);
        if (!UploadMesh(device, MESH_UNIT_BOX, v, i)) return false;
    }

    // 1: Beveled Box
    {
        std::vector<Vertex> v; std::vector<uint32_t> i;
        BuildBeveledBox(v, i, 0.06f);
        ComputeTangents(v, i);
        if (!UploadMesh(device, MESH_BEVEL_BOX, v, i)) return false;
    }

    // 2: Smooth Cylinder (height 1, radius 0.5)
    {
        std::vector<Vertex> v; std::vector<uint32_t> i;
        AppendCylinder(v, i, {0, -0.5f, 0}, {0, 0.5f, 0}, 0.5f, 0.5f, 18);
        ComputeTangents(v, i);
        if (!UploadMesh(device, MESH_CYLINDER, v, i)) return false;
    }

    // 3: Dome Tank (fire extinguisher / water bottle silhouette)
    {
        std::vector<Vertex> v; std::vector<uint32_t> i;
        std::vector<Vec2> prof = {
            {0.0f, -0.50f}, {0.48f, -0.50f}, {0.50f, -0.45f}, {0.50f, 0.22f},
            {0.46f, 0.34f}, {0.34f, 0.43f}, {0.18f, 0.48f}, {0.16f, 0.50f}, {0.0f, 0.50f}
        };
        BuildLathe(v, i, prof, 20);
        ComputeTangents(v, i);
        if (!UploadMesh(device, MESH_DOME_TANK, v, i)) return false;
    }

    // 4: Hollow Coffee Mug with C-handle
    {
        std::vector<Vertex> v; std::vector<uint32_t> i;
        std::vector<Vec2> prof = {
            {0.0f, -0.50f}, {0.44f, -0.50f}, {0.46f, -0.42f}, {0.46f, 0.46f},
            {0.44f, 0.50f}, {0.39f, 0.50f}, {0.38f, 0.44f}, {0.38f, -0.38f}, {0.0f, -0.38f}
        };
        BuildLathe(v, i, prof, 18);
        // Handle segments
        AppendCylinder(v, i, {0.44f, 0.28f, 0}, {0.66f, 0.22f, 0}, 0.06f, 0.06f, 8);
        AppendCylinder(v, i, {0.66f, 0.22f, 0}, {0.66f, -0.22f, 0}, 0.06f, 0.06f, 8);
        AppendCylinder(v, i, {0.66f, -0.22f, 0}, {0.44f, -0.28f, 0}, 0.06f, 0.06f, 8);
        ComputeTangents(v, i);
        if (!UploadMesh(device, MESH_HOLLOW_MUG, v, i)) return false;
    }

    // 5: 5-Star Office Chair Caster Base (unit span ~1.0m, y in [-0.5, 0.5])
    {
        std::vector<Vertex> v; std::vector<uint32_t> i;
        AppendCylinder(v, i, {0, -0.10f, 0}, {0, 0.50f, 0}, 0.07f, 0.06f, 12);
        for (int k = 0; k < 5; ++k) {
            float ang = k * (2.0f * kPi / 5.0f);
            float cx = std::cos(ang), cz = std::sin(ang);
            Vec3 tip{cx * 0.46f, -0.34f, cz * 0.46f};
            AppendCylinder(v, i, {0, 0.02f, 0}, tip, 0.055f, 0.035f, 8);
            // Caster wheel
            AppendCylinder(v, i, {tip.x - cz * 0.04f, -0.44f, tip.z + cx * 0.04f},
                           {tip.x + cz * 0.04f, -0.44f, tip.z - cx * 0.04f}, 0.06f, 0.06f, 10);
        }
        ComputeTangents(v, i);
        if (!UploadMesh(device, MESH_CASTER_STAR, v, i)) return false;
    }

    // 6: Contoured Ergonomic Chair Cushion (curved waterfall edge + lumbar contour)
    {
        std::vector<Vertex> v; std::vector<uint32_t> i;
        // 5x5 grid with gentle ergonomic dish and curved bevel rim
        AppendBox(v, i, {0, 0.02f, 0}, {0.92f, 0.72f, 0.92f});
        AppendCylinder(v, i, {-0.46f, 0.0f, 0.46f}, {0.46f, 0.0f, 0.46f}, 0.22f, 0.22f, 10);
        AppendCylinder(v, i, {-0.46f, 0.0f, -0.46f}, {0.46f, 0.0f, -0.46f}, 0.18f, 0.18f, 10);
        AppendCylinder(v, i, {-0.46f, 0.0f, -0.46f}, {-0.46f, 0.0f, 0.46f}, 0.18f, 0.18f, 10);
        AppendCylinder(v, i, {0.46f, 0.0f, -0.46f}, {0.46f, 0.0f, 0.46f}, 0.18f, 0.18f, 10);
        ComputeTangents(v, i);
        if (!UploadMesh(device, MESH_CHAIR_CUSHION, v, i)) return false;
    }

    // 7: Contoured Telephone Handset
    {
        std::vector<Vertex> v; std::vector<uint32_t> i;
        AppendCylinder(v, i, {-0.38f, 0.0f, 0}, {0.38f, 0.0f, 0}, 0.14f, 0.14f, 10);
        AppendCylinder(v, i, {-0.44f, -0.18f, 0}, {-0.32f, 0.08f, 0}, 0.22f, 0.16f, 12);
        AppendCylinder(v, i, {0.44f, -0.18f, 0}, {0.32f, 0.08f, 0}, 0.22f, 0.16f, 12);
        ComputeTangents(v, i);
        if (!UploadMesh(device, MESH_HANDSET, v, i)) return false;
    }

    // 8: Toilet Bowl + Pedestal + Tank
    {
        std::vector<Vertex> v; std::vector<uint32_t> i;
        std::vector<Vec2> prof = {
            {0.0f, -0.50f}, {0.30f, -0.50f}, {0.26f, -0.35f}, {0.22f, -0.10f},
            {0.44f, 0.12f}, {0.48f, 0.25f}, {0.48f, 0.30f}, {0.38f, 0.30f},
            {0.34f, 0.12f}, {0.16f, -0.05f}, {0.0f, -0.05f}
        };
        BuildLathe(v, i, prof, 18);
        // Rear cistern tank
        AppendBox(v, i, {0.0f, 0.35f, -0.36f}, {0.68f, 0.56f, 0.28f});
        // Seat ring rim
        AppendBox(v, i, {0.0f, 0.31f, 0.06f}, {0.72f, 0.05f, 0.80f});
        ComputeTangents(v, i);
        if (!UploadMesh(device, MESH_TOILET_BOWL, v, i)) return false;
    }

    // 9: Recessed Sink Basin + Faucet
    {
        std::vector<Vertex> v; std::vector<uint32_t> i;
        std::vector<Vec2> prof = {
            {0.0f, -0.30f}, {0.22f, -0.30f}, {0.45f, 0.15f}, {0.50f, 0.22f},
            {0.50f, 0.26f}, {0.42f, 0.26f}, {0.36f, 0.12f}, {0.16f, -0.22f}, {0.0f, -0.22f}
        };
        BuildLathe(v, i, prof, 18);
        // Gooseneck faucet
        AppendCylinder(v, i, {0.0f, 0.24f, -0.44f}, {0.0f, 0.58f, -0.44f}, 0.045f, 0.04f, 10);
        AppendCylinder(v, i, {0.0f, 0.58f, -0.44f}, {0.0f, 0.54f, -0.18f}, 0.04f, 0.035f, 10);
        ComputeTangents(v, i);
        if (!UploadMesh(device, MESH_SINK_BASIN, v, i)) return false;
    }

    // 10: Dual Fluorescent Tube Troffer Element
    {
        std::vector<Vertex> v; std::vector<uint32_t> i;
        AppendCylinder(v, i, {-0.5f, 0.0f, -0.18f}, {0.5f, 0.0f, -0.18f}, 0.06f, 0.06f, 12);
        AppendCylinder(v, i, {-0.5f, 0.0f,  0.18f}, {0.5f, 0.0f,  0.18f}, 0.06f, 0.06f, 12);
        ComputeTangents(v, i);
        if (!UploadMesh(device, MESH_TROFFER_TUBE, v, i)) return false;
    }

    // 11: Fire Extinguisher Valve & Flared Horn
    {
        std::vector<Vertex> v; std::vector<uint32_t> i;
        AppendCylinder(v, i, {0, -0.1f, 0}, {0, 0.25f, 0}, 0.10f, 0.08f, 10);
        AppendCylinder(v, i, {0, 0.22f, 0}, {0.35f, 0.30f, 0}, 0.04f, 0.035f, 8);
        AppendCylinder(v, i, {-0.15f, 0.12f, 0}, {-0.38f, -0.35f, 0.15f}, 0.045f, 0.045f, 8);
        AppendCylinder(v, i, {-0.38f, -0.35f, 0.15f}, {-0.46f, -0.55f, 0.22f}, 0.06f, 0.14f, 12);
        ComputeTangents(v, i);
        if (!UploadMesh(device, MESH_EXT_HORN, v, i)) return false;
    }

    // 12: Paneled Door Leaf (centered at origin, size 1x1x1)
    {
        std::vector<Vertex> v; std::vector<uint32_t> i;
        // Stiles and rails around two recessed panels
        AppendBox(v, i, {-0.42f, 0.0f, 0.0f}, {0.16f, 1.0f, 1.0f});  // left stile
        AppendBox(v, i, { 0.42f, 0.0f, 0.0f}, {0.16f, 1.0f, 1.0f});  // right stile
        AppendBox(v, i, { 0.0f,  0.44f, 0.0f}, {0.68f, 0.12f, 1.0f}); // top rail
        AppendBox(v, i, { 0.0f,  0.02f, 0.0f}, {0.68f, 0.10f, 1.0f}); // mid rail
        AppendBox(v, i, { 0.0f, -0.43f, 0.0f}, {0.68f, 0.14f, 1.0f}); // bottom rail
        AppendBox(v, i, { 0.0f,  0.22f, 0.0f}, {0.68f, 0.30f, 0.52f}); // upper recessed panel
        AppendBox(v, i, { 0.0f, -0.20f, 0.0f}, {0.68f, 0.32f, 0.52f}); // lower recessed panel
        ComputeTangents(v, i);
        if (!UploadMesh(device, MESH_DOOR_PANEL, v, i)) return false;
    }

    // 13: Door Lever Handle
    {
        std::vector<Vertex> v; std::vector<uint32_t> i;
        AppendCylinder(v, i, {0, 0, -0.5f}, {0, 0, 0.5f}, 0.18f, 0.18f, 12);
        AppendCylinder(v, i, {0, 0, 0.45f}, {-0.55f, 0, 0.45f}, 0.06f, 0.055f, 8);
        AppendCylinder(v, i, {0, 0, -0.45f}, {-0.55f, 0, -0.45f}, 0.06f, 0.055f, 8);
        ComputeTangents(v, i);
        if (!UploadMesh(device, MESH_LEVER_HANDLE, v, i)) return false;
    }

    // 14: Tapered Office Trash Bin with Rim
    {
        std::vector<Vertex> v; std::vector<uint32_t> i;
        std::vector<Vec2> prof = {
            {0.0f, -0.50f}, {0.38f, -0.50f}, {0.48f, 0.46f}, {0.50f, 0.50f},
            {0.44f, 0.50f}, {0.35f, -0.44f}, {0.0f, -0.44f}
        };
        BuildLathe(v, i, prof, 18);
        ComputeTangents(v, i);
        if (!UploadMesh(device, MESH_TRASH_BIN, v, i)) return false;
    }

    // 15: Thin Quad Pane facing +Z in Left-Handed D3D11 (CW front-facing from +Z, un-mirrored UVs)
    {
        std::vector<Vertex> v; std::vector<uint32_t> i;
        AppendQuad(v, i, {-0.5f, -0.5f, 0.0f}, {0.5f, -0.5f, 0.0f}, {0.5f, 0.5f, 0.0f}, {-0.5f, 0.5f, 0.0f},
                   {0, 0, 1}, {1, 1}, {0, 1}, {0, 0}, {1, 0});
        ComputeTangents(v, i);
        if (!UploadMesh(device, MESH_QUAD_PANE, v, i)) return false;
    }

    // 16: Smooth Organic Capsule (y in [-0.5, 0.5], radius ~0.5) for limbs & neck
    {
        std::vector<Vertex> v; std::vector<uint32_t> i;
        std::vector<Vec2> prof = {
            {0.0f, -0.50f}, {0.26f, -0.47f}, {0.44f, -0.40f}, {0.50f, -0.30f},
            {0.48f,  0.00f}, {0.50f,  0.30f}, {0.44f,  0.40f}, {0.26f,  0.47f}, {0.0f, 0.50f}
        };
        BuildLathe(v, i, prof, 16);
        ComputeTangents(v, i);
        if (!UploadMesh(device, MESH_CAPSULE, v, i)) return false;
    }

    // 17: Sculpted Anatomical Torso (wider shoulders, tapered waist, chest/back depth)
    {
        std::vector<Vertex> v; std::vector<uint32_t> i;
        std::vector<Vec2> prof = {
            {0.0f, -0.50f}, {0.38f, -0.48f}, {0.41f, -0.30f}, {0.40f, -0.05f},
            {0.46f,  0.18f}, {0.50f,  0.36f}, {0.44f,  0.45f}, {0.22f,  0.49f}, {0.0f, 0.50f}
        };
        BuildLathe(v, i, prof, 18);
        // Slightly flatten front-back into realistic human ribcage proportions (wide X, thinner Z)
        for (auto& vert : v) {
            vert.pos.z *= 0.62f;
            vert.normal = Normalize({vert.normal.x, vert.normal.y, vert.normal.z / 0.62f});
        }
        ComputeTangents(v, i);
        if (!UploadMesh(device, MESH_CHAR_TORSO, v, i)) return false;
    }

    // 18: Sculpted Human Head (cranium + jaw taper + slight nose bridge)
    {
        std::vector<Vertex> v; std::vector<uint32_t> i;
        std::vector<Vec2> prof = {
            {0.0f, -0.50f}, {0.26f, -0.46f}, {0.37f, -0.32f}, {0.43f, -0.08f},
            {0.46f,  0.14f}, {0.44f,  0.32f}, {0.34f,  0.44f}, {0.18f,  0.49f}, {0.0f, 0.50f}
        };
        BuildLathe(v, i, prof, 18);
        for (auto& vert : v) {
            vert.pos.x *= 0.86f;
            // Subtle jaw/face forward projection on +Z side
            if (vert.pos.z > 0.0f && vert.pos.y < 0.15f && vert.pos.y > -0.38f) {
                vert.pos.z *= 1.12f;
            }
            // Subtle nose ridge
            if (vert.pos.z > 0.30f && std::abs(vert.pos.x) < 0.09f && vert.pos.y > -0.14f && vert.pos.y < 0.10f) {
                vert.pos.z += 0.06f * (1.0f - std::abs(vert.pos.x) / 0.09f);
            }
        }
        ComputeTangents(v, i);
        if (!UploadMesh(device, MESH_CHAR_HEAD, v, i)) return false;
    }

    // 19: Tactical helmet with lowered rear and ear coverage.
    {
        std::vector<Vertex> v; std::vector<uint32_t> i;
        BuildHelmetShell(v, i); ComputeTangents(v, i);
        if (!UploadMesh(device, MESH_TACTICAL_HELMET, v, i)) return false;
    }
    // 20: Curved protective visor/goggle lens.
    {
        std::vector<Vertex> v; std::vector<uint32_t> i;
        BuildVisor(v, i); ComputeTangents(v, i);
        if (!UploadMesh(device, MESH_TACTICAL_VISOR, v, i)) return false;
    }

    return true;
}

} // namespace be
