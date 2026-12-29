#include "world/PoliceStation.h"
#include "game/MissionLocations.h"
#include "graphics/MeshGen.h"
#include "graphics/TextureGen.h"
#include <algorithm>
#include <cmath>

namespace be {

namespace {

constexpr float kWallH = 2.85f;
constexpr float kWallT = 0.18f;

struct Builder {
    StationWorld& world;
    int nextShadowTile = 0;
    std::vector<SceneObject>* target = nullptr;

    void AddPart(MeshId mesh, Vec3 pos, Vec3 scale, Vec3 rotEuler,
                 TexId tex, float uvScale = 1.0f, Vec3 tint = {1, 1, 1}, float alpha = 1.0f,
                 float emissive = 0.0f, float roughBias = 0.0f,
                 bool transparent = false, bool castsShadow = true) {
        XMMATRIX S = XMMatrixScaling(scale.x, scale.y, scale.z);
        XMMATRIX R = XMMatrixRotationRollPitchYaw(rotEuler.x, rotEuler.y, rotEuler.z);
        XMMATRIX T = XMMatrixTranslation(pos.x, pos.y, pos.z);
        XMMATRIX W = S * R * T;

        SceneObject obj{};
        obj.meshId = mesh;
        XMStoreFloat4x4(&obj.gpu.world, W);
        obj.gpu.matData = {static_cast<float>(tex), uvScale, emissive, roughBias};
        obj.gpu.tint = {tint.x, tint.y, tint.z, alpha};
        obj.transparent = transparent;
        obj.castsShadow = castsShadow;

        // Compute world bounds from unit local bounds [-0.5, 0.5] or mesh bounds
        AABB local{{-0.52f, -0.52f, -0.52f}, {0.52f, 0.52f, 0.52f}};
        if (mesh == MESH_QUAD_PANE) local = {{-0.5f, -0.5f, -0.02f}, {0.5f, 0.5f, 0.02f}};
        obj.worldBounds = TransformAABB(local, W);
        (target ? *target : world.objects).push_back(obj);
    }

    void AddCollider(Vec3 minP, Vec3 maxP) {
        world.colliders.push_back({minP, maxP});
    }

    void AddColliderCenter(Vec3 c, Vec3 size) {
        world.colliders.push_back(AABB::FromCenterSize(c, size));
    }

    void AddTransportCollider(Vec3 minP, Vec3 maxP) {
        world.TrackTransportCollider(world.colliders.size());
        AddCollider(minP, maxP);
    }

    // Wall segment along X or Z with baseboard trim
    void AddWallBox(Vec3 minP, Vec3 maxP, TexId tex = TEX_DRYWALL, Vec3 tint = {0.82f, 0.83f, 0.80f}, bool withBaseboard = true) {
        Vec3 c = (minP + maxP) * 0.5f;
        Vec3 s = maxP - minP;
        float uv = std::max(s.x, s.z) * 0.45f;
        AddPart(MESH_UNIT_BOX, c, s, {0, 0, 0}, tex, uv, tint, 1.0f, 0.0f, 0.0f, false, true);
        AddCollider(minP, maxP);

        if (withBaseboard && minP.y < 0.05f && s.y > 0.5f) {
            Vec3 bs = {s.x + 0.02f, 0.11f, s.z + 0.02f};
            AddPart(MESH_UNIT_BOX, {c.x, minP.y + 0.055f, c.z}, bs, {0, 0, 0}, TEX_PLASTIC_DARK, 1.0f, {0.22f, 0.23f, 0.24f}, 1.0f, 0.0f, 0.15f, false, false);
        }
    }

    // Doorway with architrave trim, header, and ajar paneled door + lever handle
    void AddDoorwayZ(float x0, float x1, float z, TexId wallTex, Vec3 wallTint,
                     float openAngleDeg, bool steelDoor = false, bool hasWindow = false) {
        float w = x1 - x0;
        float cx = (x0 + x1) * 0.5f;
        float doorH = 2.15f;
        // Header above door
        AddWallBox({x0, doorH, z - kWallT * 0.5f}, {x1, kWallH, z + kWallT * 0.5f}, wallTex, wallTint, false);

        // Steel/wood door frame jambs
        TexId frameTex = steelDoor ? TEX_PAINTED_STEEL : TEX_PAINTED_STEEL;
        Vec3 frameCol{0.35f, 0.37f, 0.39f};
        AddPart(MESH_BEVEL_BOX, {x0 + 0.03f, doorH * 0.5f, z}, {0.06f, doorH, kWallT + 0.03f}, {0, 0, 0}, frameTex, 1.0f, frameCol);
        AddPart(MESH_BEVEL_BOX, {x1 - 0.03f, doorH * 0.5f, z}, {0.06f, doorH, kWallT + 0.03f}, {0, 0, 0}, frameTex, 1.0f, frameCol);
        AddPart(MESH_BEVEL_BOX, {cx, doorH + 0.03f, z}, {w, 0.06f, kWallT + 0.03f}, {0, 0, 0}, frameTex, 1.0f, frameCol);

        // Door leaf hinged at x0 + 0.06
        float leafW = w - 0.12f;
        float leafH = doorH - 0.04f;
        float rad = XMConvertToRadians(openAngleDeg);
        Vec3 hinge{x0 + 0.06f, 0.0f, z};
        // Local offset of door center from hinge: (+leafW/2, leafH/2, 0) rotated around Y
        float c = std::cos(-rad), s = std::sin(-rad);
        Vec3 leafCenter{hinge.x + c * (leafW * 0.5f), leafH * 0.5f, hinge.z + s * (leafW * 0.5f)};

        TexId leafTex = steelDoor ? TEX_PAINTED_STEEL : TEX_WOOD_LAMINATE;
        Vec3 leafTint = steelDoor ? Vec3{0.44f, 0.47f, 0.50f} : Vec3{0.78f, 0.72f, 0.65f};
        AddPart(MESH_DOOR_PANEL, leafCenter, {leafW, leafH, 0.048f}, {0, rad, 0}, leafTex, 1.0f, leafTint);

        // Stainless kickplate at bottom of door
        Vec3 kickCenter{hinge.x + c * (leafW * 0.5f), 0.14f, hinge.z + s * (leafW * 0.5f)};
        AddPart(MESH_UNIT_BOX, kickCenter, {leafW * 0.96f, 0.24f, 0.052f}, {0, rad, 0}, TEX_STAINLESS_STEEL, 1.0f, {0.82f, 0.84f, 0.86f});

        // Lever handle near far edge
        Vec3 handlePos{hinge.x + c * (leafW - 0.11f), 1.02f, hinge.z + s * (leafW - 0.11f)};
        AddPart(MESH_LEVER_HANDLE, handlePos, {0.14f, 0.09f, 0.13f}, {0, rad, 0}, TEX_STAINLESS_STEEL, 1.0f, {0.9f, 0.9f, 0.92f});

        // Optional door closer bar at top
        Vec3 closerPos{hinge.x + c * (leafW * 0.35f), leafH - 0.10f, hinge.z + s * (leafW * 0.35f)};
        AddPart(MESH_BEVEL_BOX, closerPos, {0.22f, 0.06f, 0.08f}, {0, rad, 0}, TEX_PAINTED_STEEL, 1.0f, {0.4f, 0.4f, 0.42f});

        // If door is open wide (>65 deg), put a thin collider on the open leaf so player can't clip through the open door panel itself
        if (std::abs(openAngleDeg) > 65.0f) {
            Vec3 dMin{std::min(hinge.x, hinge.x + c * leafW) - 0.04f, 0.0f, std::min(hinge.z, hinge.z + s * leafW) - 0.04f};
            Vec3 dMax{std::max(hinge.x, hinge.x + c * leafW) + 0.04f, doorH, std::max(hinge.z, hinge.z + s * leafW) + 0.04f};
            AddCollider(dMin, dMax);
        }
        (void)hasWindow;
    }

    // Door in an X wall. The leaf is open into the room (+X); its hinge is at z0.
    void AddDoorwayX(float x, float z0, float z1, float openAngleDeg) {
        float w = z1 - z0, doorH = 2.15f, leafW = w - 0.12f, leafH = doorH - 0.04f;
        AddWallBox({x - kWallT * 0.5f, doorH, z0}, {x + kWallT * 0.5f, kWallH, z1}, TEX_DRYWALL, {0.82f, 0.83f, 0.80f}, false);
        AddPart(MESH_BEVEL_BOX, {x, doorH * 0.5f, z0 + 0.03f}, {kWallT + 0.03f, doorH, 0.06f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.35f, 0.37f, 0.39f});
        AddPart(MESH_BEVEL_BOX, {x, doorH * 0.5f, z1 - 0.03f}, {kWallT + 0.03f, doorH, 0.06f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.35f, 0.37f, 0.39f});
        AddPart(MESH_BEVEL_BOX, {x, doorH + 0.03f, (z0 + z1) * 0.5f}, {kWallT + 0.03f, 0.06f, w}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.35f, 0.37f, 0.39f});
        float yaw = -XM_PIDIV2 + XMConvertToRadians(openAngleDeg);
        float c = std::cos(yaw), s = -std::sin(yaw);
        Vec3 hinge{x, 0.0f, z0 + 0.06f};
        Vec3 leafCenter{hinge.x + c * leafW * 0.5f, leafH * 0.5f, hinge.z + s * leafW * 0.5f};
        AddPart(MESH_DOOR_PANEL, leafCenter, {leafW, leafH, 0.048f}, {0, yaw, 0}, TEX_WOOD_LAMINATE, 1.0f, {0.73f, 0.68f, 0.61f});
        Vec3 kick{hinge.x + c * leafW * 0.5f, 0.14f, hinge.z + s * leafW * 0.5f};
        AddPart(MESH_UNIT_BOX, kick, {leafW * 0.96f, 0.24f, 0.052f}, {0, yaw, 0}, TEX_STAINLESS_STEEL, 1.0f, {0.82f, 0.84f, 0.86f});
        Vec3 handle{hinge.x + c * (leafW - 0.11f), 1.02f, hinge.z + s * (leafW - 0.11f)};
        AddPart(MESH_LEVER_HANDLE, handle, {0.14f, 0.09f, 0.13f}, {0, yaw, 0}, TEX_STAINLESS_STEEL, 1.0f, {0.90f, 0.90f, 0.92f});
        if (std::abs(openAngleDeg) > 65.0f) {
            AddCollider({std::min(hinge.x, hinge.x + c * leafW) - 0.035f, 0.0f, std::min(hinge.z, hinge.z + s * leafW) - 0.035f},
                        {std::max(hinge.x, hinge.x + c * leafW) + 0.035f, doorH, std::max(hinge.z, hinge.z + s * leafW) + 0.035f});
        }
    }

    // Interior window along Z-wall (span in X)
    void AddWindowWallZ(float x0, float x1, float z, float sillY, float headY, TexId wallTex, Vec3 wallTint) {
        float w = x1 - x0;
        float cx = (x0 + x1) * 0.5f;
        AddWallBox({x0, 0.0f, z - kWallT * 0.5f}, {x1, sillY, z + kWallT * 0.5f}, wallTex, wallTint, true);
        AddWallBox({x0, headY, z - kWallT * 0.5f}, {x1, kWallH, z + kWallT * 0.5f}, wallTex, wallTint, false);
        AddCollider({x0, sillY, z - kWallT * 0.5f}, {x1, headY, z + kWallT * 0.5f});

        // Aluminum mullions & sill
        float winH = headY - sillY;
        AddPart(MESH_BEVEL_BOX, {cx, sillY + 0.025f, z}, {w, 0.05f, kWallT + 0.05f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.32f, 0.34f, 0.36f});
        AddPart(MESH_BEVEL_BOX, {cx, headY - 0.025f, z}, {w, 0.05f, kWallT + 0.04f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.32f, 0.34f, 0.36f});
        AddPart(MESH_BEVEL_BOX, {x0 + 0.03f, sillY + winH * 0.5f, z}, {0.06f, winH, kWallT + 0.03f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.32f, 0.34f, 0.36f});
        AddPart(MESH_BEVEL_BOX, {x1 - 0.03f, sillY + winH * 0.5f, z}, {0.06f, winH, kWallT + 0.03f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.32f, 0.34f, 0.36f});
        // Glass pane
        AddPart(MESH_QUAD_PANE, {cx, sillY + winH * 0.5f, z}, {w - 0.08f, winH - 0.08f, 1.0f}, {0, 0, 0},
                TEX_GLASS_SMUDGE, 1.5f, {0.78f, 0.85f, 0.86f}, 0.22f, 0.0f, 0.0f, true, false);
    }

    // Interior window along X-wall (span in Z)
    void AddWindowWallX(float x, float z0, float z1, float sillY, float headY, TexId wallTex, Vec3 wallTint, bool oneWayMirror = false) {
        float w = z1 - z0;
        float cz = (z0 + z1) * 0.5f;
        AddWallBox({x - kWallT * 0.5f, 0.0f, z0}, {x + kWallT * 0.5f, sillY, z1}, wallTex, wallTint, true);
        AddWallBox({x - kWallT * 0.5f, headY, z0}, {x + kWallT * 0.5f, kWallH, z1}, wallTex, wallTint, false);
        AddCollider({x - kWallT * 0.5f, sillY, z0}, {x + kWallT * 0.5f, headY, z1});

        float winH = headY - sillY;
        AddPart(MESH_BEVEL_BOX, {x, sillY + 0.025f, cz}, {kWallT + 0.05f, 0.05f, w}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.26f, 0.28f, 0.30f});
        AddPart(MESH_BEVEL_BOX, {x, headY - 0.025f, cz}, {kWallT + 0.04f, 0.05f, w}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.26f, 0.28f, 0.30f});
        AddPart(MESH_BEVEL_BOX, {x, sillY + winH * 0.5f, z0 + 0.03f}, {kWallT + 0.03f, winH, 0.06f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.26f, 0.28f, 0.30f});
        AddPart(MESH_BEVEL_BOX, {x, sillY + winH * 0.5f, z1 - 0.03f}, {kWallT + 0.03f, winH, 0.06f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.26f, 0.28f, 0.30f});

        // Rotation Y = -PI/2 makes +Z normal point toward +X (Interview Room side!)
        float rotY = oneWayMirror ? -XM_PIDIV2 : XM_PIDIV2;
        float alpha = oneWayMirror ? -0.85f : 0.22f;
        Vec3 glassTint = oneWayMirror ? Vec3{0.42f, 0.48f, 0.52f} : Vec3{0.78f, 0.85f, 0.86f};
        AddPart(MESH_QUAD_PANE, {x, sillY + winH * 0.5f, cz}, {w - 0.08f, winH - 0.08f, 1.0f}, {0, rotY, 0},
                TEX_GLASS_SMUDGE, 1.5f, glassTint, alpha, 0.0f, 0.0f, true, false);
    }

    void AddFluorescentFixture(Vec3 pos, float yaw, float intensity, Vec3 color, float range,
                               bool castShadow = false, float flickerFreq = 0.0f, float flickerAmp = 0.0f) {
        // Recessed troffer housing + twin glowing tubes
        AddPart(MESH_BEVEL_BOX, {pos.x, kWallH - 0.01f, pos.z}, {1.18f, 0.04f, 0.58f}, {0, yaw, 0},
                TEX_PAINTED_STEEL, 1.0f, {0.72f, 0.74f, 0.76f}, 1.0f, 0.0f, 0.0f, false, false);
        AddPart(MESH_TROFFER_TUBE, {pos.x, kWallH - 0.035f, pos.z}, {1.06f, 0.16f, 0.44f}, {0, yaw, 0},
                TEX_FLUORESCENT, 1.0f, color, 1.0f, 3.2f * (intensity / 2.2f), 0.0f, false, false);

        float c = std::cos(-yaw), s = std::sin(-yaw);
        Vec3 halfAxis{c * 0.45f, 0.0f, s * 0.45f};

        StationLight L{};
        L.posA = {pos.x - halfAxis.x, kWallH - 0.14f, pos.z - halfAxis.z};
        L.posB = {pos.x + halfAxis.x, kWallH - 0.14f, pos.z + halfAxis.z};
        L.range = range;
        L.baseIntensity = intensity;
        L.color = color;
        L.flickerFreq = flickerFreq;
        L.flickerAmp = flickerAmp;
        L.phase = pos.x * 1.7f + pos.z * 2.3f;

        if (castShadow && nextShadowTile < 16) {
            L.shadowTileIdx = nextShadowTile++;
            XMVECTOR eye = XMVectorSet(pos.x, kWallH - 0.10f, pos.z, 1.0f);
            XMVECTOR focus = XMVectorSet(pos.x, 0.0f, pos.z + 0.01f, 1.0f);
            XMVECTOR up = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
            XMMATRIX view = XMMatrixLookAtLH(eye, focus, up);
            XMMATRIX proj = XMMatrixPerspectiveFovLH(XMConvertToRadians(128.0f), 1.0f, 0.12f, range + 1.5f);
            L.lightVP = view * proj;
        }
        world.lights.push_back(L);
    }

    void AddCeilingVent(Vec3 pos) {
        AddPart(MESH_BEVEL_BOX, {pos.x, kWallH - 0.015f, pos.z}, {0.52f, 0.03f, 0.52f}, {0, 0, 0},
                TEX_PAINTED_STEEL, 1.0f, {0.64f, 0.66f, 0.68f}, 1.0f, 0.0f, 0.1f, false, false);
        for (int k = -1; k <= 1; ++k) {
            AddPart(MESH_BEVEL_BOX, {pos.x, kWallH - 0.025f, pos.z + k * 0.11f}, {0.40f, 0.015f, 0.04f}, {0.35f, 0, 0},
                    TEX_PAINTED_STEEL, 1.0f, {0.32f, 0.34f, 0.36f}, 1.0f, 0.0f, 0.0f, false, false);
        }
    }

    // Detailed Ergonomic Office Chair
    void AddOfficeChair(Vec3 pos, float yaw, Vec3 fabricTint = {0.85f, 0.88f, 0.95f}) {
        float c = std::cos(-yaw), s = std::sin(-yaw);
        auto localPt = [&](float lx, float ly, float lz) -> Vec3 {
            return {pos.x + lx * c - lz * s, pos.y + ly, pos.z + lx * s + lz * c};
        };

        // 5-star caster base
        AddPart(MESH_CASTER_STAR, localPt(0, 0.21f, 0), {0.58f, 0.42f, 0.58f}, {0, yaw, 0}, TEX_PLASTIC_DARK, 1.0f, {0.8f, 0.8f, 0.82f});
        // Seat cushion
        AddPart(MESH_CHAIR_CUSHION, localPt(0, 0.46f, 0.02f), {0.48f, 0.08f, 0.46f}, {0, yaw, 0}, TEX_DARK_FABRIC, 1.5f, fabricTint);
        // Spine bracket
        AddPart(MESH_BEVEL_BOX, localPt(0, 0.64f, -0.22f), {0.08f, 0.34f, 0.04f}, {-0.12f, yaw, 0}, TEX_PLASTIC_DARK, 1.0f, {0.75f, 0.75f, 0.75f});
        // Contoured backrest
        AddPart(MESH_CHAIR_CUSHION, localPt(0, 0.76f, -0.21f), {0.44f, 0.42f, 0.07f}, {-0.10f, yaw, 0}, TEX_DARK_FABRIC, 1.5f, fabricTint);
        // Armrests (T-bars)
        for (float side : {-0.26f, 0.26f}) {
            AddPart(MESH_CYLINDER, localPt(side, 0.54f, 0.02f), {0.035f, 0.16f, 0.035f}, {0, yaw, 0}, TEX_PLASTIC_DARK, 1.0f, {0.7f, 0.7f, 0.72f});
            AddPart(MESH_BEVEL_BOX, localPt(side, 0.63f, 0.04f), {0.06f, 0.03f, 0.26f}, {0, yaw, 0}, TEX_PLASTIC_DARK, 1.0f, {0.8f, 0.8f, 0.82f});
        }
        AddColliderCenter({pos.x, pos.y + 0.50f, pos.z}, {0.52f, 0.95f, 0.52f});
    }

    // Detailed Commercial Desk with drawers & monitor/keyboard/phone/clutter
    void AddOfficeDesk(Vec3 pos, float yaw, bool withPhone = true, bool withMug = true, bool withPapers = true, bool personal = false) {
        float c = std::cos(-yaw), s = std::sin(-yaw);
        auto lp = [&](float lx, float ly, float lz) -> Vec3 {
            return {pos.x + lx * c - lz * s, pos.y + ly, pos.z + lx * s + lz * c};
        };

        // Tabletop (1.50m x 0.76m x 0.045m at y=0.74)
        AddPart(MESH_BEVEL_BOX, lp(0, 0.74f, 0), {1.50f, 0.045f, 0.76f}, {0, yaw, 0}, TEX_WOOD_LAMINATE, 1.6f, {0.88f, 0.84f, 0.78f});
        // Modesty panel
        AddPart(MESH_BEVEL_BOX, lp(0, 0.48f, -0.32f), {1.38f, 0.46f, 0.03f}, {0, yaw, 0}, TEX_PAINTED_STEEL, 1.0f, {0.42f, 0.44f, 0.46f});
        // Left steel leg frame
        AddPart(MESH_CYLINDER, lp(-0.68f, 0.36f, -0.30f), {0.04f, 0.72f, 0.04f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.35f, 0.36f, 0.38f});
        AddPart(MESH_CYLINDER, lp(-0.68f, 0.36f,  0.30f), {0.04f, 0.72f, 0.04f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.35f, 0.36f, 0.38f});
        AddPart(MESH_BEVEL_BOX, lp(-0.68f, 0.03f, 0.0f), {0.05f, 0.04f, 0.66f}, {0, yaw, 0}, TEX_PAINTED_STEEL, 1.0f, {0.35f, 0.36f, 0.38f});

        // Right drawer pedestal (3 beveled drawers + handles)
        AddPart(MESH_BEVEL_BOX, lp(0.50f, 0.36f, 0.0f), {0.44f, 0.70f, 0.68f}, {0, yaw, 0}, TEX_PAINTED_STEEL, 1.0f, {0.46f, 0.48f, 0.50f});
        for (int d = 0; d < 3; ++d) {
            float dy = 0.16f + d * 0.21f;
            AddPart(MESH_BEVEL_BOX, lp(0.50f, dy, 0.345f), {0.40f, 0.18f, 0.02f}, {0, yaw, 0}, TEX_PAINTED_STEEL, 1.0f, {0.52f, 0.54f, 0.56f});
            AddPart(MESH_BEVEL_BOX, lp(0.50f, dy + 0.03f, 0.362f), {0.14f, 0.018f, 0.018f}, {0, yaw, 0}, TEX_STAINLESS_STEEL, 1.0f, {0.85f, 0.85f, 0.88f});
        }

        // Desktop PC Setup (Monitor + stand + tower + keyboard + mouse)
        // Monitor stand & screen facing +Z (person sits at +Z looking -Z, wait: drawers face +Z so person sits at +Z!)
        AddPart(MESH_BEVEL_BOX, lp(-0.08f, 0.775f, -0.18f), {0.22f, 0.02f, 0.16f}, {0, yaw, 0}, TEX_PLASTIC_DARK, 1.0f, {0.9f, 0.9f, 0.9f});
        AddPart(MESH_CYLINDER, lp(-0.08f, 0.88f, -0.22f), {0.045f, 0.20f, 0.045f}, {0, yaw, 0}, TEX_PLASTIC_DARK, 1.0f, {0.85f, 0.85f, 0.85f});
        // Monitor bezel
        AddPart(MESH_BEVEL_BOX, lp(-0.08f, 1.01f, -0.17f), {0.54f, 0.34f, 0.035f}, {0, yaw, 0}, TEX_PLASTIC_DARK, 1.0f, {0.9f, 0.9f, 0.9f});
        // Glowing CAD Screen
        AddPart(MESH_QUAD_PANE, lp(-0.08f, 1.01f, -0.151f), {0.50f, 0.30f, 1.0f}, {0, yaw, 0},
                TEX_MONITOR_UI, 1.0f, {0.95f, 0.98f, 1.0f}, 1.0f, 0.95f, 0.0f, false, false);

        // PC Tower on floor/desk edge
        AddPart(MESH_BEVEL_BOX, lp(-0.56f, 0.23f, 0.02f), {0.19f, 0.44f, 0.42f}, {0, yaw, 0}, TEX_PLASTIC_DARK, 1.0f, {0.85f, 0.86f, 0.88f});
        // Keyboard & Mouse
        AddPart(MESH_BEVEL_BOX, lp(-0.08f, 0.773f, 0.10f), {0.42f, 0.018f, 0.14f}, {0.06f, yaw, 0}, TEX_PLASTIC_DARK, 1.0f, {0.92f, 0.92f, 0.92f});
        AddPart(MESH_BEVEL_BOX, lp(0.22f, 0.773f, 0.11f), {0.065f, 0.025f, 0.105f}, {0, yaw, 0}, TEX_PLASTIC_DARK, 1.0f, {0.88f, 0.88f, 0.88f});

        if (withPhone) {
            AddTelephone(lp(-0.52f, 0.765f, -0.08f), yaw + 0.25f);
        }
        if (withMug) {
            AddPart(MESH_HOLLOW_MUG, lp(0.36f, 0.815f, 0.08f), {0.085f, 0.10f, 0.085f}, {0, yaw + 0.8f, 0},
                    TEX_CERAMIC_TILE, 1.0f, {0.72f, 0.70f, 0.66f});
        }
        if (withPapers) {
            AddPaperStack(lp(0.46f, 0.765f, -0.14f), yaw - 0.18f, 3);
            AddPaperStack(lp(-0.34f, 0.765f, 0.16f), yaw + 0.12f, 2);
        }
        // Under-desk trash bin
        AddPart(MESH_TRASH_BIN, lp(-0.35f, 0.17f, 0.08f), {0.26f, 0.34f, 0.26f}, {0, 0, 0}, TEX_PLASTIC_DARK, 1.0f, {0.72f, 0.72f, 0.74f});

        if (personal) {
            // Real keyboard keys, mouse buttons, telephone keypad and small personal accessories.
            for (int row = 0; row < 4; ++row) {
                for (int col = 0; col < 11; ++col) {
                    if (row == 3 && col > 7) continue;
                    AddPart(MESH_BEVEL_BOX, lp(-0.245f + col * 0.032f, 0.787f, 0.055f + row * 0.028f),
                            {0.025f, 0.008f, 0.020f}, {0, yaw, 0}, TEX_PLASTIC_DARK, 1.0f, {0.40f, 0.42f, 0.44f}, 1.0f, 0, 0, false, false);
                }
            }
            AddPart(MESH_BEVEL_BOX, lp(-0.10f, 0.788f, 0.153f), {0.12f, 0.008f, 0.018f}, {0, yaw, 0}, TEX_PLASTIC_DARK, 1.0f, {0.42f, 0.44f, 0.46f}, 1, 0, 0, false, false);
            AddPart(MESH_BEVEL_BOX, lp(0.22f, 0.788f, 0.11f), {0.002f, 0.002f, 0.037f}, {0, yaw, 0}, TEX_PLASTIC_DARK, 1.0f, {0.25f, 0.27f, 0.29f}, 1, 0, 0, false, false);
            AddPart(MESH_CYLINDER, lp(0.22f, 0.792f, 0.085f), {0.008f, 0.004f, 0.008f}, {0, 0, 0}, TEX_PLASTIC_DARK, 1.0f, {0.28f, 0.30f, 0.32f}, 1, 0, 0, false, false);
            for (int row = 0; row < 4; ++row) for (int col = 0; col < 3; ++col) {
                AddPart(MESH_BEVEL_BOX, lp(-0.51f + col * 0.026f, 0.809f, -0.06f + row * 0.025f), {0.018f, 0.005f, 0.017f}, {0, yaw, 0}, TEX_PLASTIC_DARK, 1.0f, {0.52f, 0.54f, 0.55f}, 1, 0, 0, false, false);
            }
            AddPart(MESH_BEVEL_BOX, lp(-0.49f, 0.811f, -0.115f), {0.075f, 0.005f, 0.025f}, {0, yaw, 0}, TEX_MONITOR_UI, 1.0f, {0.35f, 0.55f, 0.65f}, 1, 0.15f, 0, false, false);
            AddPart(MESH_HOLLOW_MUG, lp(0.53f, 0.82f, 0.20f), {0.075f, 0.11f, 0.075f}, {0, yaw, 0}, TEX_CERAMIC_TILE, 1.0f, {0.42f, 0.45f, 0.49f});
            for (int p = 0; p < 3; ++p) {
                AddPart(MESH_CYLINDER, lp(0.51f + p * 0.016f, 0.88f + p * 0.008f, 0.20f), {0.007f, 0.14f, 0.007f}, {0.08f * (p - 1), yaw, 0.10f * (p - 1)}, TEX_PLASTIC_DARK, 1.0f, p == 1 ? Vec3{0.70f, 0.32f, 0.23f} : Vec3{0.25f, 0.30f, 0.38f}, 1, 0, 0, false, false);
            }
            AddPaperStack(lp(0.42f, 0.77f, -0.18f), yaw - 0.12f, 3);
            AddPart(MESH_BEVEL_BOX, lp(0.43f, 0.80f, -0.20f), {0.25f, 0.025f, 0.30f}, {0, yaw - 0.12f, 0}, TEX_CARDBOARD, 1.0f, {0.83f, 0.68f, 0.43f});
            AddPart(MESH_BEVEL_BOX, lp(0.43f, 0.815f, -0.33f), {0.09f, 0.006f, 0.04f}, {0, yaw - 0.12f, 0}, TEX_PAPER_DOCS, 1.0f, {0.95f, 0.95f, 0.92f}, 1, 0, 0, false, false);
            AddPart(MESH_BEVEL_BOX, lp(-0.32f, 0.785f, 0.22f), {0.14f, 0.008f, 0.012f}, {0, yaw - 0.35f, 0}, TEX_PLASTIC_DARK, 1.0f, {0.22f, 0.27f, 0.34f}, 1, 0, 0, false, false);
            AddPart(MESH_BEVEL_BOX, lp(-0.32f, 0.78f, 0.26f), {0.22f, 0.012f, 0.065f}, {0, yaw, 0}, TEX_WOOD_LAMINATE, 1.0f, {0.50f, 0.42f, 0.31f});
            AddPart(MESH_QUAD_PANE, lp(-0.32f, 0.787f, 0.26f), {0.20f, 0.055f, 1.0f}, {-XM_PIDIV2, yaw, 0}, TEX_OFFICE_NAME, 1.0f, {0.95f, 0.95f, 0.94f}, 1, 0, 0, false, false);
        }

        // Existing desks retain their original colliders; the personal desk has usable knee space.
        XMMATRIX W = XMMatrixRotationY(yaw) * XMMatrixTranslation(pos.x, pos.y, pos.z);
        if (personal) {
            world.colliders.push_back(TransformAABB({{-0.75f, 0.715f, -0.38f}, {0.75f, 1.18f, 0.38f}}, W));
            world.colliders.push_back(TransformAABB({{0.28f, 0.0f, -0.34f}, {0.72f, 0.72f, 0.34f}}, W));
            world.colliders.push_back(TransformAABB({{-0.66f, 0.0f, -0.20f}, {-0.46f, 0.45f, 0.23f}}, W));
            world.colliders.push_back(TransformAABB({{-0.71f, 0.0f, -0.33f}, {-0.65f, 0.72f, 0.33f}}, W));
        } else {
            AABB local{{-0.75f, 0.0f, -0.38f}, {0.75f, 1.18f, 0.38f}};
            world.colliders.push_back(TransformAABB(local, W));
        }
    }

    void AddTelephone(Vec3 pos, float yaw) {
        AddPart(MESH_BEVEL_BOX, {pos.x, pos.y + 0.032f, pos.z}, {0.19f, 0.055f, 0.21f}, {0.15f, yaw, 0}, TEX_PLASTIC_DARK, 1.0f, {0.82f, 0.82f, 0.84f});
        AddPart(MESH_HANDSET, {pos.x - 0.04f, pos.y + 0.072f, pos.z}, {0.18f, 0.05f, 0.055f}, {0, yaw + XM_PIDIV2, 0}, TEX_PLASTIC_DARK, 1.0f, {0.9f, 0.9f, 0.92f});
    }

    void AddPaperStack(Vec3 pos, float yaw, int sheets) {
        // Manila folder base
        AddPart(MESH_BEVEL_BOX, {pos.x, pos.y + 0.008f, pos.z}, {0.24f, 0.012f, 0.31f}, {0, yaw, 0},
                TEX_CARDBOARD, 1.0f, {0.95f, 0.86f, 0.65f});
        for (int i = 0; i < sheets; ++i) {
            AddPart(MESH_BEVEL_BOX, {pos.x + (i - 1) * 0.008f, pos.y + 0.016f + i * 0.005f, pos.z},
                    {0.21f, 0.005f, 0.28f}, {0, yaw + (i - 1) * 0.08f, 0},
                    TEX_PAPER_DOCS, 1.0f, {0.94f, 0.93f, 0.89f}, 1.0f, 0.0f, 0.0f, false, false);
        }
    }

    void AddFilingCabinet(Vec3 pos, float yaw) {
        float c = std::cos(-yaw), s = std::sin(-yaw);
        auto lp = [&](float lx, float ly, float lz) -> Vec3 {
            return {pos.x + lx * c - lz * s, pos.y + ly, pos.z + lx * s + lz * c};
        };
        AddPart(MESH_BEVEL_BOX, lp(0, 0.68f, 0), {0.48f, 1.36f, 0.64f}, {0, yaw, 0}, TEX_PAINTED_STEEL, 1.2f, {0.62f, 0.65f, 0.62f});
        for (int d = 0; d < 4; ++d) {
            float dy = 0.19f + d * 0.32f;
            AddPart(MESH_BEVEL_BOX, lp(0, dy, 0.322f), {0.43f, 0.28f, 0.02f}, {0, yaw, 0}, TEX_PAINTED_STEEL, 1.0f, {0.68f, 0.71f, 0.68f});
            AddPart(MESH_BEVEL_BOX, lp(0, dy + 0.02f, 0.336f), {0.14f, 0.02f, 0.02f}, {0, yaw, 0}, TEX_STAINLESS_STEEL, 1.0f, {0.88f, 0.88f, 0.90f});
            AddPart(MESH_BEVEL_BOX, lp(0, dy + 0.08f, 0.334f), {0.09f, 0.045f, 0.01f}, {0, yaw, 0}, TEX_PAPER_DOCS, 0.5f, {0.9f, 0.9f, 0.88f});
        }
        AABB local{{-0.25f, 0.0f, -0.33f}, {0.25f, 1.36f, 0.33f}};
        world.colliders.push_back(TransformAABB(local, XMMatrixRotationY(yaw) * XMMatrixTranslation(pos.x, pos.y, pos.z)));
    }

    void AddFireExtinguisher(Vec3 pos, float yaw) {
        float c = std::cos(-yaw), s = std::sin(-yaw);
        auto lp = [&](float lx, float ly, float lz) -> Vec3 {
            return {pos.x + lx * c - lz * s, pos.y + ly, pos.z + lx * s + lz * c};
        };
        // Wall bracket
        AddPart(MESH_BEVEL_BOX, lp(0, 0.0f, -0.09f), {0.16f, 0.42f, 0.03f}, {0, yaw, 0}, TEX_PAINTED_STEEL, 1.0f, {0.25f, 0.25f, 0.27f});
        // Red cylinder tank
        AddPart(MESH_DOME_TANK, lp(0, 0.0f, 0.0f), {0.17f, 0.48f, 0.17f}, {0, yaw, 0}, TEX_FIRE_EXT, 1.0f, {0.95f, 0.95f, 0.95f});
        // Valve & horn
        AddPart(MESH_EXT_HORN, lp(0, 0.27f, 0.0f), {0.18f, 0.20f, 0.18f}, {0, yaw, 0}, TEX_PLASTIC_DARK, 1.0f, {0.8f, 0.8f, 0.8f});
    }

    void AddExitSign(Vec3 pos, float yaw) {
        AddPart(MESH_BEVEL_BOX, pos, {0.42f, 0.20f, 0.07f}, {0, yaw, 0}, TEX_PLASTIC_DARK, 1.0f, {0.75f, 0.75f, 0.75f}, 1.0f, 0.0f, 0.0f, false, false);
        float c = std::cos(yaw), s = std::sin(yaw);
        AddPart(MESH_QUAD_PANE, {pos.x + s * 0.037f, pos.y, pos.z + c * 0.037f}, {0.37f, 0.16f, 1.0f}, {0, yaw, 0},
                TEX_SIGN_EXIT, 1.0f, {1.0f, 0.95f, 0.95f}, 1.0f, 2.2f, 0.0f, false, false);

        StationLight L{};
        L.posA = {pos.x + s * 0.14f, pos.y, pos.z + c * 0.14f};
        L.posB = L.posA;
        L.range = 3.2f;
        L.baseIntensity = 0.35f;
        L.color = {0.95f, 0.22f, 0.18f};
        world.lights.push_back(L);
    }

    void AddWallPoster(Vec3 pos, float yaw, float w, float h, TexId tex, bool framed = true) {
        float c = std::cos(yaw), s = std::sin(yaw);
        if (framed) {
            AddPart(MESH_BEVEL_BOX, pos, {w + 0.06f, h + 0.06f, 0.035f}, {0, yaw, 0}, TEX_WOOD_LAMINATE, 1.0f, {0.38f, 0.32f, 0.26f}, 1.0f, 0.0f, 0.0f, false, false);
        }
        AddPart(MESH_QUAD_PANE, {pos.x + s * 0.020f, pos.y, pos.z + c * 0.020f}, {w, h, 1.0f}, {0, yaw, 0},
                tex, 1.0f, {0.96f, 0.96f, 0.94f}, 1.0f, 0.0f, 0.0f, false, false);
    }

    void AddWallClock(Vec3 pos, float yaw) {
        float c = std::cos(yaw), s = std::sin(yaw);
        AddPart(MESH_CYLINDER, pos, {0.36f, 0.055f, 0.36f}, {XM_PIDIV2, yaw, 0}, TEX_PLASTIC_DARK, 1.0f, {0.8f, 0.8f, 0.82f}, 1.0f, 0.0f, 0.0f, false, false);
        AddPart(MESH_QUAD_PANE, {pos.x + s * 0.030f, pos.y, pos.z + c * 0.030f}, {0.30f, 0.30f, 1.0f}, {0, yaw, 0},
                TEX_CLOCK_FACE, 1.0f, {0.96f, 0.96f, 0.94f}, 1.0f, 0.0f, 0.0f, false, false);
    }

    void AddElectricalPanel(Vec3 pos, float yaw) {
        float c = std::cos(yaw), s = std::sin(yaw);
        AddPart(MESH_BEVEL_BOX, pos, {0.58f, 0.82f, 0.11f}, {0, yaw, 0}, TEX_PAINTED_STEEL, 1.0f, {0.58f, 0.62f, 0.64f});
        AddPart(MESH_QUAD_PANE, {pos.x + s * 0.058f, pos.y, pos.z + c * 0.058f}, {0.54f, 0.78f, 1.0f}, {0, yaw, 0},
                TEX_ELEC_PANEL, 1.0f, {0.95f, 0.95f, 0.95f});
    }

    void AddShelvingRack(Vec3 pos, float yaw, float width = 1.35f, float height = 2.05f, float depth = 0.50f, bool withBoxes = true) {
        float c = std::cos(-yaw), s = std::sin(-yaw);
        auto lp = [&](float lx, float ly, float lz) -> Vec3 {
            return {pos.x + lx * c - lz * s, pos.y + ly, pos.z + lx * s + lz * c};
        };
        float hx = width * 0.5f - 0.03f;
        float hz = depth * 0.5f - 0.03f;
        for (float sx : {-hx, hx}) {
            for (float sz : {-hz, hz}) {
                AddPart(MESH_BEVEL_BOX, lp(sx, height * 0.5f, sz), {0.045f, height, 0.045f}, {0, yaw, 0}, TEX_PAINTED_STEEL, 1.0f, {0.42f, 0.44f, 0.46f});
            }
        }
        float shelfHeights[4] = {0.14f, 0.72f, 1.30f, 1.88f};
        for (int i = 0; i < 4; ++i) {
            AddPart(MESH_BEVEL_BOX, lp(0, shelfHeights[i], 0), {width, 0.03f, depth}, {0, yaw, 0}, TEX_WOOD_LAMINATE, 1.2f, {0.72f, 0.68f, 0.62f});
            if (withBoxes && i < 3) {
                AddPart(MESH_BEVEL_BOX, lp(-width * 0.24f, shelfHeights[i] + 0.16f, 0.0f), {0.38f, 0.28f, 0.34f}, {0, yaw + 0.06f, 0},
                        TEX_CARDBOARD, 1.0f, {0.95f, 0.92f, 0.88f});
                AddPart(MESH_BEVEL_BOX, lp(width * 0.22f, shelfHeights[i] + 0.15f, 0.01f), {0.36f, 0.26f, 0.34f}, {0, yaw - 0.08f, 0},
                        (i == 1) ? TEX_PLASTIC_DARK : TEX_CARDBOARD, 1.0f, (i == 1) ? Vec3{0.35f, 0.42f, 0.52f} : Vec3{0.92f, 0.90f, 0.85f});
            }
        }
        AABB local{{-width * 0.5f, 0.0f, -depth * 0.5f}, {width * 0.5f, height, depth * 0.5f}};
        world.colliders.push_back(TransformAABB(local, XMMatrixRotationY(yaw) * XMMatrixTranslation(pos.x, pos.y, pos.z)));
    }

    void AddElevatorLobby() {
        const Vec3 steel{0.48f, 0.53f, 0.57f}, dark{0.16f, 0.20f, 0.23f};
        AddPart(MESH_UNIT_BOX, {9.0f, -0.05f, -8.25f}, {3.0f, 0.10f, 1.50f}, {}, TEX_VCT_FLOOR, 2.0f, {0.72f, 0.76f, 0.78f}, 1, 0, 0, false, false);
        AddPart(MESH_UNIT_BOX, {9.0f, 2.86f, -8.25f}, {3.0f, 0.10f, 1.50f}, {}, TEX_CEILING_TILE, 2.0f, {0.80f, 0.83f, 0.85f}, 1, 0, 0, false, false);
        AddWallBox({7.50f, 0, -9.0f}, {7.68f, 2.85f, -7.50f}, TEX_CMU_BLOCK, {0.62f, 0.67f, 0.68f});
        AddWallBox({10.32f, 0, -9.0f}, {10.50f, 2.85f, -7.50f}, TEX_CMU_BLOCK, {0.62f, 0.67f, 0.68f});
        AddPart(MESH_BEVEL_BOX, {7.76f, 1.10f, -8.95f}, {0.16f, 2.20f, 0.22f}, {}, TEX_STAINLESS_STEEL, 1, steel);
        AddPart(MESH_BEVEL_BOX, {10.24f, 1.10f, -8.95f}, {0.16f, 2.20f, 0.22f}, {}, TEX_STAINLESS_STEEL, 1, steel);
        AddPart(MESH_BEVEL_BOX, {9.0f, 2.26f, -8.95f}, {2.65f, 0.18f, 0.22f}, {}, TEX_STAINLESS_STEEL, 1, steel);
        AddWallPoster({9.0f, 2.45f, -8.80f}, 0.0f, 1.10f, 0.32f, TEX_ELEVATOR_SIGN, true);
        AddCollider({7.68f, 0, -9.08f}, {7.84f, 2.3f, -8.82f});
        AddCollider({10.16f, 0, -9.08f}, {10.32f, 2.3f, -8.82f});

        // Shaft walls and rails remain visible through the rear of the moving cab.
        AddPart(MESH_UNIT_BOX, {7.56f, -3.0f, -10.55f}, {0.14f, 12.0f, 3.10f}, {}, TEX_CMU_BLOCK, 4.0f, {0.42f, 0.48f, 0.51f});
        AddPart(MESH_UNIT_BOX, {10.44f, -3.0f, -10.55f}, {0.14f, 12.0f, 3.10f}, {}, TEX_CMU_BLOCK, 4.0f, {0.42f, 0.48f, 0.51f});
        AddPart(MESH_UNIT_BOX, {9.0f, -3.0f, -11.88f}, {3.0f, 12.0f, 0.18f}, {}, TEX_CMU_BLOCK, 4.0f, {0.35f, 0.40f, 0.45f});
        AddCollider({7.49f, -9.0f, -12.0f}, {7.65f, 3.0f, -8.95f});
        AddCollider({10.35f, -9.0f, -12.0f}, {10.51f, 3.0f, -8.95f});
        AddCollider({7.49f, -9.0f, -12.0f}, {10.51f, 3.0f, -11.78f});
        for (float x : {7.88f, 10.12f}) {
            AddPart(MESH_BEVEL_BOX, {x, -3.0f, -11.58f}, {0.08f, 12.0f, 0.10f}, {}, TEX_STAINLESS_STEEL, 1, {0.52f, 0.58f, 0.62f});
            AddPart(MESH_BEVEL_BOX, {x, -3.0f, -11.46f}, {0.035f, 12.0f, 0.035f}, {}, TEX_PLASTIC_DARK, 1, dark);
        }
        for (float y = -8.0f; y <= 2.0f; y += 1.25f) {
            AddPart(MESH_BEVEL_BOX, {9.0f, y, -11.62f}, {2.30f, 0.09f, 0.10f}, {}, TEX_PAINTED_STEEL, 1, {0.24f, 0.30f, 0.34f});
            AddPart(MESH_BEVEL_BOX, {9.0f, y + 0.18f, -11.56f}, {0.18f, 0.07f, 0.04f}, {}, TEX_FLUORESCENT, 1, {0.95f, 0.55f, 0.14f}, 1, 1.8f, 0, false, false);
        }
        for (float y : {1.85f, -6.15f}) {
            StationLight light{};
            light.posA = {9.0f, y, -8.25f}; light.posB = light.posA;
            light.range = 6.5f; light.baseIntensity = 2.2f; light.color = {0.76f, 0.87f, 0.95f};
            world.lights.push_back(light);
        }
        StationLight cab{}; cab.posA = {8.65f, 2.35f, -10.10f}; cab.posB = {9.35f, 2.35f, -10.10f};
        cab.range = 6.0f; cab.baseIntensity = 3.6f; cab.color = {0.82f, 0.90f, 1.0f};
        world.TrackElevatorLight(world.lights.size()); world.lights.push_back(cab);
    }

    void AddBasement() {
        const float y = mission::kBasementY;
        const Vec3 steel{0.42f, 0.49f, 0.54f}, dark{0.10f, 0.14f, 0.18f};
        const float minX = mission::kBasementMinX, maxX = mission::kBasementMaxX;
        const float minZ = mission::kBasementMinZ, maxZ = mission::kBasementMaxZ;
        // The shaft is a true opening: a solid slab over the moving cab used to appear to rise across the camera.
        auto slab = [&](float x0, float x1, float z0, float z1, float height, float thickness, TexId tex, float uv, Vec3 tint) {
            AddPart(MESH_UNIT_BOX, {(x0 + x1) * 0.5f, height, (z0 + z1) * 0.5f}, {x1 - x0, thickness, z1 - z0}, {}, tex, uv, tint, 1, 0, 0, false, false);
        };
        constexpr float shaftX0 = 7.50f, shaftX1 = 10.50f, shaftZ = -8.88f;
        for (int floor = 0; floor < 2; ++floor) {
            float height = floor == 0 ? y - 0.08f : y + 4.65f, thickness = floor == 0 ? 0.16f : 0.18f;
            TexId tex = floor == 0 ? TEX_CONCRETE : TEX_CEILING_TILE;
            Vec3 tint = floor == 0 ? Vec3{0.68f, 0.71f, 0.72f} : Vec3{0.61f, 0.66f, 0.70f};
            float uv = floor == 0 ? 12.0f : 9.0f;
            slab(minX, shaftX0, minZ, maxZ, height, thickness, tex, uv, tint);
            slab(shaftX1, maxX, minZ, maxZ, height, thickness, tex, uv, tint);
            slab(shaftX0, shaftX1, shaftZ, maxZ, height, thickness, tex, uv, tint);
        }
        slab(shaftX0, shaftX1, minZ, shaftZ, y - 0.36f, 0.14f, TEX_CONCRETE, 3.0f, {0.30f, 0.35f, 0.38f});
        AddWallBox({minX, y, minZ}, {minX + 0.22f, y + 4.60f, maxZ}, TEX_CMU_BLOCK, {0.58f, 0.63f, 0.66f});
        AddWallBox({maxX - 0.22f, y, minZ}, {maxX, y + 4.60f, maxZ}, TEX_CMU_BLOCK, {0.58f, 0.63f, 0.66f});
        AddWallBox({minX, y, -9.0f}, {7.90f, y + 4.60f, -8.82f}, TEX_CMU_BLOCK, {0.55f, 0.61f, 0.65f});
        AddWallBox({10.10f, y, -9.0f}, {maxX, y + 4.60f, -8.82f}, TEX_CMU_BLOCK, {0.55f, 0.61f, 0.65f});
        AddWallBox({7.90f, y + 2.20f, -9.0f}, {10.10f, y + 4.60f, -8.82f}, TEX_CMU_BLOCK, {0.55f, 0.61f, 0.65f}, false);
        // The rear service passage is open to the lift, but sealed at its far end.
        AddWallBox({minX, y, minZ}, {maxX, y + 4.60f, minZ + 0.20f}, TEX_CMU_BLOCK, {0.52f, 0.58f, 0.62f});
        AddWallBox({minX, y, maxZ - 0.22f}, {9.0f - mission::kGarageGateWidth * 0.5f, y + 4.60f, maxZ}, TEX_CMU_BLOCK, {0.56f, 0.62f, 0.65f});
        AddWallBox({9.0f + mission::kGarageGateWidth * 0.5f, y, maxZ - 0.22f}, {maxX, y + 4.60f, maxZ}, TEX_CMU_BLOCK, {0.56f, 0.62f, 0.65f});
        AddWallBox({9.0f - mission::kGarageGateWidth * 0.5f, y + mission::kGarageGateHeight, maxZ - 0.22f},
                   {9.0f + mission::kGarageGateWidth * 0.5f, y + 4.60f, maxZ}, TEX_CMU_BLOCK, {0.56f, 0.62f, 0.65f}, false);
        AddWallPoster({12.20f, y + 2.15f, -8.79f}, 0.0f, 1.65f, 0.60f, TEX_SWAT_SIGN, true);
        AddWallPoster({6.45f, y + 2.15f, -8.79f}, 0.0f, 1.15f, 0.46f, TEX_ELEVATOR_SIGN, true);
        for (float x : {7.20f, 10.80f}) {
            AddPart(MESH_UNIT_BOX, {x, y + 0.012f, -6.30f}, {0.07f, 0.024f, 4.60f}, {}, TEX_PAINTED_STEEL, 1, {0.95f, 0.70f, 0.12f}, 1, 0.18f, 0, false, false);
            for (float z : {-7.85f, -6.45f, -5.05f}) AddPart(MESH_UNIT_BOX, {x, y + 0.014f, z}, {0.45f, 0.025f, 0.06f}, {}, TEX_PAINTED_STEEL, 1, {0.95f, 0.70f, 0.12f}, 1, 0.18f, 0, false, false);
        }
        for (const Vec3& pos : {Vec3{7.15f, y + 3.25f, -6.8f}, Vec3{11.65f, y + 3.25f, -6.8f}, Vec3{9.0f, y + 3.25f, -3.0f}}) {
            AddPart(MESH_BEVEL_BOX, pos, {1.20f, 0.10f, 0.48f}, {}, TEX_PAINTED_STEEL, 1, steel, 1, 0, 0, false, false);
            AddPart(MESH_TROFFER_TUBE, {pos.x, pos.y - 0.06f, pos.z}, {1.05f, 0.15f, 0.38f}, {}, TEX_FLUORESCENT, 1, {0.77f, 0.89f, 1.0f}, 1, 3.0f, 0, false, false);
            StationLight light{}; light.posA = {pos.x - 0.45f, pos.y - 0.12f, pos.z}; light.posB = {pos.x + 0.45f, pos.y - 0.12f, pos.z};
            light.range = 8.0f; light.baseIntensity = 3.0f; light.color = {0.80f, 0.90f, 1.0f};
            if (nextShadowTile < 16) {
                light.shadowTileIdx = nextShadowTile++;
                XMVECTOR eye = XMVectorSet(pos.x, pos.y - 0.10f, pos.z, 1.0f);
                XMVECTOR focus = XMVectorSet(pos.x, y, pos.z + 0.01f, 1.0f);
                XMMATRIX view = XMMatrixLookAtLH(eye, focus, XMVectorSet(0, 0, 1, 0));
                light.lightVP = view * XMMatrixPerspectiveFovLH(XMConvertToRadians(128.0f), 1.0f, 0.12f, light.range + 1.5f);
            }
            world.lights.push_back(light);
        }

        // Armory locker, facing west into the room.
        AddPart(MESH_BEVEL_BOX, {13.66f, y + 1.10f, -5.35f}, {0.22f, 2.20f, 1.22f}, {}, TEX_PAINTED_STEEL, 1, steel);
        for (float z : {-5.96f, -4.74f}) AddPart(MESH_BEVEL_BOX, {13.30f, y + 1.10f, z}, {0.62f, 2.20f, 0.08f}, {}, TEX_PAINTED_STEEL, 1, dark);
        AddPart(MESH_BEVEL_BOX, {13.32f, y + 2.18f, -5.35f}, {0.62f, 0.08f, 1.22f}, {}, TEX_STAINLESS_STEEL, 1, steel);
        AddPart(MESH_BEVEL_BOX, {13.32f, y + 0.08f, -5.35f}, {0.62f, 0.08f, 1.22f}, {}, TEX_STAINLESS_STEEL, 1, steel);
        AddPart(MESH_BEVEL_BOX, {13.30f, y + 0.75f, -5.35f}, {0.60f, 0.06f, 1.10f}, {}, TEX_PAINTED_STEEL, 1, steel);
        AddWallPoster({13.27f, y + 1.88f, -5.35f}, -XM_PIDIV2, 0.82f, 0.26f, TEX_LOCKER_SIGN, true);
        AddPart(MESH_BEVEL_BOX, {12.92f, y + 1.08f, -6.02f}, {0.08f, 2.08f, 0.55f}, {0, -0.65f, 0}, TEX_PAINTED_STEEL, 1, steel);
        AddPart(MESH_BEVEL_BOX, {13.02f, y + 2.14f, -5.35f}, {0.08f, 0.06f, 0.95f}, {}, TEX_FLUORESCENT, 1, {1.0f, 0.75f, 0.18f}, 1, 2.0f, 0, false, false);
        AddCollider({13.18f, y, -6.0f}, {13.82f, y + 2.25f, -4.70f});

    }

    void AddTransport() {
        const float y = mission::kBasementY;
        const Vec3 steel{0.42f, 0.49f, 0.54f}, dark{0.10f, 0.14f, 0.18f};
        target = &world.transportObjects;
        float front = mission::kTruckFrontZ, rear = mission::kTruckRampEnd, length = front - rear;
        float center = (front + rear) * 0.5f;
        AddPart(MESH_BEVEL_BOX, {9.0f, y + 0.44f, center}, {2.55f, 0.34f, length}, {}, TEX_PAINTED_STEEL, 2, dark);
        AddPart(MESH_BEVEL_BOX, {9.0f, y + 0.90f, front}, {2.55f, 0.80f, 0.18f}, {}, TEX_PAINTED_STEEL, 2, dark);
        AddPart(MESH_BEVEL_BOX, {9.0f, y + 2.45f, front}, {2.55f, 0.25f, 0.18f}, {}, TEX_PAINTED_STEEL, 2, dark);
        for (float x : {7.88f, 10.12f}) AddPart(MESH_BEVEL_BOX, {x, y + 1.72f, front}, {0.28f, 1.15f, 0.18f}, {}, TEX_PAINTED_STEEL, 2, dark);
        AddPart(MESH_QUAD_PANE, {9.0f, y + 1.72f, front}, {1.92f, 1.15f, 1.0f}, {}, TEX_GLASS_SMUDGE, 1, {0.56f, 0.71f, 0.83f}, 0.14f, 0, 0, true, false);
        AddPart(MESH_BEVEL_BOX, {9.0f, y + 2.65f, center}, {2.60f, 0.14f, length}, {}, TEX_PAINTED_STEEL, 2, {0.18f, 0.24f, 0.30f});
        AddPart(MESH_BEVEL_BOX, {9.0f, y + 2.35f, front + 0.72f}, {2.55f, 0.14f, 1.45f}, {}, TEX_PAINTED_STEEL, 2, dark);
        AddPart(MESH_BEVEL_BOX, {9.0f, y + 0.75f, front + 0.72f}, {2.45f, 0.45f, 1.45f}, {}, TEX_PAINTED_STEEL, 2, dark);
        for (float x : {7.82f, 10.18f}) {
            AddPart(MESH_BEVEL_BOX, {x, y + 1.08f, front + 0.72f}, {0.12f, 0.60f, 1.40f}, {}, TEX_PAINTED_STEEL, 2, dark);
            AddPart(MESH_BEVEL_BOX, {x, y + 1.72f, front + 0.72f}, {0.12f, 0.90f, 0.10f}, {}, TEX_PAINTED_STEEL, 1, steel);
            AddPart(MESH_QUAD_PANE, {x, y + 1.72f, front + 0.72f}, {1.15f, 0.74f, 1.0f}, {0, x < 9 ? -XM_PIDIV2 : XM_PIDIV2, 0}, TEX_GLASS_SMUDGE, 1, {0.55f, 0.72f, 0.86f}, 0.15f, 0, 0, true, false);
        }
        AddPart(MESH_QUAD_PANE, {9.0f, y + 1.78f, front + 1.42f}, {2.20f, 1.0f, 1.0f}, {}, TEX_GLASS_SMUDGE, 1, {0.53f, 0.72f, 0.88f}, 0.15f, 0, 0, true, false);
        for (float x : {7.88f, 10.12f}) AddPart(MESH_BEVEL_BOX, {x, y + 1.76f, front + 1.43f}, {0.10f, 1.03f, 0.12f}, {}, TEX_PAINTED_STEEL, 1, steel);
        AddPart(MESH_BEVEL_BOX, {9.0f, y + 1.76f, front + 1.44f}, {0.055f, 1.00f, 0.08f}, {}, TEX_PLASTIC_DARK, 1, dark);
        AddPart(MESH_BEVEL_BOX, {9.0f, y + 0.62f, front + 1.62f}, {2.55f, 0.24f, 0.28f}, {}, TEX_PAINTED_STEEL, 1, {0.22f, 0.28f, 0.34f});
        AddPart(MESH_BEVEL_BOX, {9.0f, y + 1.02f, front + 1.48f}, {1.05f, 0.40f, 0.10f}, {}, TEX_PLASTIC_DARK, 1, dark);
        for (float x : {8.62f, 8.75f, 8.88f, 9.00f, 9.12f, 9.25f, 9.38f})
            AddPart(MESH_BEVEL_BOX, {x, y + 1.02f, front + 1.55f}, {0.035f, 0.32f, 0.04f}, {}, TEX_STAINLESS_STEEL, 1, {0.30f, 0.36f, 0.41f});
        for (float x : {8.12f, 9.88f}) {
            AddPart(MESH_BEVEL_BOX, {x, y + 1.08f, front + 1.50f}, {0.45f, 0.18f, 0.10f}, {}, TEX_FLUORESCENT, 1, {0.78f, 0.88f, 1.0f}, 1, 2.2f, 0, false, false);
            AddPart(MESH_BEVEL_BOX, {x + (x < 9 ? -0.23f : 0.23f), y + 0.92f, front + 1.52f}, {0.11f, 0.10f, 0.08f}, {}, TEX_FLUORESCENT, 1, {1.0f, 0.53f, 0.10f}, 1, 1.5f, 0, false, false);
        }
        AddPart(MESH_BEVEL_BOX, {9.0f, y + 2.48f, front + 0.75f}, {1.60f, 0.10f, 0.28f}, {}, TEX_PLASTIC_DARK, 1, dark);
        for (int side = 0; side < 2; ++side) {
            float x = side ? 9.43f : 8.57f;
            AddPart(MESH_BEVEL_BOX, {x, y + 2.60f, front + 0.75f}, {0.58f, 0.18f, 0.23f}, {}, TEX_PLASTIC_DARK, 1, dark);
            world.TrackTransportBeacon(side, world.transportObjects.size());
            AddPart(MESH_BEVEL_BOX, {x, y + 2.62f, front + 0.75f}, {0.48f, 0.13f, 0.25f}, {}, TEX_FLUORESCENT, 1, side ? Vec3{0.18f, 0.35f, 1.0f} : Vec3{1.0f, 0.12f, 0.08f}, 1, 2.5f, 0, false, false);
        }
        for (float x : {7.78f, 10.22f}) {
            float sign = x < 9 ? -1.0f : 1.0f;
            AddPart(MESH_BEVEL_BOX, {x + sign * 0.22f, y + 1.72f, front + 0.95f}, {0.38f, 0.045f, 0.06f}, {}, TEX_PAINTED_STEEL, 1, steel);
            AddPart(MESH_BEVEL_BOX, {x + sign * 0.42f, y + 1.78f, front + 0.95f}, {0.12f, 0.29f, 0.24f}, {}, TEX_PLASTIC_DARK, 1, dark);
            AddPart(MESH_QUAD_PANE, {x + sign * 0.49f, y + 1.78f, front + 0.95f}, {0.19f, 0.21f, 1.0f}, {0, sign * XM_PIDIV2, 0}, TEX_STAINLESS_STEEL, 1, {0.75f, 0.82f, 0.88f});
        }
        // Driver's seat, dashboard and steering wheel are separate from the troop compartment.
        AddPart(MESH_BEVEL_BOX, {8.55f, y + 0.77f, 1.82f}, {0.55f, 0.16f, 0.52f}, {}, TEX_DARK_FABRIC, 1, {0.30f, 0.36f, 0.40f});
        AddPart(MESH_BEVEL_BOX, {8.55f, y + 1.15f, 1.58f}, {0.55f, 0.65f, 0.12f}, {}, TEX_DARK_FABRIC, 1, {0.30f, 0.36f, 0.40f});
        AddPart(MESH_BEVEL_BOX, {8.65f, y + 1.10f, 2.53f}, {1.30f, 0.20f, 0.32f}, {}, TEX_PLASTIC_DARK, 1, dark);
        AddPart(MESH_BEVEL_BOX, {8.60f, y + 1.22f, 2.48f}, {0.45f, 0.08f, 0.05f}, {}, TEX_MONITOR_UI, 1, {0.52f, 0.78f, 0.88f}, 1, 0.35f, 0, false, false);
        for (int i = 0; i < 12; ++i) {
            float a = i * XM_2PI / 12.0f;
            AddPart(MESH_BEVEL_BOX, {8.55f + std::cos(a) * 0.18f, y + 1.18f + std::sin(a) * 0.18f, 2.32f}, {0.035f, 0.10f, 0.035f}, {0, 0, -a}, TEX_PLASTIC_DARK, 1, {0.28f, 0.34f, 0.38f});
        }
        for (int i = 0; i < 3; ++i) {
            float a = i * XM_2PI / 3.0f;
            AddPart(MESH_BEVEL_BOX, {8.55f + std::cos(a) * 0.08f, y + 1.18f + std::sin(a) * 0.08f, 2.32f}, {0.025f, 0.17f, 0.03f}, {0, 0, -a + XM_PIDIV2}, TEX_STAINLESS_STEEL, 1, steel);
        }
        AddPart(MESH_CYLINDER, {8.55f, y + 1.18f, 2.32f}, {0.08f, 0.04f, 0.08f}, {XM_PIDIV2, 0, 0}, TEX_PLASTIC_DARK, 1, dark);
        for (float x : {7.78f, 10.22f}) {
            AddPart(MESH_BEVEL_BOX, {x, y + 0.92f, center}, {0.14f, 0.72f, length}, {}, TEX_PAINTED_STEEL, 2, dark);
            AddPart(MESH_BEVEL_BOX, {x, y + 2.42f, center}, {0.14f, 0.22f, length}, {}, TEX_PAINTED_STEEL, 2, dark);
            for (float z : {-3.15f, -1.20f, 0.75f}) {
                AddPart(MESH_BEVEL_BOX, {x, y + 1.78f, z}, {0.15f, 1.08f, 0.09f}, {}, TEX_PAINTED_STEEL, 1, steel);
            }
            for (float z : {-2.18f, -0.22f}) {
                AddPart(MESH_QUAD_PANE, {x + (x < 9 ? -0.08f : 0.08f), y + 1.78f, z}, {1.75f, 1.0f, 1.0f}, {0, x < 9 ? -XM_PIDIV2 : XM_PIDIV2, 0}, TEX_GLASS_SMUDGE, 1, {0.53f, 0.68f, 0.80f}, 0.12f, 0, 0, true, false);
                AddPart(MESH_BEVEL_BOX, {x, y + 1.30f, z}, {0.17f, 0.05f, 1.78f}, {}, TEX_STAINLESS_STEEL, 1, steel);
                AddPart(MESH_BEVEL_BOX, {x, y + 2.29f, z}, {0.17f, 0.05f, 1.78f}, {}, TEX_STAINLESS_STEEL, 1, steel);
            }
            for (float z : {-2.95f, 0.05f}) {
                AddPart(MESH_CYLINDER, {x + (x < 9 ? -0.12f : 0.12f), y + 0.38f, z}, {0.68f, 0.22f, 0.68f}, {0, 0, XM_PIDIV2}, TEX_TACTICAL_GEAR, 1, {0.22f, 0.25f, 0.28f});
                AddPart(MESH_CYLINDER, {x + (x < 9 ? -0.24f : 0.24f), y + 0.38f, z}, {0.34f, 0.06f, 0.34f}, {0, 0, XM_PIDIV2}, TEX_STAINLESS_STEEL, 1, steel);
            }
            AddTransportCollider({x - 0.10f, y, rear}, {x + 0.10f, y + 2.7f, front});
        }
        AddTransportCollider({7.70f, y, front - 0.10f}, {10.30f, y + 2.7f, front + 0.12f});
        for (float x : {8.15f, 9.85f}) {
            AddPart(MESH_BEVEL_BOX, {x, y + 0.72f, -1.15f}, {0.60f, 0.15f, 4.15f}, {}, TEX_DARK_FABRIC, 1, {0.24f, 0.29f, 0.33f});
            AddPart(MESH_BEVEL_BOX, {x + (x < 9 ? -0.23f : 0.23f), y + 1.08f, -1.15f}, {0.10f, 0.58f, 4.15f}, {}, TEX_DARK_FABRIC, 1, {0.24f, 0.30f, 0.35f});
            for (float z : {-3.05f, -2.45f, -1.85f, -1.25f, -0.65f, -0.05f, 0.55f}) {
                AddPart(MESH_BEVEL_BOX, {x, y + 0.82f, z}, {0.56f, 0.045f, 0.045f}, {}, TEX_PLASTIC_DARK, 1, dark);
                AddPart(MESH_BEVEL_BOX, {x + (x < 9 ? -0.10f : 0.10f), y + 0.84f, z + 0.10f}, {0.045f, 0.035f, 0.18f}, {}, TEX_TACTICAL_GEAR, 1, {0.65f, 0.58f, 0.30f});
            }
            AddTransportCollider({x - 0.30f, y + 0.62f, -3.28f}, {x + 0.30f, y + 1.35f, 0.82f});
        }
        // The last right-hand seat is deliberately empty and marked for the player.
        AddPart(MESH_BEVEL_BOX, {9.84f, y + 0.84f, 0.62f}, {0.31f, 0.028f, 0.20f}, {}, TEX_TACTICAL_GEAR, 1, {0.74f, 0.66f, 0.34f});
        AddPart(MESH_BEVEL_BOX, {10.08f, y + 1.12f, 0.62f}, {0.035f, 0.15f, 0.20f}, {}, TEX_TACTICAL_GEAR, 1, {0.78f, 0.70f, 0.35f});
        float rampLength = std::sqrt(std::pow(mission::kTruckRampEnd - mission::kTruckRampStart, 2.0f) + 0.60f * 0.60f);
        float rampZ = (mission::kTruckRampStart + mission::kTruckRampEnd) * 0.5f;
        AddPart(MESH_BEVEL_BOX, {9.0f, y + 0.25f, rampZ}, {2.25f, 0.10f, rampLength},
                {std::atan2(0.60f, mission::kTruckRampEnd - mission::kTruckRampStart), 0, 0}, TEX_PAINTED_STEEL, 1, {0.38f, 0.44f, 0.48f});
        for (float x : {7.85f, 10.15f}) AddPart(MESH_BEVEL_BOX, {x, y + 1.34f, -3.92f}, {0.08f, 2.22f, 0.40f}, {0, x < 9 ? -0.95f : 0.95f, 0}, TEX_PAINTED_STEEL, 1, steel);
        AddWallPoster({9.0f, y + 2.30f, rear}, XM_PI, 1.25f, 0.52f, TEX_SWAT_LIVERY, false);
        for (float x : {7.68f, 10.32f}) {
            float sign = x < 9 ? -1.0f : 1.0f;
            AddWallPoster({x, y + 1.05f, -1.75f}, sign * XM_PIDIV2, 1.25f, 0.56f, TEX_SWAT_LIVERY, false);
            AddPart(MESH_BEVEL_BOX, {x, y + 1.33f, center}, {0.035f, 0.045f, length - 0.12f}, {}, TEX_STAINLESS_STEEL, 1, {0.65f, 0.72f, 0.78f});
            AddPart(MESH_BEVEL_BOX, {x, y + 0.73f, center}, {0.035f, 0.045f, length - 0.12f}, {}, TEX_PAINTED_STEEL, 1, {0.35f, 0.43f, 0.50f});
        }
        for (float x : {7.85f, 10.15f}) {
            float sign = x < 9 ? -1.0f : 1.0f, angle = sign * 0.95f;
            Vec3 leaf{x + sign * 0.40f * std::cos(angle), y + 1.34f, -3.92f - 0.40f * std::sin(0.95f)};
            AddPart(MESH_BEVEL_BOX, leaf, {0.82f, 2.10f, 0.065f}, {0, angle, 0}, TEX_PAINTED_STEEL, 1, {0.20f, 0.27f, 0.33f});
            Vec3 glass{x + sign * 0.40f * std::cos(angle), y + 1.72f, -3.92f - 0.40f * std::sin(0.95f) + 0.045f};
            AddPart(MESH_QUAD_PANE, glass, {0.52f, 0.60f, 1.0f}, {0, angle, 0}, TEX_GLASS_SMUDGE, 1, {0.45f, 0.60f, 0.72f}, 0.15f, 0, 0, true, false);
            Vec3 handle{x + sign * 0.65f * std::cos(angle), y + 1.05f, -3.92f - 0.65f * std::sin(0.95f) + 0.06f};
            AddPart(MESH_BEVEL_BOX, handle, {0.10f, 0.035f, 0.06f}, {0, angle, 0}, TEX_STAINLESS_STEEL, 1, steel);
            Vec3 tail{x + sign * 0.65f * std::cos(angle), y + 0.70f, -3.92f - 0.65f * std::sin(0.95f) - 0.06f};
            AddPart(MESH_BEVEL_BOX, tail, {0.11f, 0.20f, 0.06f}, {0, angle, 0}, TEX_FLUORESCENT, 1, {0.90f, 0.16f, 0.10f}, 1, 1.3f, 0, false, false);
        }
        for (float x : {7.90f, 10.10f}) {
            AddPart(MESH_CYLINDER, {x, y + 0.53f, -4.20f}, {0.025f, 0.72f, 0.025f}, {}, TEX_STAINLESS_STEEL, 1, steel);
            AddPart(MESH_CYLINDER, {x, y + 0.88f, -4.20f}, {0.025f, 0.60f, 0.025f}, {XM_PIDIV2, 0, 0}, TEX_STAINLESS_STEEL, 1, steel);
        }
        AddPart(MESH_BEVEL_BOX, {9.0f, y + 0.07f, mission::kTruckRampStart + 0.06f}, {2.12f, 0.08f, 0.09f}, {}, TEX_PAINTED_STEEL, 1, {0.65f, 0.62f, 0.32f});
        AddPart(MESH_TROFFER_TUBE, {9.0f, y + 2.45f, center}, {0.65f, 0.10f, 3.25f}, {}, TEX_FLUORESCENT, 1, {0.77f, 0.91f, 1.0f}, 1, 2.0f, 0, false, false);
        for (float z : {-2.65f, -0.65f, 0.95f}) {
            AddPart(MESH_BEVEL_BOX, {9.0f, y + 2.24f, z}, {0.85f, 0.035f, 0.05f}, {}, TEX_STAINLESS_STEEL, 1, steel);
        }
        StationLight interior{};
        interior.posA = {9.0f, y + 2.35f, -2.75f}; interior.posB = {9.0f, y + 2.35f, 0.60f};
        interior.range = 5.5f; interior.baseIntensity = 3.3f; interior.color = {0.81f, 0.92f, 1.0f};
        world.TrackTransportLight(world.lights.size()); world.lights.push_back(interior);
        target = nullptr;
    }

    void AddGarageDetails() {
        const float y = mission::kBasementY;
        const Vec3 steel{0.44f, 0.51f, 0.56f}, dark{0.12f, 0.17f, 0.21f};
        const Vec3 yellow{0.95f, 0.68f, 0.15f};
        for (float x : {6.0f, 12.0f}) {
            AddPart(MESH_UNIT_BOX, {x, y + 0.012f, -0.8f}, {0.10f, 0.024f, 14.5f}, {}, TEX_PAINTED_STEEL, 1, yellow, 1, 0.12f, 0, false, false);
            for (float z = -7.0f; z < 6.0f; z += 2.0f) AddPart(MESH_UNIT_BOX, {x, y + 0.015f, z}, {0.62f, 0.025f, 0.10f}, {}, TEX_PAINTED_STEEL, 1, yellow, 1, 0.12f, 0, false, false);
        }
        for (float z : {-7.0f, -3.0f, 1.0f, 5.0f}) {
            AddPart(MESH_UNIT_BOX, {9.0f, y + 0.010f, z}, {22.0f, 0.018f, 0.035f}, {}, TEX_PLASTIC_DARK, 1, {0.24f, 0.28f, 0.30f}, 1, 0, 0, false, false);
        }
        for (float x : {-1.0f, 3.0f, 15.0f, 19.0f}) {
            AddPart(MESH_UNIT_BOX, {x, y + 0.010f, -2.0f}, {0.035f, 0.018f, 18.0f}, {}, TEX_PLASTIC_DARK, 1, {0.24f, 0.28f, 0.30f}, 1, 0, 0, false, false);
        }
        for (float x : {2.8f, 15.2f}) for (float z : {-4.0f, 3.0f}) {
            AddPart(MESH_BEVEL_BOX, {x, y + 2.25f, z}, {0.46f, 4.50f, 0.46f}, {}, TEX_CMU_BLOCK, 2, {0.57f, 0.64f, 0.67f});
            AddPart(MESH_BEVEL_BOX, {x, y + 0.56f, z}, {0.50f, 1.10f, 0.50f}, {}, TEX_PAINTED_STEEL, 1, yellow);
            for (int stripe = 0; stripe < 4; ++stripe) AddPart(MESH_BEVEL_BOX, {x, y + 0.18f + stripe * 0.22f, z + 0.26f}, {0.42f, 0.09f, 0.015f}, {0, 0, -0.40f}, TEX_PLASTIC_DARK, 1, dark);
            AddCollider({x - 0.28f, y, z - 0.28f}, {x + 0.28f, y + 4.5f, z + 0.28f});
        }
        for (float z : {-6.0f, 0.0f, 6.0f}) {
            AddPart(MESH_BEVEL_BOX, {9.0f, y + 4.12f, z}, {23.0f, 0.27f, 0.24f}, {}, TEX_PAINTED_STEEL, 2, steel);
            for (float x : {2.8f, 15.2f}) AddPart(MESH_BEVEL_BOX, {x, y + 3.75f, z}, {0.70f, 0.18f, 0.35f}, {}, TEX_PAINTED_STEEL, 1, steel);
        }
        for (float x : {-1.8f, 19.8f}) {
            AddPart(MESH_CYLINDER, {x, y + 3.94f, -1.0f}, {0.12f, 17.0f, 0.12f}, {XM_PIDIV2, 0, 0}, TEX_PAINTED_STEEL, 2, {0.42f, 0.49f, 0.53f});
            for (float z : {-6.0f, -2.0f, 2.0f, 6.0f}) AddPart(MESH_BEVEL_BOX, {x, y + 3.80f, z}, {0.18f, 0.30f, 0.08f}, {}, TEX_STAINLESS_STEEL, 1, steel);
        }
        for (float z : {-6.5f, -2.0f, 2.5f}) {
            AddPart(MESH_BEVEL_BOX, {-2.58f, y + 1.20f, z}, {0.42f, 2.40f, 2.50f}, {}, TEX_PAINTED_STEEL, 2, steel);
            for (float dz : {-0.75f, 0.0f, 0.75f}) {
                AddPart(MESH_BEVEL_BOX, {-2.34f, y + 1.20f, z + dz}, {0.05f, 2.22f, 0.70f}, {}, TEX_PAINTED_STEEL, 1, {0.36f, 0.43f, 0.48f});
                for (float dy : {0.70f, 1.60f}) AddPart(MESH_BEVEL_BOX, {-2.29f, y + dy, z + dz}, {0.045f, 0.04f, 0.48f}, {}, TEX_PLASTIC_DARK, 1, dark);
            }
        }
        for (float z : {-3.0f, 0.5f}) {
            AddPart(MESH_BEVEL_BOX, {18.7f, y + 0.52f, z}, {0.70f, 0.10f, 2.20f}, {}, TEX_DARK_FABRIC, 1, {0.36f, 0.43f, 0.46f});
            for (float dz : {-0.80f, 0.80f}) AddPart(MESH_BEVEL_BOX, {18.7f, y + 0.24f, z + dz}, {0.48f, 0.48f, 0.08f}, {}, TEX_PAINTED_STEEL, 1, steel);
            AddCollider({18.3f, y, z - 1.1f}, {19.1f, y + 0.58f, z + 1.1f});
        }
        AddElectricalPanel({20.68f, y + 1.45f, -4.5f}, -XM_PIDIV2);
        AddWallPoster({18.2f, y + 2.25f, -8.79f}, 0.0f, 2.10f, 0.75f, TEX_SWAT_SIGN, true);
        AddWallPoster({0.0f, y + 2.25f, -8.79f}, 0.0f, 1.80f, 0.65f, TEX_ELEVATOR_SIGN, true);
        for (float x : {6.30f, 11.70f}) {
            AddPart(MESH_BEVEL_BOX, {x, y + 1.85f, mission::kGarageGateZ}, {0.18f, 3.70f, 0.28f}, {}, TEX_PAINTED_STEEL, 1, steel);
            AddPart(MESH_BEVEL_BOX, {x, y + 0.65f, mission::kGarageGateZ - 0.18f}, {0.24f, 1.15f, 0.20f}, {}, TEX_PAINTED_STEEL, 1, yellow);
        }
        AddPart(MESH_BEVEL_BOX, {9.0f, y + 3.72f, mission::kGarageGateZ}, {5.75f, 0.24f, 0.40f}, {}, TEX_PAINTED_STEEL, 1, steel);
        AddWallPoster({9.0f, y + 3.98f, mission::kGarageGateZ - 0.25f}, XM_PI, 2.20f, 0.65f, TEX_SWAT_SIGN, true);
        for (float x : {6.35f, 11.65f}) for (int j = 0; j < 6; ++j) {
            AddPart(MESH_BEVEL_BOX, {x, y + 0.025f, 6.20f + j * 0.22f}, {0.18f, 0.035f, 0.13f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1, j % 2 ? dark : yellow, 1, 0.15f, 0, false, false);
        }
        for (float z : {-5.5f, 0.0f, 5.5f}) for (float x : {2.8f, 9.0f, 15.2f}) {
            AddPart(MESH_BEVEL_BOX, {x, y + 4.30f, z}, {1.25f, 0.12f, 0.52f}, {}, TEX_PAINTED_STEEL, 1, steel, 1, 0, 0, false, false);
            AddPart(MESH_TROFFER_TUBE, {x, y + 4.20f, z}, {1.08f, 0.13f, 0.38f}, {}, TEX_FLUORESCENT, 1, {0.75f, 0.88f, 1.0f}, 1, 3.0f, 0, false, false);
            StationLight light{}; light.posA = {x - 0.42f, y + 4.10f, z}; light.posB = {x + 0.42f, y + 4.10f, z};
            light.range = 12.0f; light.baseIntensity = 3.4f; light.color = {0.76f, 0.88f, 1.0f};
            if (x == 9.0f && nextShadowTile < 16) {
                light.shadowTileIdx = nextShadowTile++;
                XMVECTOR eye = XMVectorSet(x, y + 4.08f, z, 1.0f), focus = XMVectorSet(x, y, z + 0.01f, 1.0f);
                light.lightVP = XMMatrixLookAtLH(eye, focus, XMVectorSet(0, 0, 1, 0)) * XMMatrixPerspectiveFovLH(XMConvertToRadians(128.0f), 1.0f, 0.15f, 14.0f);
            }
            world.lights.push_back(light);
        }
    }

    void AddNightStreet() {
        const float y = mission::kBasementY;
        const float start = mission::kBasementMaxZ - 0.2f, end = mission::kStreetEndZ;
        const float center = (start + end) * 0.5f, length = end - start;
        AddPart(MESH_UNIT_BOX, {9.0f, y - 0.10f, center}, {24.0f, 0.20f, length}, {}, TEX_WET_ASPHALT, 25.0f, {0.75f, 0.82f, 0.95f}, 1, 0, -0.06f, false, false);
        for (float x : {1.6f, 16.4f}) {
            AddPart(MESH_UNIT_BOX, {x, y - 0.02f, center}, {3.0f, 0.20f, length}, {}, TEX_CONCRETE, 18.0f, {0.48f, 0.54f, 0.62f}, 1, 0, -0.05f, false, false);
            AddPart(MESH_BEVEL_BOX, {x < 9 ? 3.10f : 14.90f, y + 0.035f, center}, {0.20f, 0.18f, length}, {}, TEX_CONCRETE, 8.0f, {0.55f, 0.62f, 0.70f});
            AddCollider({x - 1.50f, y - 0.15f, start}, {x + 1.50f, y + 0.10f, end});
        }
        for (float x : {4.0f, 14.0f}) AddPart(MESH_UNIT_BOX, {x, y + 0.012f, center}, {0.11f, 0.020f, length}, {}, TEX_PAINTED_STEEL, 1, {0.78f, 0.83f, 0.86f}, 1, 0.08f, 0, false, false);
        for (float z = start + 1.0f; z < end; z += 5.0f) {
            AddPart(MESH_UNIT_BOX, {8.88f, y + 0.014f, z}, {0.08f, 0.020f, 2.25f}, {}, TEX_PAINTED_STEEL, 1, {0.98f, 0.70f, 0.19f}, 1, 0.10f, 0, false, false);
            AddPart(MESH_UNIT_BOX, {9.12f, y + 0.014f, z}, {0.08f, 0.020f, 2.25f}, {}, TEX_PAINTED_STEEL, 1, {0.98f, 0.70f, 0.19f}, 1, 0.10f, 0, false, false);
        }
        for (float z : {34.0f, 78.0f, 122.0f, 166.0f}) for (float x = 4.0f; x < 14.0f; x += 1.15f) {
            AddPart(MESH_UNIT_BOX, {x, y + 0.016f, z}, {0.52f, 0.022f, 2.0f}, {}, TEX_PAINTED_STEEL, 1, {0.75f, 0.80f, 0.85f}, 1, 0.08f, 0, false, false);
        }
        for (int block = 0; block < 10; ++block) for (int side = 0; side < 2; ++side) {
            float x = side ? 20.0f : -2.0f, z = 13.0f + block * 17.0f;
            float height = 8.5f + ((block * 7 + side * 5) % 13) * 0.9f;
            Vec3 tint = side ? Vec3{0.29f, 0.34f, 0.42f} : Vec3{0.33f, 0.34f, 0.38f};
            AddPart(MESH_UNIT_BOX, {x, y + height * 0.5f, z}, {6.0f, height, 12.0f}, {}, TEX_CMU_BLOCK, 3, tint, 1, 0, 0.06f, false, false);
            float facade = side ? 16.95f : 1.05f;
            AddPart(MESH_QUAD_PANE, {facade, y + height * 0.5f + 0.3f, z}, {11.5f, height - 1.0f, 1.0f}, {0, side ? -XM_PIDIV2 : XM_PIDIV2, 0}, TEX_CITY_WINDOWS, 1.0f, {0.85f, 0.94f, 1.0f}, 1, 0.80f, 0, false, false);
            for (float dz : {-4.5f, 4.5f}) AddPart(MESH_BEVEL_BOX, {facade, y + 1.15f, z + dz}, {0.25f, 2.20f, 0.30f}, {}, TEX_PAINTED_STEEL, 1, {0.20f, 0.27f, 0.33f});
            AddPart(MESH_BEVEL_BOX, {facade, y + 2.65f, z}, {0.32f, 0.23f, 8.0f}, {}, TEX_FLUORESCENT, 1, side ? Vec3{0.80f, 0.34f, 0.22f} : Vec3{0.27f, 0.72f, 0.93f}, 1, 1.8f, 0, false, false);
            AddCollider({x - 3.0f, y, z - 6.0f}, {x + 3.0f, y + height, z + 6.0f});
        }
        for (int i = 0; i < 12; ++i) {
            float z = 12.0f + i * 14.0f, x = i % 2 ? 14.5f : 3.5f, sign = x < 9 ? 1.0f : -1.0f;
            AddPart(MESH_CYLINDER, {x, y + 2.80f, z}, {0.11f, 5.60f, 0.11f}, {}, TEX_PAINTED_STEEL, 1, {0.29f, 0.34f, 0.39f});
            AddPart(MESH_CYLINDER, {x + sign * 0.55f, y + 5.48f, z}, {0.10f, 1.15f, 0.10f}, {0, 0, XM_PIDIV2}, TEX_PAINTED_STEEL, 1, {0.29f, 0.34f, 0.39f});
            AddPart(MESH_BEVEL_BOX, {x + sign * 1.05f, y + 5.42f, z}, {0.75f, 0.14f, 0.35f}, {}, TEX_FLUORESCENT, 1, i % 3 ? Vec3{1.0f, 0.72f, 0.42f} : Vec3{0.65f, 0.82f, 1.0f}, 1, 3.4f, 0, false, false);
            StationLight light{}; light.posA = {x + sign * 0.75f, y + 5.30f, z}; light.posB = {x + sign * 1.30f, y + 5.30f, z};
            light.range = 15.0f; light.baseIntensity = 5.0f; light.color = i % 3 ? Vec3{1.0f, 0.70f, 0.38f} : Vec3{0.62f, 0.82f, 1.0f};
            world.lights.push_back(light);
            for (int j = 0; j < 3; ++j) AddPart(MESH_CYLINDER, {x + sign * (1.0f + j * 0.65f), y + 0.013f, z + 0.15f + j * 0.45f}, {0.70f + j * 0.30f, 0.015f, 0.45f + j * 0.20f}, {}, TEX_WET_ASPHALT, 1, {0.60f, 0.76f, 0.96f}, 1, 0, -0.38f, false, false);
        }
        for (int i = 0; i < 6; ++i) {
            float x = i % 2 ? 13.0f : 5.0f, z = 22.0f + i * 25.0f;
            AddPart(MESH_BEVEL_BOX, {x, y + 0.56f, z}, {1.65f, 0.62f, 3.60f}, {}, TEX_PAINTED_STEEL, 1, {0.15f, 0.21f, 0.28f});
            AddPart(MESH_BEVEL_BOX, {x, y + 1.00f, z + 0.15f}, {1.50f, 0.44f, 1.80f}, {}, TEX_GLASS_SMUDGE, 1, {0.20f, 0.33f, 0.43f}, 0.35f, 0, 0, true, false);
            for (float dx : {-0.68f, 0.68f}) for (float dz : {-1.10f, 1.10f}) AddPart(MESH_CYLINDER, {x + dx, y + 0.30f, z + dz}, {0.48f, 0.18f, 0.48f}, {0, 0, XM_PIDIV2}, TEX_TACTICAL_GEAR, 1, {0.35f, 0.40f, 0.45f});
            for (float dx : {-0.55f, 0.55f}) AddPart(MESH_BEVEL_BOX, {x + dx, y + 0.65f, z + 1.82f}, {0.28f, 0.15f, 0.06f}, {}, TEX_FLUORESCENT, 1, {0.78f, 0.88f, 1.0f}, 1, 2.0f, 0, false, false);
        }
        AddPart(MESH_UNIT_BOX, {9.0f, y + 11.0f, end - 0.3f}, {28.0f, 22.0f, 0.40f}, {}, TEX_CMU_BLOCK, 4, {0.18f, 0.23f, 0.30f});
    }
};

} // namespace

void StationWorld::Build() {
    objects.clear();
    lights.clear();
    colliders.clear();
    exitObjects.clear();
    elevatorObjects.clear();
    gearObjects.clear();
    garageObjects.clear();
    transportObjects.clear();
    m_transportColliders.clear();
    m_transportTravel = 0.0f;
    m_shutterOpen = false;
    m_shutterAngle = 0.0f;
    m_exitOpen = false;
    m_exitAngle = 0.0f;
    m_elevatorDoorsOpen = false;
    m_elevatorDoorAngle = 0.0f;
    m_elevatorHeight = 0.0f;
    m_gearTaken = false;

    Builder b{*this, 0};

    // ==================== 1. FLOORS & CEILINGS ====================
    // Reception Floor (VCT)
    b.AddPart(MESH_UNIT_BOX, {-3.0f, -0.05f, -4.5f}, {10.0f, 0.10f, 6.0f}, {0, 0, 0}, TEX_VCT_FLOOR, 4.0f, {0.88f, 0.90f, 0.88f}, 1.0f, 0.0f, 0.0f, false, false);
    // Main Office Floor (Carpet)
    b.AddPart(MESH_UNIT_BOX, {6.25f, -0.05f, -4.5f}, {8.5f, 0.10f, 6.0f}, {0, 0, 0}, TEX_CARPET, 4.5f, {0.90f, 0.92f, 0.96f}, 1.0f, 0.0f, 0.0f, false, false);
    // Central Corridor Floor (VCT)
    b.AddPart(MESH_UNIT_BOX, {1.25f, -0.05f, -0.25f}, {18.5f, 0.10f, 2.5f}, {0, 0, 0}, TEX_VCT_FLOOR, 6.0f, {0.85f, 0.87f, 0.85f}, 1.0f, 0.0f, 0.08f, false, false);
    // Restroom Floor (Ceramic)
    b.AddPart(MESH_UNIT_BOX, {-6.0f, -0.05f, 4.0f}, {4.0f, 0.10f, 6.0f}, {0, 0, 0}, TEX_CERAMIC_TILE, 3.0f, {0.88f, 0.90f, 0.92f}, 1.0f, 0.0f, 0.0f, false, false);
    // Storage Room Floor (Concrete)
    b.AddPart(MESH_UNIT_BOX, {-2.0f, -0.05f, 4.0f}, {4.0f, 0.10f, 6.0f}, {0, 0, 0}, TEX_CONCRETE, 2.5f, {0.82f, 0.82f, 0.80f}, 1.0f, 0.0f, 0.0f, false, false);
    // Evidence Storage Floor (Concrete)
    b.AddPart(MESH_UNIT_BOX, {2.25f, -0.05f, 4.0f}, {4.5f, 0.10f, 6.0f}, {0, 0, 0}, TEX_CONCRETE, 2.8f, {0.80f, 0.81f, 0.82f}, 1.0f, 0.0f, 0.0f, false, false);
    // Observation Booth Floor (Carpet)
    b.AddPart(MESH_UNIT_BOX, {5.65f, -0.05f, 4.0f}, {2.3f, 0.10f, 6.0f}, {0, 0, 0}, TEX_CARPET, 2.2f, {0.82f, 0.84f, 0.88f}, 1.0f, 0.0f, 0.0f, false, false);
    // Interview Room Floor (VCT)
    b.AddPart(MESH_UNIT_BOX, {8.65f, -0.05f, 4.0f}, {3.7f, 0.10f, 6.0f}, {0, 0, 0}, TEX_VCT_FLOOR, 2.4f, {0.80f, 0.82f, 0.80f}, 1.0f, 0.0f, 0.0f, false, false);

    // Rubber Floor Transition Strips at key material seams
    b.AddPart(MESH_BEVEL_BOX, {5.8f, 0.004f, -1.5f}, {1.2f, 0.008f, 0.07f}, {0, 0, 0}, TEX_PLASTIC_DARK, 1.0f, {0.3f, 0.3f, 0.3f}, 1.0f, 0.0f, 0.0f, false, false);
    b.AddPart(MESH_BEVEL_BOX, {-6.0f, 0.004f, 1.0f}, {1.2f, 0.008f, 0.07f}, {0, 0, 0}, TEX_PLASTIC_DARK, 1.0f, {0.3f, 0.3f, 0.3f}, 1.0f, 0.0f, 0.0f, false, false);
    b.AddPart(MESH_BEVEL_BOX, {-2.0f, 0.004f, 1.0f}, {1.2f, 0.008f, 0.07f}, {0, 0, 0}, TEX_PLASTIC_DARK, 1.0f, {0.3f, 0.3f, 0.3f}, 1.0f, 0.0f, 0.0f, false, false);
    b.AddPart(MESH_BEVEL_BOX, {2.2f, 0.004f, 1.0f}, {1.2f, 0.008f, 0.07f}, {0, 0, 0}, TEX_PLASTIC_DARK, 1.0f, {0.3f, 0.3f, 0.3f}, 1.0f, 0.0f, 0.0f, false, false);
    b.AddPart(MESH_BEVEL_BOX, {5.6f, 0.004f, 1.0f}, {1.2f, 0.008f, 0.07f}, {0, 0, 0}, TEX_PLASTIC_DARK, 1.0f, {0.3f, 0.3f, 0.3f}, 1.0f, 0.0f, 0.0f, false, false);

    // Suspended Drop Ceiling (entire footprint X: -8..10.5, Z: -7.5..7.0)
    b.AddPart(MESH_UNIT_BOX, {1.25f, kWallH + 0.05f, -0.25f}, {18.6f, 0.10f, 14.6f}, {0, 0, 0}, TEX_CEILING_TILE, 14.0f, {0.88f, 0.89f, 0.87f}, 1.0f, 0.0f, 0.0f, false, false);

    // Exterior Night Entrance Porch & Vestibule (seen through glass entrance doors)
    b.AddPart(MESH_UNIT_BOX, {-1.2f, -0.06f, -9.8f}, {8.0f, 0.10f, 4.6f}, {0, 0, 0}, TEX_CONCRETE, 3.0f, {0.42f, 0.44f, 0.48f}, 1.0f, 0.0f, 0.0f, false, false);
    b.AddPart(MESH_UNIT_BOX, {-1.2f, 2.95f, -8.3f}, {6.0f, 0.16f, 1.6f}, {0, 0, 0}, TEX_CONCRETE, 2.0f, {0.32f, 0.34f, 0.36f}, 1.0f, 0.0f, 0.0f, false, false);
    b.AddPart(MESH_CYLINDER, {-3.4f, 1.45f, -8.9f}, {0.14f, 2.9f, 0.14f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.3f, 0.3f, 0.32f});
    b.AddPart(MESH_CYLINDER, { 1.0f, 1.45f, -8.9f}, {0.14f, 2.9f, 0.14f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.3f, 0.3f, 0.32f});
    b.AddCollider({-5.25f, 0, -12.1f}, {-5.10f, 2.0f, -7.5f});
    b.AddCollider({2.70f, 0, -12.1f}, {2.85f, 2.0f, -7.5f});
    b.AddCollider({-5.25f, 0, -12.15f}, {2.85f, 2.0f, -12.0f});
    // Exterior dark bollard / street mood light
    StationLight extLight{};
    extLight.posA = {-1.2f, 2.65f, -8.4f};
    extLight.posB = {-1.2f, 2.65f, -8.4f};
    extLight.range = 6.5f;
    extLight.baseIntensity = 0.85f;
    extLight.color = {0.55f, 0.68f, 0.90f};
    lights.push_back(extLight);

    // ==================== 2. EXTERIOR & INTERIOR WALLS ====================
    const Vec3 wallDrywall{0.82f, 0.83f, 0.80f};
    const Vec3 wallCMU{0.72f, 0.74f, 0.72f};

    // Perimeter West Wall (X = -8.0, Z = -7.5 .. 7.0)
    b.AddWallBox({-8.0f - kWallT, 0, -7.5f}, {-8.0f, kWallH, 7.0f}, TEX_DRYWALL, wallDrywall);
    // Perimeter East Wall; a doorway opens into the personal office off the corridor.
    b.AddWallBox({10.5f, 0, -7.5f}, {10.5f + kWallT, kWallH, -0.75f}, TEX_DRYWALL, wallDrywall);
    b.AddDoorwayX(10.5f, -0.75f, 0.45f, 84.0f);
    b.AddWallBox({10.5f, 0, 0.45f}, {10.5f + kWallT, kWallH, 7.0f}, TEX_DRYWALL, wallDrywall);
    b.AddWallBox({13.5f, 0, -1.5f}, {13.5f + kWallT, kWallH, 1.0f}, TEX_DRYWALL, wallDrywall);
    b.AddWallBox({10.5f, 0, -1.5f - kWallT}, {13.5f, kWallH, -1.5f}, TEX_DRYWALL, wallDrywall);
    b.AddWallBox({10.5f, 0, 1.0f}, {13.5f, kWallH, 1.0f + kWallT}, TEX_DRYWALL, wallDrywall);
    // Perimeter North Wall (Z = 7.0, X = -8.0 .. 10.5)
    b.AddWallBox({-8.18f, 0, 7.0f}, {10.68f, kWallH, 7.0f + kWallT}, TEX_CMU_BLOCK, wallCMU);

    // South Wall (Z = -7.5):
    // Left solid section (-8.0 .. -3.8)
    b.AddWallBox({-8.18f, 0, -7.5f - kWallT}, {-3.8f, kWallH, -7.5f}, TEX_DRYWALL, wallDrywall);
    // Storefront Left Window (-3.8 .. -2.2)
    b.AddWindowWallZ(-3.8f, -2.2f, -7.5f - kWallT * 0.5f, 0.75f, 2.25f, TEX_DRYWALL, wallDrywall);
    // Double glass exit doors (-2.2 .. -0.2); their leaves, panic bars and colliders open outward.
    {
        float dz = -7.5f - kWallT * 0.5f;
        b.AddWallBox({-2.2f, 2.25f, dz - kWallT * 0.5f}, {-0.2f, kWallH, dz + kWallT * 0.5f}, TEX_DRYWALL, wallDrywall, false);
        b.AddPart(MESH_BEVEL_BOX, {-2.16f, 1.12f, dz}, {0.07f, 2.24f, 0.08f}, {0, 0, 0}, TEX_STAINLESS_STEEL, 1.0f, {0.65f, 0.67f, 0.70f});
        b.AddPart(MESH_BEVEL_BOX, {-0.24f, 1.12f, dz}, {0.07f, 2.24f, 0.08f}, {0, 0, 0}, TEX_STAINLESS_STEEL, 1.0f, {0.65f, 0.67f, 0.70f});
        b.AddPart(MESH_BEVEL_BOX, {-1.20f, 2.21f, dz}, {2.00f, 0.08f, 0.08f}, {0, 0, 0}, TEX_STAINLESS_STEEL, 1.0f, {0.65f, 0.67f, 0.70f});
        b.AddPart(MESH_BEVEL_BOX, {-1.20f, 0.018f, dz}, {2.00f, 0.036f, 0.09f}, {0, 0, 0}, TEX_STAINLESS_STEEL, 1.0f, {0.62f, 0.64f, 0.66f});
        b.AddCollider({-2.20f, 0, dz - 0.055f}, {-2.13f, 2.24f, dz + 0.055f});
        b.AddCollider({-0.27f, 0, dz - 0.055f}, {-0.20f, 2.24f, dz + 0.055f});
        m_exitCollider[0] = colliders.size(); b.AddCollider({-2.13f, 0, dz - 0.055f}, {-1.24f, 2.18f, dz + 0.055f});
        m_exitCollider[1] = colliders.size(); b.AddCollider({-1.16f, 0, dz - 0.055f}, {-0.27f, 2.18f, dz + 0.055f});
        b.AddExitSign({-1.20f, 2.43f, -7.46f}, 0.0f);
    }
    // Storefront Right Window (-0.2 .. +1.4)
    b.AddWindowWallZ(-0.2f, 1.4f, -7.5f - kWallT * 0.5f, 0.75f, 2.25f, TEX_DRYWALL, wallDrywall);
    // Main-office elevator entrance opens through the south wall (the old exterior remains unchanged).
    b.AddWallBox({1.4f, 0, -7.5f - kWallT}, {8.10f, kWallH, -7.5f}, TEX_DRYWALL, wallDrywall);
    b.AddWallBox({8.10f, 2.15f, -7.5f - kWallT}, {9.90f, kWallH, -7.5f}, TEX_DRYWALL, wallDrywall, false);
    b.AddWallBox({9.90f, 0, -7.5f - kWallT}, {10.68f, kWallH, -7.5f}, TEX_DRYWALL, wallDrywall);
    b.AddPart(MESH_BEVEL_BOX, {8.13f, 1.07f, -7.59f}, {0.06f, 2.14f, 0.20f}, {}, TEX_PAINTED_STEEL, 1.0f, {0.40f, 0.44f, 0.48f});
    b.AddPart(MESH_BEVEL_BOX, {9.87f, 1.07f, -7.59f}, {0.06f, 2.14f, 0.20f}, {}, TEX_PAINTED_STEEL, 1.0f, {0.40f, 0.44f, 0.48f});
    b.AddWallPoster({9.0f, 2.40f, -7.47f}, 0.0f, 1.10f, 0.34f, TEX_ELEVATOR_SIGN, true);

    // Wall separating Reception & Main Office (X = +2.0, Z = -7.5 .. -1.5) with interior window
    b.AddWallBox({2.0f - kWallT * 0.5f, 0, -7.5f}, {2.0f + kWallT * 0.5f, kWallH, -5.6f}, TEX_DRYWALL, wallDrywall);
    b.AddWindowWallX(2.0f, -5.6f, -3.1f, 1.00f, 2.10f, TEX_DRYWALL, wallDrywall, false);
    b.AddWallBox({2.0f - kWallT * 0.5f, 0, -3.1f}, {2.0f + kWallT * 0.5f, kWallH, -1.5f}, TEX_DRYWALL, wallDrywall);

    // Corridor South Wall (Z = -1.5, X = -8.0 .. +10.5):
    // -8.0 .. -3.6 solid
    b.AddWallBox({-8.0f, 0, -1.5f - kWallT * 0.5f}, {-3.6f, kWallH, -1.5f + kWallT * 0.5f}, TEX_DRYWALL, wallDrywall);
    // Interior corridor window -3.6 .. -1.4
    b.AddWindowWallZ(-3.6f, -1.4f, -1.5f, 1.05f, 2.10f, TEX_DRYWALL, wallDrywall);
    // -1.4 .. -0.6 solid
    b.AddWallBox({-1.4f, 0, -1.5f - kWallT * 0.5f}, {-0.6f, kWallH, -1.5f + kWallT * 0.5f}, TEX_DRYWALL, wallDrywall);
    // Doorway Reception <-> Corridor (-0.6 .. +0.8)
    b.AddDoorwayZ(-0.6f, 0.8f, -1.5f, TEX_DRYWALL, wallDrywall, 85.0f, true);
    // +0.8 .. +5.2 solid
    b.AddWallBox({0.8f, 0, -1.5f - kWallT * 0.5f}, {5.2f, kWallH, -1.5f + kWallT * 0.5f}, TEX_DRYWALL, wallDrywall);
    // Doorway Corridor <-> Main Office (+5.2 .. +6.4)
    b.AddDoorwayZ(5.2f, 6.4f, -1.5f, TEX_DRYWALL, wallDrywall, 84.0f, false);
    // +6.4 .. +10.5 solid
    b.AddWallBox({6.4f, 0, -1.5f - kWallT * 0.5f}, {10.5f, kWallH, -1.5f + kWallT * 0.5f}, TEX_DRYWALL, wallDrywall);

    // Corridor North Wall (Z = +1.0, X = -8.0 .. +10.5):
    // -8.0 .. -6.6 solid
    b.AddWallBox({-8.0f, 0, 1.0f - kWallT * 0.5f}, {-6.6f, kWallH, 1.0f + kWallT * 0.5f}, TEX_DRYWALL, wallDrywall);
    // Doorway Restroom (-6.6 .. -5.4)
    b.AddDoorwayZ(-6.6f, -5.4f, 1.0f, TEX_DRYWALL, wallDrywall, -78.0f, false);
    // -5.4 .. -2.6 solid
    b.AddWallBox({-5.4f, 0, 1.0f - kWallT * 0.5f}, {-2.6f, kWallH, 1.0f + kWallT * 0.5f}, TEX_DRYWALL, wallDrywall);
    // Doorway Storage (-2.6 .. -1.4)
    b.AddDoorwayZ(-2.6f, -1.4f, 1.0f, TEX_DRYWALL, wallDrywall, -82.0f, false);
    // -1.4 .. +1.6 solid
    b.AddWallBox({-1.4f, 0, 1.0f - kWallT * 0.5f}, {1.6f, kWallH, 1.0f + kWallT * 0.5f}, TEX_DRYWALL, wallDrywall);
    // Doorway Evidence Storage (+1.6 .. +2.8)
    b.AddDoorwayZ(1.6f, 2.8f, 1.0f, TEX_DRYWALL, wallDrywall, -85.0f, true);
    // +2.8 .. +5.0 solid
    b.AddWallBox({2.8f, 0, 1.0f - kWallT * 0.5f}, {5.0f, kWallH, 1.0f + kWallT * 0.5f}, TEX_DRYWALL, wallDrywall);
    // Doorway Observation Booth (+5.0 .. +6.2)
    b.AddDoorwayZ(5.0f, 6.2f, 1.0f, TEX_DRYWALL, wallDrywall, -80.0f, false);
    // +6.2 .. +8.0 solid
    b.AddWallBox({6.2f, 0, 1.0f - kWallT * 0.5f}, {8.0f, kWallH, 1.0f + kWallT * 0.5f}, TEX_DRYWALL, wallDrywall);
    // Doorway Interview Room (+8.0 .. +9.2)
    b.AddDoorwayZ(8.0f, 9.2f, 1.0f, TEX_DRYWALL, wallDrywall, -84.0f, true);
    // +9.2 .. +10.5 solid
    b.AddWallBox({9.2f, 0, 1.0f - kWallT * 0.5f}, {10.5f, kWallH, 1.0f + kWallT * 0.5f}, TEX_DRYWALL, wallDrywall);

    // North Wing Room Dividers (Z = 1.0 .. 7.0)
    // Restroom / Storage divider (X = -4.0)
    b.AddWallBox({-4.0f - kWallT * 0.5f, 0, 1.0f}, {-4.0f + kWallT * 0.5f, kWallH, 7.0f}, TEX_DRYWALL, wallDrywall);
    // Storage / Evidence divider (X = 0.0)
    b.AddWallBox({0.0f - kWallT * 0.5f, 0, 1.0f}, {0.0f + kWallT * 0.5f, kWallH, 7.0f}, TEX_CMU_BLOCK, wallCMU);
    // Evidence / Observation divider (X = 4.5)
    b.AddWallBox({4.5f - kWallT * 0.5f, 0, 1.0f}, {4.5f + kWallT * 0.5f, kWallH, 7.0f}, TEX_CMU_BLOCK, wallCMU);
    // Observation / Interview divider (X = 6.8) with ONE-WAY OBSERVATION WINDOW (Z = 2.6 .. 5.0)
    b.AddWallBox({6.8f - kWallT * 0.5f, 0, 1.0f}, {6.8f + kWallT * 0.5f, kWallH, 2.6f}, TEX_CMU_BLOCK, wallCMU);
    b.AddWindowWallX(6.8f, 2.6f, 5.0f, 0.98f, 2.08f, TEX_CMU_BLOCK, wallCMU, true);
    b.AddWallBox({6.8f - kWallT * 0.5f, 0, 5.0f}, {6.8f + kWallT * 0.5f, kWallH, 7.0f}, TEX_CMU_BLOCK, wallCMU);

    // ==================== 3. RECEPTION AREA ====================
    // L-Shaped Reception Counter (front Z = -5.2, side X = -3.2; open staff gap behind X = -7.9..-6.6 at Z=-2.7)
    {
        // Front counter body (X: -7.5 .. -3.2, Z: -5.3)
        b.AddPart(MESH_BEVEL_BOX, {-5.35f, 0.51f, -5.30f}, {4.30f, 1.02f, 0.58f}, {0, 0, 0}, TEX_WOOD_LAMINATE, 2.5f, {0.72f, 0.66f, 0.58f});
        b.AddPart(MESH_BEVEL_BOX, {-5.35f, 1.06f, -5.30f}, {4.42f, 0.055f, 0.70f}, {0, 0, 0}, TEX_WOOD_LAMINATE, 2.5f, {0.86f, 0.80f, 0.72f});
        b.AddCollider({-7.55f, 0, -5.65f}, {-3.15f, 1.10f, -4.95f});

        // Side return wing (X: -3.2, Z: -5.0 .. -2.9)
        b.AddPart(MESH_BEVEL_BOX, {-3.20f, 0.51f, -3.95f}, {0.58f, 1.02f, 2.10f}, {0, 0, 0}, TEX_WOOD_LAMINATE, 1.8f, {0.72f, 0.66f, 0.58f});
        b.AddPart(MESH_BEVEL_BOX, {-3.20f, 1.06f, -3.95f}, {0.70f, 0.055f, 2.18f}, {0, 0, 0}, TEX_WOOD_LAMINATE, 1.8f, {0.86f, 0.80f, 0.72f});
        b.AddCollider({-3.55f, 0, -5.05f}, {-2.85f, 1.10f, -2.85f});

        // Aluminum posts + protective glass shield above counter
        for (float px : {-7.3f, -5.4f, -3.2f}) {
            b.AddPart(MESH_CYLINDER, {px, 1.54f, -5.46f}, {0.045f, 0.92f, 0.045f}, {0, 0, 0}, TEX_STAINLESS_STEEL, 1.0f, {0.82f, 0.84f, 0.86f});
        }
        b.AddPart(MESH_BEVEL_BOX, {-5.25f, 1.98f, -5.46f}, {4.20f, 0.04f, 0.05f}, {0, 0, 0}, TEX_STAINLESS_STEEL, 1.0f, {0.82f, 0.84f, 0.86f});
        // Glass panels (with speak-through gap at bottom)
        b.AddPart(MESH_QUAD_PANE, {-6.35f, 1.56f, -5.46f}, {1.85f, 0.80f, 1.0f}, {0, 0, 0}, TEX_GLASS_SMUDGE, 1.4f, {0.82f, 0.88f, 0.90f}, 0.20f, 0.0f, 0.0f, true, false);
        b.AddPart(MESH_QUAD_PANE, {-4.30f, 1.56f, -5.46f}, {2.12f, 0.80f, 1.0f}, {0, 0, 0}, TEX_GLASS_SMUDGE, 1.4f, {0.82f, 0.88f, 0.90f}, 0.20f, 0.0f, 0.0f, true, false);

        // Work desk behind counter (X: -6.3 .. -3.8, Z: -4.4)
        b.AddOfficeDesk({-5.85f, 0, -4.35f}, 0.0f, true, true, true);
        b.AddOfficeDesk({-4.25f, 0, -4.35f}, 0.0f, true, false, true);
        b.AddOfficeChair({-5.85f, 0, -3.55f}, XM_PI + 0.15f);
        b.AddOfficeChair({-4.25f, 0, -3.50f}, XM_PI - 0.22f);
        // Filing cabinets behind reception along west wall
        b.AddFilingCabinet({-7.65f, 0, -6.5f}, XM_PIDIV2);
        b.AddFilingCabinet({-7.65f, 0, -5.9f}, XM_PIDIV2);
        b.AddFilingCabinet({-7.65f, 0, -4.4f}, XM_PIDIV2);
    }

    // Waiting Area Chairs (4 linked beam seats along east side of Reception + side table)
    {
        b.AddPart(MESH_BEVEL_BOX, {1.50f, 0.36f, -4.85f}, {0.10f, 0.06f, 2.55f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.25f, 0.26f, 0.28f});
        b.AddPart(MESH_CYLINDER, {1.50f, 0.18f, -6.00f}, {0.05f, 0.36f, 0.05f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.25f, 0.26f, 0.28f});
        b.AddPart(MESH_CYLINDER, {1.50f, 0.18f, -3.70f}, {0.05f, 0.36f, 0.05f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.25f, 0.26f, 0.28f});
        for (int i = 0; i < 4; ++i) {
            float cz = -5.85f + i * 0.66f;
            b.AddPart(MESH_CHAIR_CUSHION, {1.44f, 0.43f, cz}, {0.46f, 0.06f, 0.46f}, {0, -XM_PIDIV2, 0}, TEX_DARK_FABRIC, 1.2f, {0.72f, 0.78f, 0.88f});
            b.AddPart(MESH_CHAIR_CUSHION, {1.65f, 0.68f, cz}, {0.44f, 0.38f, 0.06f}, {-0.08f, -XM_PIDIV2, 0}, TEX_DARK_FABRIC, 1.2f, {0.72f, 0.78f, 0.88f});
        }
        b.AddCollider({1.16f, 0, -6.20f}, {1.82f, 0.90f, -3.50f});

        // Waiting room magazine table + paper
        b.AddPart(MESH_BEVEL_BOX, {1.50f, 0.42f, -2.75f}, {0.52f, 0.035f, 0.52f}, {0, 0, 0}, TEX_WOOD_LAMINATE, 1.0f, {0.78f, 0.72f, 0.66f});
        b.AddPart(MESH_CYLINDER, {1.50f, 0.21f, -2.75f}, {0.05f, 0.42f, 0.05f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.3f, 0.3f, 0.3f});
        b.AddPaperStack({1.50f, 0.44f, -2.75f}, 0.25f, 2);
        b.AddColliderCenter({1.50f, 0.22f, -2.75f}, {0.54f, 0.45f, 0.54f});
    }

    // Reception Signage, Corkboard, Trash bin (all facing cleanly into Reception!)
    b.AddWallPoster({-5.5f, 1.82f, -1.61f}, XM_PI, 1.55f, 0.90f, TEX_SIGN_PRECINCT, true);
    b.AddWallPoster({-2.5f, 1.55f, -7.47f}, 0.0f, 1.15f, 0.82f, TEX_CORKBOARD, true);
    b.AddPart(MESH_TRASH_BIN, {-2.65f, 0.24f, -6.85f}, {0.36f, 0.48f, 0.36f}, {0, 0, 0}, TEX_PLASTIC_DARK, 1.0f, {0.55f, 0.56f, 0.58f});
    b.AddColliderCenter({-2.65f, 0.25f, -6.85f}, {0.38f, 0.50f, 0.38f});
    b.AddExitSign({0.10f, 2.40f, -1.61f}, XM_PI);

    // ==================== 4. MAIN OFFICE ====================
    // 4 Full Workstations in two clean 2-desk rows with wide walking aisles
    b.AddOfficeDesk({4.35f, 0, -5.55f}, 0.0f, true, true, true);
    b.AddOfficeChair({4.35f, 0, -4.75f}, XM_PI + 0.18f);

    b.AddOfficeDesk({7.75f, 0, -5.55f}, 0.0f, false, true, true);
    b.AddOfficeChair({7.75f, 0, -4.72f}, XM_PI - 0.12f);

    b.AddOfficeDesk({4.35f, 0, -3.20f}, XM_PI, false, true, true);
    b.AddOfficeChair({4.35f, 0, -3.98f}, 0.24f);

    b.AddOfficeDesk({7.75f, 0, -3.20f}, XM_PI, true, false, true);
    b.AddOfficeChair({7.75f, 0, -4.02f}, -0.15f);
    // A fifth workstation lets every station officer respond in the same room.
    b.AddOfficeDesk({3.00f, 0, -2.30f}, XM_PI, false, false, true);
    b.AddOfficeChair({3.00f, 0, -3.08f}, 0.0f);

    // Main Office Filing Cabinets along East Wall
    b.AddFilingCabinet({10.12f, 0, -6.4f}, -XM_PIDIV2);
    b.AddFilingCabinet({10.12f, 0, -5.8f}, -XM_PIDIV2);
    b.AddFilingCabinet({10.12f, 0, -5.2f}, -XM_PIDIV2);
    b.AddFilingCabinet({10.12f, 0, -4.6f}, -XM_PIDIV2);

    // Water Cooler in SW corner of Main Office
    {
        Vec3 wc{2.48f, 0, -6.95f};
        b.AddPart(MESH_BEVEL_BOX, {wc.x, 0.50f, wc.z}, {0.36f, 1.00f, 0.36f}, {0, 0, 0}, TEX_PLASTIC_DARK, 1.0f, {0.82f, 0.84f, 0.86f});
        b.AddPart(MESH_DOME_TANK, {wc.x, 1.24f, wc.z}, {0.29f, 0.48f, 0.29f}, {0, 0, 0}, TEX_GLASS_SMUDGE, 1.0f, {0.62f, 0.78f, 0.88f}, 0.55f, 0.0f, 0.0f, true, false);
        b.AddColliderCenter({wc.x, 0.75f, wc.z}, {0.40f, 1.50f, 0.40f});
    }

    // Bulletin Board, Wall Clock, Safety Poster in Main Office (all facing into Main Office!)
    b.AddWallPoster({6.2f, 1.58f, -7.47f}, 0.0f, 1.65f, 0.95f, TEX_CORKBOARD, true);
    b.AddWallClock({8.4f, 2.18f, -1.61f}, XM_PI);
    b.AddWallPoster({3.5f, 1.56f, -1.61f}, XM_PI, 0.75f, 0.95f, TEX_POSTER_EVAC, true);
    b.AddExitSign({5.8f, 2.40f, -1.61f}, XM_PI);

    // Personal player office (3.0 x 2.5 m), reached from the east end of the corridor.
    {
        b.AddPart(MESH_UNIT_BOX, {12.0f, -0.05f, -0.25f}, {3.0f, 0.10f, 2.5f}, {0, 0, 0}, TEX_CARPET, 2.0f, {0.85f, 0.88f, 0.92f}, 1, 0, 0, false, false);
        b.AddPart(MESH_UNIT_BOX, {12.0f, kWallH + 0.05f, -0.25f}, {3.0f, 0.10f, 2.5f}, {0, 0, 0}, TEX_CEILING_TILE, 2.0f, {0.88f, 0.89f, 0.87f}, 1, 0, 0, false, false);
        b.AddPart(MESH_BEVEL_BOX, {10.50f, 0.004f, -0.15f}, {0.07f, 0.008f, 1.20f}, {0, 0, 0}, TEX_PLASTIC_DARK, 1, {0.30f, 0.30f, 0.30f}, 1, 0, 0, false, false);
        b.AddOfficeDesk({12.78f, 0, 0.05f}, -XM_PIDIV2, true, false, true, true);
        b.AddOfficeChair({11.52f, 0, 0.05f}, XM_PIDIV2, {0.63f, 0.70f, 0.82f});
        b.AddFilingCabinet({13.10f, 0, -1.08f}, -XM_PIDIV2);
        b.AddPart(MESH_TRASH_BIN, {11.00f, 0.22f, -1.18f}, {0.30f, 0.44f, 0.30f}, {0, 0, 0}, TEX_PLASTIC_DARK, 1, {0.58f, 0.60f, 0.62f});
        b.AddColliderCenter({11.00f, 0.22f, -1.18f}, {0.32f, 0.44f, 0.32f});
        b.AddWallPoster({12.15f, 1.72f, 0.97f}, XM_PI, 0.70f, 0.50f, TEX_OFFICE_NAME, true);
        b.AddWallPoster({10.38f, 1.74f, 0.72f}, -XM_PIDIV2, 0.52f, 0.26f, TEX_OFFICE_NAME, true);
        b.AddWallPoster({11.95f, 1.63f, -1.47f}, 0, 0.85f, 0.65f, TEX_CORKBOARD, true);
        b.AddWallClock({13.40f, 2.08f, -0.47f}, -XM_PIDIV2);
        b.AddFluorescentFixture({11.95f, 0, -0.20f}, 0, 2.45f, {0.97f, 0.92f, 0.82f}, 5.0f, true);
        b.AddCeilingVent({12.65f, 0, -0.92f});
    }

    // ==================== 5. CORRIDOR DETAILS ====================
    b.AddFireExtinguisher({3.55f, 0.98f, -1.36f}, 0.0f);
    b.AddColliderCenter({3.55f, 0.95f, -1.34f}, {0.28f, 0.7f, 0.24f});

    b.AddElectricalPanel({-3.65f, 1.48f, 0.86f}, XM_PI);
    b.AddWallPoster({-4.6f, 1.52f, -1.39f}, 0.0f, 0.72f, 0.92f, TEX_POSTER_EVAC, true);
    b.AddWallPoster({0.2f, 1.55f, 0.89f}, XM_PI, 1.10f, 0.76f, TEX_CORKBOARD, true);
    b.AddWallPoster({7.1f, 1.55f, 0.89f}, XM_PI, 0.70f, 0.85f, TEX_SIGN_PRECINCT, true);
    b.AddExitSign({-7.75f, 2.40f, -0.25f}, XM_PIDIV2);
    b.AddPart(MESH_TRASH_BIN, {4.25f, 0.24f, -1.20f}, {0.34f, 0.48f, 0.34f}, {0, 0, 0}, TEX_PLASTIC_DARK, 1.0f, {0.58f, 0.60f, 0.62f});
    b.AddColliderCenter({4.25f, 0.25f, -1.20f}, {0.38f, 0.50f, 0.38f});

    // Corridor wall-mounted bulkhead lights
    for (float sx : {-5.0f, 0.0f, 4.4f, 9.6f}) {
        b.AddPart(MESH_BEVEL_BOX, {sx, 2.15f, -1.38f}, {0.26f, 0.14f, 0.07f}, {0, 0, 0}, TEX_FLUORESCENT, 1.0f, {0.95f, 0.95f, 0.88f}, 1.0f, 1.6f, 0.0f, false, false);
    }

    // ==================== 6. INTERVIEW ROOM (X: 6.8..10.5, Z: 1.0..7.0) ====================
    {
        // Stainless Steel Interview Table at (8.65, 0, 4.0)
        Vec3 tp{8.65f, 0, 4.0f};
        b.AddPart(MESH_BEVEL_BOX, {tp.x, 0.75f, tp.z}, {1.45f, 0.045f, 0.85f}, {0, 0, 0}, TEX_STAINLESS_STEEL, 1.4f, {0.88f, 0.90f, 0.92f});
        b.AddPart(MESH_CYLINDER, {tp.x - 0.58f, 0.37f, tp.z - 0.30f}, {0.06f, 0.74f, 0.06f}, {0, 0, 0}, TEX_STAINLESS_STEEL, 1.0f, {0.75f, 0.77f, 0.80f});
        b.AddPart(MESH_CYLINDER, {tp.x + 0.58f, 0.37f, tp.z - 0.30f}, {0.06f, 0.74f, 0.06f}, {0, 0, 0}, TEX_STAINLESS_STEEL, 1.0f, {0.75f, 0.77f, 0.80f});
        b.AddPart(MESH_CYLINDER, {tp.x - 0.58f, 0.37f, tp.z + 0.30f}, {0.06f, 0.74f, 0.06f}, {0, 0, 0}, TEX_STAINLESS_STEEL, 1.0f, {0.75f, 0.77f, 0.80f});
        b.AddPart(MESH_CYLINDER, {tp.x + 0.58f, 0.37f, tp.z + 0.30f}, {0.06f, 0.74f, 0.06f}, {0, 0, 0}, TEX_STAINLESS_STEEL, 1.0f, {0.75f, 0.77f, 0.80f});
        // Floor anchor ring + audio recorder + manila folder on table
        b.AddPart(MESH_CYLINDER, {tp.x, 0.785f, tp.z}, {0.07f, 0.025f, 0.07f}, {0, 0, 0}, TEX_STAINLESS_STEEL, 1.0f, {0.82f, 0.84f, 0.86f});
        b.AddPaperStack({tp.x + 0.35f, 0.775f, tp.z + 0.14f}, 0.2f, 2);
        b.AddColliderCenter({tp.x, 0.40f, tp.z}, {1.48f, 0.80f, 0.88f});

        // 3 rigid interview chairs (1 suspect side, 2 detective side)
        auto addSimpleChair = [&](Vec3 cp, float yaw) {
            float c = std::cos(-yaw), s = std::sin(-yaw);
            auto lp = [&](float lx, float ly, float lz) -> Vec3 {
                return {cp.x + lx * c - lz * s, cp.y + ly, cp.z + lx * s + lz * c};
            };
            for (float lx : {-0.20f, 0.20f}) {
                for (float lz : {-0.20f, 0.20f}) {
                    b.AddPart(MESH_CYLINDER, lp(lx, 0.22f, lz), {0.03f, 0.44f, 0.03f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.5f, 0.52f, 0.55f});
                }
            }
            b.AddPart(MESH_CHAIR_CUSHION, lp(0, 0.45f, 0), {0.44f, 0.05f, 0.44f}, {0, yaw, 0}, TEX_PLASTIC_DARK, 1.0f, {0.65f, 0.68f, 0.72f});
            b.AddPart(MESH_CHAIR_CUSHION, lp(0, 0.70f, -0.20f), {0.42f, 0.34f, 0.05f}, {-0.08f, yaw, 0}, TEX_PLASTIC_DARK, 1.0f, {0.65f, 0.68f, 0.72f});
            b.AddColliderCenter({cp.x, 0.45f, cp.z}, {0.48f, 0.90f, 0.48f});
        };
        addSimpleChair({8.65f, 0, 4.78f}, XM_PI);
        addSimpleChair({8.32f, 0, 3.22f}, 0.14f);
        addSimpleChair({8.98f, 0, 3.25f}, -0.18f);
    }

    // ==================== 7. OBSERVATION BOOTH (X: 4.5..6.8, Z: 1.0..7.0) ====================
    {
        // Observation counter under one-way window + monitor + chair
        b.AddPart(MESH_BEVEL_BOX, {6.35f, 0.74f, 3.80f}, {0.64f, 0.045f, 2.20f}, {0, 0, 0}, TEX_WOOD_LAMINATE, 1.4f, {0.62f, 0.58f, 0.54f});
        b.AddPart(MESH_BEVEL_BOX, {6.35f, 0.37f, 2.80f}, {0.58f, 0.74f, 0.05f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.32f, 0.34f, 0.36f});
        b.AddPart(MESH_BEVEL_BOX, {6.35f, 0.37f, 4.80f}, {0.58f, 0.74f, 0.05f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.32f, 0.34f, 0.36f});
        b.AddCollider({6.00f, 0, 2.70f}, {6.70f, 0.78f, 4.90f});

        b.AddPart(MESH_BEVEL_BOX, {6.45f, 0.94f, 4.35f}, {0.035f, 0.30f, 0.44f}, {0, 0, 0}, TEX_PLASTIC_DARK, 1.0f, {0.88f, 0.88f, 0.88f});
        b.AddPart(MESH_QUAD_PANE, {6.431f, 0.94f, 4.35f}, {0.40f, 0.26f, 1.0f}, {0, -XM_PIDIV2, 0}, TEX_MONITOR_UI, 1.0f, {0.9f, 0.95f, 1.0f}, 1.0f, 0.8f, 0.0f, false, false);
        b.AddOfficeChair({5.75f, 0, 4.35f}, XM_PIDIV2 + 0.15f);
    }

    // ==================== 8. RESTROOM (X: -8.0..-4.0, Z: 1.0..7.0) ====================
    {
        // Vanity counter & 2 porcelain sinks along west wall (X = -7.6)
        b.AddPart(MESH_BEVEL_BOX, {-7.62f, 0.41f, 3.40f}, {0.62f, 0.82f, 2.10f}, {0, 0, 0}, TEX_WOOD_LAMINATE, 1.2f, {0.72f, 0.70f, 0.66f});
        b.AddCollider({-7.95f, 0, 2.35f}, {-7.28f, 0.86f, 4.45f});
        b.AddPart(MESH_SINK_BASIN, {-7.56f, 0.87f, 2.90f}, {0.44f, 0.24f, 0.44f}, {0, XM_PIDIV2, 0}, TEX_CERAMIC_TILE, 1.0f, {0.96f, 0.96f, 0.98f});
        b.AddPart(MESH_CYLINDER, {-7.56f, 0.825f, 2.90f}, {0.26f, 0.01f, 0.26f}, {0, 0, 0}, TEX_CERAMIC_TILE, 1.0f, {0.82f, 0.84f, 0.86f});
        b.AddPart(MESH_SINK_BASIN, {-7.56f, 0.87f, 3.90f}, {0.44f, 0.24f, 0.44f}, {0, XM_PIDIV2, 0}, TEX_CERAMIC_TILE, 1.0f, {0.96f, 0.96f, 0.98f});
        b.AddPart(MESH_CYLINDER, {-7.56f, 0.825f, 3.90f}, {0.26f, 0.01f, 0.26f}, {0, 0, 0}, TEX_CERAMIC_TILE, 1.0f, {0.82f, 0.84f, 0.86f});
        // Mirror frame + smooth silvered mirror pane above vanity
        b.AddPart(MESH_BEVEL_BOX, {-7.96f, 1.52f, 3.40f}, {0.03f, 0.95f, 1.90f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.55f, 0.58f, 0.60f});
        b.AddPart(MESH_QUAD_PANE, {-7.94f, 1.52f, 3.40f}, {1.82f, 0.88f, 1.0f}, {0, XM_PIDIV2, 0}, TEX_GLASS_SMUDGE, 1.0f, {0.65f, 0.70f, 0.72f}, 0.75f, 0.0f, -0.02f, true, false);

        // Two toilet stalls along north wall
        for (int st = 0; st < 2; ++st) {
            float sx = -7.15f + st * 1.45f;
            // Stall divider panel
            b.AddPart(MESH_BEVEL_BOX, {sx + 0.70f, 1.05f, 6.05f}, {0.04f, 1.75f, 1.70f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.68f, 0.72f, 0.74f});
            b.AddColliderCenter({sx + 0.70f, 1.05f, 6.05f}, {0.08f, 1.80f, 1.72f});
            // Front pilaster + hinged open stall door
            b.AddPart(MESH_BEVEL_BOX, {sx + 0.70f, 1.05f, 5.18f}, {0.06f, 1.80f, 0.08f}, {0, 0, 0}, TEX_PAINTED_STEEL, 1.0f, {0.62f, 0.66f, 0.68f});
            b.AddPart(MESH_BEVEL_BOX, {sx + 0.45f, 1.05f, 5.42f}, {0.04f, 1.65f, 0.64f}, {0, -0.65f, 0}, TEX_PAINTED_STEEL, 1.0f, {0.68f, 0.72f, 0.74f});
            // Ceramic toilet
            b.AddPart(MESH_TOILET_BOWL, {sx, 0.38f, 6.52f}, {0.50f, 0.76f, 0.66f}, {0, XM_PI, 0}, TEX_CERAMIC_TILE, 1.0f, {0.96f, 0.96f, 0.98f});
            b.AddColliderCenter({sx, 0.38f, 6.48f}, {0.54f, 0.76f, 0.74f});
        }
    }

    // ==================== 9. STORAGE ROOM (X: -4.0..0.0, Z: 1.0..7.0) ====================
    {
        b.AddShelvingRack({-3.55f, 0, 3.0f}, XM_PIDIV2, 1.50f, 2.05f, 0.50f, true);
        b.AddShelvingRack({-3.55f, 0, 4.8f}, XM_PIDIV2, 1.50f, 2.05f, 0.50f, true);
        b.AddShelvingRack({-1.65f, 0, 6.52f}, 0.0f, 1.80f, 2.05f, 0.52f, true);
        b.AddElectricalPanel({-0.14f, 1.48f, 2.8f}, -XM_PIDIV2);
        // Mop bucket prop
        b.AddPart(MESH_TRASH_BIN, {-0.65f, 0.22f, 5.45f}, {0.42f, 0.44f, 0.36f}, {0, 0.4f, 0}, TEX_PLASTIC_DARK, 1.0f, {0.82f, 0.72f, 0.22f});
        b.AddPart(MESH_CYLINDER, {-0.65f, 0.78f, 5.52f}, {0.03f, 1.35f, 0.03f}, {0.15f, 0, 0}, TEX_WOOD_LAMINATE, 1.0f, {0.8f, 0.75f, 0.65f});
        b.AddColliderCenter({-0.65f, 0.35f, 5.45f}, {0.48f, 0.70f, 0.48f});
    }

    // ==================== 10. EVIDENCE STORAGE (X: 0.0..4.5, Z: 1.0..7.0) ====================
    {
        b.AddShelvingRack({0.45f, 0, 3.4f}, XM_PIDIV2, 1.65f, 2.15f, 0.54f, true);
        b.AddShelvingRack({0.45f, 0, 5.4f}, XM_PIDIV2, 1.65f, 2.15f, 0.54f, true);
        b.AddShelvingRack({2.45f, 0, 6.50f}, 0.0f, 2.00f, 2.15f, 0.54f, true);
        // Evidence intake stainless table
        b.AddPart(MESH_BEVEL_BOX, {3.55f, 0.78f, 3.2f}, {0.75f, 0.045f, 1.40f}, {0, 0, 0}, TEX_STAINLESS_STEEL, 1.2f, {0.86f, 0.88f, 0.90f});
        for (float lx : {-0.32f, 0.32f}) {
            for (float lz : {-0.62f, 0.62f}) {
                b.AddPart(MESH_CYLINDER, {3.55f + lx, 0.39f, 3.2f + lz}, {0.045f, 0.78f, 0.045f}, {0, 0, 0}, TEX_STAINLESS_STEEL, 1.0f, {0.75f, 0.77f, 0.80f});
            }
        }
        b.AddPart(MESH_BEVEL_BOX, {3.55f, 0.94f, 3.45f}, {0.34f, 0.27f, 0.38f}, {0, 0.14f, 0}, TEX_CARDBOARD, 1.0f, {0.95f, 0.92f, 0.88f});
        b.AddPaperStack({3.52f, 0.81f, 2.82f}, -0.2f, 2);
        b.AddColliderCenter({3.55f, 0.42f, 3.2f}, {0.80f, 0.84f, 1.44f});
    }

    // ==================== 11. CEILING VENTS & FLUORESCENT LIGHTING ====================
    // Reception lights (bright, cool-neutral institutional fluorescent)
    b.AddFluorescentFixture({-5.2f, 0, -4.4f}, 0.0f, 2.75f, {0.93f, 0.97f, 1.00f}, 7.8f, true);
    b.AddFluorescentFixture({-0.8f, 0, -4.4f}, 0.0f, 2.60f, {0.92f, 0.96f, 0.99f}, 7.5f, true);
    b.AddCeilingVent({-3.0f, 0, -6.2f});

    // Main Office lights (clear institutional lighting with subtle warm/cool tube difference)
    b.AddFluorescentFixture({4.4f, 0, -4.4f}, 0.0f, 3.05f, {0.94f, 0.97f, 1.00f}, 8.0f, true);
    b.AddFluorescentFixture({8.0f, 0, -4.4f}, 0.0f, 2.85f, {0.96f, 0.95f, 0.90f}, 7.8f, true);
    b.AddCeilingVent({6.2f, 0, -6.3f});

    // Corridor lights (even spacing down the hallway, subtle dimmer end)
    b.AddFluorescentFixture({-5.6f, 0, -0.25f}, 0.0f, 2.15f, {0.90f, 0.95f, 0.96f}, 6.2f, true);
    b.AddFluorescentFixture({-0.8f, 0, -0.25f}, 0.0f, 2.25f, {0.92f, 0.96f, 0.99f}, 6.2f, true);
    b.AddFluorescentFixture({4.2f, 0, -0.25f}, 0.0f, 2.15f, {0.90f, 0.95f, 0.96f}, 6.2f, true);
    b.AddFluorescentFixture({8.5f, 0, -0.25f}, 0.0f, 1.85f, {0.88f, 0.93f, 0.95f}, 5.8f, false, 7.5f, 0.14f);

    // Restroom (cooler greenish-white fluorescent)
    b.AddFluorescentFixture({-6.0f, 0, 3.8f}, XM_PIDIV2, 2.55f, {0.88f, 0.97f, 0.94f}, 6.8f, true);
    b.AddCeilingVent({-5.8f, 0, 6.2f});

    // Storage Room (slightly dimmer with subtle ballast flicker!)
    b.AddFluorescentFixture({-2.0f, 0, 3.8f}, XM_PIDIV2, 1.95f, {0.93f, 0.94f, 0.86f}, 6.4f, true, 11.3f, 0.22f);

    // Evidence Storage
    b.AddFluorescentFixture({2.2f, 0, 3.8f}, XM_PIDIV2, 2.35f, {0.90f, 0.95f, 0.99f}, 6.8f, true);
    b.AddCeilingVent({2.2f, 0, 5.8f});

    // Observation Booth (intentionally dim so one-way glass works naturally!)
    b.AddFluorescentFixture({5.6f, 0, 3.8f}, XM_PIDIV2, 0.72f, {0.78f, 0.86f, 0.95f}, 4.8f, false);

    // Interview Room (bright overhead interrogation troffer directly over metal table)
    b.AddFluorescentFixture({8.65f, 0, 4.0f}, 0.0f, 2.55f, {0.95f, 0.98f, 1.00f}, 6.5f, true);
    b.AddCeilingVent({9.2f, 0, 6.0f});
    b.AddElevatorLobby();
    b.AddBasement();
    b.AddGarageDetails();
    b.AddNightStreet();
    b.AddTransport();
    m_shutterCollider = colliders.size(); b.AddCollider({6.30f, mission::kBasementY, mission::kGarageGateZ - 0.10f},
                                                        {11.70f, mission::kBasementY + mission::kGarageGateHeight, mission::kGarageGateZ + 0.10f});
    for (int floor = 0; floor < 2; ++floor) {
        float y = floor == 0 ? 0.0f : mission::kBasementY;
        m_elevatorCollider[floor * 2] = colliders.size(); b.AddCollider({7.90f, y, -8.99f}, {9.0f, y + 2.18f, -8.85f});
        m_elevatorCollider[floor * 2 + 1] = colliders.size(); b.AddCollider({9.0f, y, -8.99f}, {10.10f, y + 2.18f, -8.85f});
    }
    BuildExitDoorObjects();
    BuildElevatorObjects();
    BuildGearObjects();
    BuildGarageObjects();
}

void StationWorld::BuildExitDoorObjects() {
    exitObjects.clear();
    constexpr float doorZ = -7.59f;
    for (int side = 0; side < 2; ++side) {
        float sign = side == 0 ? 1.0f : -1.0f;
        float hingeX = side == 0 ? -2.13f : -0.27f;
        float yaw = sign * XMConvertToRadians(78.0f) * m_exitAngle;
        XMMATRIX pivot = XMMatrixRotationY(yaw) * XMMatrixTranslation(hingeX, 0.0f, doorZ);
        auto part = [&](MeshId mesh, Vec3 pos, Vec3 scale, Vec3 rot, TexId tex, Vec3 tint, float alpha = 1.0f, bool transparent = false) {
            XMMATRIX local = XMMatrixScaling(scale.x, scale.y, scale.z) * XMMatrixRotationRollPitchYaw(rot.x, rot.y, rot.z) *
                             XMMatrixTranslation(pos.x, pos.y, pos.z);
            XMMATRIX W = local * pivot;
            SceneObject obj{};
            obj.meshId = mesh;
            XMStoreFloat4x4(&obj.gpu.world, W);
            obj.gpu.matData = {static_cast<float>(tex), 1.2f, 0.0f, 0.0f};
            obj.gpu.tint = {tint.x, tint.y, tint.z, alpha};
            obj.transparent = transparent;
            obj.castsShadow = !transparent;
            AABB bounds{{-0.52f, -0.52f, -0.52f}, {0.52f, 0.52f, 0.52f}};
            if (mesh == MESH_QUAD_PANE) bounds = {{-0.5f, -0.5f, -0.02f}, {0.5f, 0.5f, 0.02f}};
            obj.worldBounds = TransformAABB(bounds, W);
            exitObjects.push_back(obj);
        };
        float center = sign * 0.445f;
        part(MESH_QUAD_PANE, {center, 1.15f, 0.0f}, {0.79f, 1.90f, 1.0f}, {}, TEX_GLASS_SMUDGE, {0.72f, 0.80f, 0.84f}, 0.26f, true);
        for (float x : {0.025f, 0.865f}) {
            part(MESH_BEVEL_BOX, {sign * x, 1.10f, 0.0f}, {0.05f, 2.18f, 0.065f}, {}, TEX_STAINLESS_STEEL, {0.65f, 0.67f, 0.70f});
        }
        for (float y : {0.13f, 2.13f}) {
            part(MESH_BEVEL_BOX, {center, y, 0.0f}, {0.89f, 0.08f, 0.065f}, {}, TEX_STAINLESS_STEEL, {0.65f, 0.67f, 0.70f});
        }
        part(MESH_CYLINDER, {center, 1.02f, 0.065f}, {0.04f, 0.72f, 0.04f}, {0, 0, XM_PIDIV2}, TEX_STAINLESS_STEEL, {0.85f, 0.86f, 0.88f});
        AABB leaf{{0.0f, 0.0f, -0.055f}, {0.89f, 2.18f, 0.055f}};
        if (side == 1) leaf = {{-0.89f, 0.0f, -0.055f}, {0.0f, 2.18f, 0.055f}};
        colliders[m_exitCollider[side]] = TransformAABB(leaf, pivot);
    }
}

void StationWorld::UpdateExitDoor(float dt) {
    float target = m_exitOpen ? 1.0f : 0.0f;
    if (std::abs(m_exitAngle - target) < 0.001f) {
        if (m_exitAngle != target) { m_exitAngle = target; BuildExitDoorObjects(); }
        return;
    }
    if (dt <= 0.0f) return;
    m_exitAngle = Lerp(m_exitAngle, target, Clamp(dt * 4.8f, 0.0f, 1.0f));
    BuildExitDoorObjects();
}

void StationWorld::BuildElevatorObjects() {
    elevatorObjects.clear();
    auto part = [&](MeshId mesh, Vec3 pos, Vec3 scale, Vec3 rot, TexId tex, Vec3 tint,
                    float alpha = 1.0f, float emissive = 0.0f, bool transparent = false, bool shadow = true) {
        XMMATRIX W = XMMatrixScaling(scale.x, scale.y, scale.z) * XMMatrixRotationRollPitchYaw(rot.x, rot.y, rot.z) *
                     XMMatrixTranslation(pos.x, pos.y, pos.z);
        SceneObject obj{}; obj.meshId = mesh; XMStoreFloat4x4(&obj.gpu.world, W);
        obj.gpu.matData = {static_cast<float>(tex), 1.0f, emissive, 0.0f}; obj.gpu.tint = {tint.x, tint.y, tint.z, alpha};
        obj.transparent = transparent; obj.castsShadow = shadow;
        AABB local{{-0.52f, -0.52f, -0.52f}, {0.52f, 0.52f, 0.52f}};
        if (mesh == MESH_QUAD_PANE) local = {{-0.5f, -0.5f, -0.02f}, {0.5f, 0.5f, 0.02f}};
        obj.worldBounds = TransformAABB(local, W); elevatorObjects.push_back(obj);
    };
    auto doors = [&](float y, float opening, float z, bool cab) {
        for (int side = 0; side < 2; ++side) {
            float sign = side == 0 ? -1.0f : 1.0f;
            float x = 9.0f + sign * (0.55f + opening * 1.02f);
            part(MESH_BEVEL_BOX, {x, y + 1.10f, z}, {1.10f, 2.18f, 0.075f}, {}, TEX_PAINTED_STEEL,
                 {0.36f, 0.42f, 0.47f});
            part(MESH_BEVEL_BOX, {x, y + 1.10f, z + (cab ? 0.045f : -0.045f)}, {1.02f, 1.90f, 0.025f}, {}, TEX_STAINLESS_STEEL,
                 {0.56f, 0.62f, 0.67f});
            part(MESH_BEVEL_BOX, {x, y + 0.14f, z + (cab ? 0.055f : -0.055f)}, {1.02f, 0.16f, 0.03f}, {}, TEX_PLASTIC_DARK,
                 {0.18f, 0.22f, 0.25f});
            if (!cab) {
                int index = (y < -1.0f ? 2 : 0) + side;
                if (m_elevatorCollider[index] < colliders.size()) colliders[m_elevatorCollider[index]] = {{x - 0.55f, y, z - 0.08f}, {x + 0.55f, y + 2.18f, z + 0.08f}};
            }
        }
    };

    float groundOpening = m_elevatorHeight > -0.5f ? m_elevatorDoorAngle : 0.0f;
    float basementOpening = m_elevatorHeight < -7.5f ? m_elevatorDoorAngle : 0.0f;
    doors(0.0f, groundOpening, -8.88f, false);
    doors(mission::kBasementY, basementOpening, -8.88f, false);

    const float y = m_elevatorHeight;
    part(MESH_BEVEL_BOX, {9.0f, y - 0.045f, -10.25f}, {2.60f, 0.10f, 2.65f}, {}, TEX_PAINTED_STEEL, {0.32f, 0.38f, 0.42f});
    part(MESH_UNIT_BOX, {9.0f, y + 0.008f, -10.25f}, {2.35f, 0.015f, 2.42f}, {}, TEX_VCT_FLOOR, {0.61f, 0.67f, 0.70f}, 1, 0, false, false);
    part(MESH_BEVEL_BOX, {7.72f, y + 1.30f, -10.25f}, {0.10f, 2.60f, 2.65f}, {}, TEX_STAINLESS_STEEL, {0.48f, 0.55f, 0.60f});
    part(MESH_BEVEL_BOX, {10.28f, y + 1.30f, -10.25f}, {0.10f, 2.60f, 2.65f}, {}, TEX_STAINLESS_STEEL, {0.48f, 0.55f, 0.60f});
    part(MESH_BEVEL_BOX, {9.0f, y + 2.58f, -10.25f}, {2.65f, 0.10f, 2.65f}, {}, TEX_PAINTED_STEEL, {0.25f, 0.32f, 0.38f});
    part(MESH_TROFFER_TUBE, {9.0f, y + 2.48f, -10.25f}, {1.10f, 0.12f, 0.42f}, {}, TEX_FLUORESCENT, {0.82f, 0.92f, 1.0f}, 1, 2.6f, false, false);
    part(MESH_BEVEL_BOX, {7.88f, y + 1.25f, -11.57f}, {0.28f, 2.50f, 0.12f}, {}, TEX_STAINLESS_STEEL, {0.48f, 0.55f, 0.60f});
    part(MESH_BEVEL_BOX, {10.12f, y + 1.25f, -11.57f}, {0.28f, 2.50f, 0.12f}, {}, TEX_STAINLESS_STEEL, {0.48f, 0.55f, 0.60f});
    part(MESH_BEVEL_BOX, {9.0f, y + 0.28f, -11.57f}, {2.00f, 0.56f, 0.12f}, {}, TEX_STAINLESS_STEEL, {0.48f, 0.55f, 0.60f});
    part(MESH_BEVEL_BOX, {9.0f, y + 2.35f, -11.57f}, {2.00f, 0.35f, 0.12f}, {}, TEX_STAINLESS_STEEL, {0.48f, 0.55f, 0.60f});
    part(MESH_QUAD_PANE, {9.0f, y + 1.35f, -11.53f}, {1.85f, 1.50f, 1.0f}, {}, TEX_STAINLESS_STEEL, {0.30f, 0.37f, 0.42f}, 1.0f, 0, false, false);
    for (float x : {7.86f, 10.14f}) {
        part(MESH_CYLINDER, {x, y + 1.00f, -10.25f}, {0.045f, 1.75f, 0.045f}, {XM_PIDIV2, 0, 0}, TEX_STAINLESS_STEEL, {0.74f, 0.80f, 0.84f});
        for (float z : {-10.95f, -9.55f}) part(MESH_BEVEL_BOX, {x, y + 0.92f, z}, {0.06f, 0.20f, 0.08f}, {}, TEX_STAINLESS_STEEL, {0.68f, 0.75f, 0.80f});
    }
    part(MESH_BEVEL_BOX, {10.18f, y + 1.25f, -9.38f}, {0.10f, 0.42f, 0.30f}, {}, TEX_PLASTIC_DARK, {0.18f, 0.22f, 0.27f});
    part(MESH_QUAD_PANE, {10.115f, y + 1.28f, -9.38f}, {0.25f, 0.32f, 1.0f}, {0, -XM_PIDIV2, 0}, TEX_ELEVATOR_SIGN, {0.95f, 0.96f, 0.92f}, 1, 0.2f, false, false);
    part(MESH_BEVEL_BOX, {10.09f, y + 1.12f, -9.38f}, {0.045f, 0.08f, 0.09f}, {}, TEX_FLUORESCENT,
         m_elevatorHeight < -0.5f ? Vec3{1.0f, 0.63f, 0.18f} : Vec3{0.40f, 0.95f, 0.55f}, 1, 2.0f, false, false);
    doors(y, m_elevatorDoorAngle, -9.02f, true);
}

void StationWorld::UpdateElevator(float dt) {
    float target = m_elevatorDoorsOpen ? 1.0f : 0.0f;
    if (std::abs(m_elevatorDoorAngle - target) < 0.001f) {
        if (m_elevatorDoorAngle != target) { m_elevatorDoorAngle = target; BuildElevatorObjects(); }
        return;
    }
    if (dt <= 0.0f) return;
    m_elevatorDoorAngle = Lerp(m_elevatorDoorAngle, target, Clamp(dt * 3.6f, 0.0f, 1.0f));
    BuildElevatorObjects();
}

void StationWorld::SetElevatorHeight(float y) {
    if (std::abs(m_elevatorHeight - y) < 0.0001f) return;
    m_elevatorHeight = y;
    if (m_elevatorLight < lights.size()) { lights[m_elevatorLight].posA.y = y + 2.35f; lights[m_elevatorLight].posB.y = y + 2.35f; }
    BuildElevatorObjects();
}

void StationWorld::BuildGearObjects() {
    gearObjects.clear();
    if (m_gearTaken) return;
    auto part = [&](MeshId mesh, Vec3 pos, Vec3 scale, Vec3 rot, TexId tex, Vec3 tint, float emissive = 0.0f) {
        XMMATRIX W = XMMatrixScaling(scale.x, scale.y, scale.z) * XMMatrixRotationRollPitchYaw(rot.x, rot.y, rot.z) *
                     XMMatrixTranslation(pos.x, pos.y, pos.z);
        SceneObject obj{}; obj.meshId = mesh; XMStoreFloat4x4(&obj.gpu.world, W);
        obj.gpu.matData = {static_cast<float>(tex), 1.0f, emissive, 0.0f}; obj.gpu.tint = {tint.x, tint.y, tint.z, 1.0f};
        obj.worldBounds = TransformAABB({{-0.52f, -0.52f, -0.52f}, {0.52f, 0.52f, 0.52f}}, W); gearObjects.push_back(obj);
    };
    const float y = mission::kBasementY;
    part(MESH_BEVEL_BOX, {13.03f, y + 1.18f, -5.42f}, {0.17f, 0.52f, 0.45f}, {}, TEX_TACTICAL_GEAR, {0.18f, 0.23f, 0.26f});
    for (float z : {-5.57f, -5.42f, -5.27f}) part(MESH_BEVEL_BOX, {12.93f, y + 1.08f, z}, {0.07f, 0.17f, 0.10f}, {}, TEX_TACTICAL_GEAR, {0.25f, 0.32f, 0.35f});
    for (float z : {-5.60f, -5.24f}) part(MESH_BEVEL_BOX, {13.00f, y + 1.48f, z}, {0.10f, 0.10f, 0.12f}, {}, TEX_TACTICAL_GEAR, {0.22f, 0.28f, 0.30f});
    part(MESH_BEVEL_BOX, {12.98f, y + 1.32f, -4.95f}, {0.13f, 0.18f, 0.11f}, {}, TEX_PLASTIC_DARK, {0.14f, 0.18f, 0.22f});
    part(MESH_CYLINDER, {12.98f, y + 1.67f, -4.95f}, {0.045f, 0.48f, 0.045f}, {}, TEX_STAINLESS_STEEL, {0.30f, 0.35f, 0.40f});
    part(MESH_BEVEL_BOX, {12.98f, y + 1.10f, -4.95f}, {0.12f, 0.28f, 0.10f}, {0, 0, -0.10f}, TEX_PLASTIC_DARK, {0.16f, 0.20f, 0.24f});
    part(MESH_BEVEL_BOX, {12.91f, y + 1.23f, -4.95f}, {0.09f, 0.18f, 0.08f}, {0, 0, 0.18f}, TEX_PLASTIC_DARK, {0.18f, 0.22f, 0.26f});
}

void StationWorld::SetGearTaken(bool taken) {
    if (m_gearTaken == taken) return;
    m_gearTaken = taken;
    BuildGearObjects();
}

void StationWorld::BuildGarageObjects() {
    garageObjects.clear();
    auto part = [&](MeshId mesh, Vec3 pos, Vec3 scale, Vec3 rot, TexId tex, Vec3 tint, float emissive = 0.0f) {
        XMMATRIX W = XMMatrixScaling(scale.x, scale.y, scale.z) * XMMatrixRotationRollPitchYaw(rot.x, rot.y, rot.z) * XMMatrixTranslation(pos.x, pos.y, pos.z);
        SceneObject obj{}; obj.meshId = mesh; XMStoreFloat4x4(&obj.gpu.world, W);
        obj.gpu.matData = {static_cast<float>(tex), 1.0f, emissive, 0.0f}; obj.gpu.tint = {tint.x, tint.y, tint.z, 1.0f};
        obj.worldBounds = TransformAABB({{-0.52f, -0.52f, -0.52f}, {0.52f, 0.52f, 0.52f}}, W); garageObjects.push_back(obj);
    };
    const float y = mission::kBasementY + mission::kGarageGateHeight * m_shutterAngle;
    part(MESH_BEVEL_BOX, {9.0f, y + mission::kGarageGateHeight * 0.5f, mission::kGarageGateZ},
         {mission::kGarageGateWidth, mission::kGarageGateHeight, 0.13f}, {}, TEX_SHUTTER, {0.80f, 0.88f, 0.96f});
    for (int i = 0; i < 11; ++i) {
        part(MESH_BEVEL_BOX, {9.0f, y + 0.16f + i * 0.32f, mission::kGarageGateZ - 0.085f},
             {mission::kGarageGateWidth - 0.10f, 0.045f, 0.055f}, {}, TEX_PAINTED_STEEL, {0.27f, 0.34f, 0.40f});
    }
    part(MESH_BEVEL_BOX, {9.0f, y + 0.10f, mission::kGarageGateZ - 0.10f}, {mission::kGarageGateWidth - 0.05f, 0.14f, 0.10f}, {}, TEX_PLASTIC_DARK, {0.14f, 0.20f, 0.25f});
    for (float x : {6.05f, 11.95f}) {
        part(MESH_BEVEL_BOX, {x, mission::kBasementY + 2.60f, mission::kGarageGateZ - 0.18f}, {0.18f, 0.35f, 0.15f}, {}, TEX_PLASTIC_DARK, {0.12f, 0.16f, 0.20f});
        part(MESH_CYLINDER, {x, mission::kBasementY + 2.60f, mission::kGarageGateZ - 0.27f}, {0.09f, 0.08f, 0.09f}, {XM_PIDIV2, 0, 0}, TEX_FLUORESCENT,
             m_shutterOpen ? Vec3{0.25f, 0.90f, 0.46f} : Vec3{0.95f, 0.22f, 0.13f}, 2.2f);
    }
    if (m_shutterCollider < colliders.size()) colliders[m_shutterCollider] = {{6.30f, y, mission::kGarageGateZ - 0.10f},
                                                                                 {11.70f, y + mission::kGarageGateHeight, mission::kGarageGateZ + 0.10f}};
}

void StationWorld::UpdateShutter(float dt) {
    float target = m_shutterOpen ? 1.0f : 0.0f;
    if (std::abs(m_shutterAngle - target) < 0.001f) {
        if (m_shutterAngle != target) { m_shutterAngle = target; BuildGarageObjects(); }
        return;
    }
    if (dt <= 0.0f) return;
    m_shutterAngle = Lerp(m_shutterAngle, target, Clamp(dt * 1.15f, 0.0f, 1.0f));
    BuildGarageObjects();
}

void StationWorld::UpdateTransportLights(float time) {
    for (int side = 0; side < 2; ++side) {
        if (m_transportBeacon[side] >= transportObjects.size()) continue;
        float phase = std::fmod(time * 2.0f + (side ? 0.5f : 0.0f), 1.0f);
        float flash = phase < 0.18f ? 0.75f + 0.25f * std::sin(phase / 0.18f * XM_PI) : 0.12f;
        transportObjects[m_transportBeacon[side]].gpu.matData.z = 0.45f + flash * 3.0f;
    }
}

void StationWorld::SetTransportTravel(float travel) {
    travel = std::max(0.0f, travel);
    float delta = travel - m_transportTravel;
    if (std::abs(delta) < 0.00001f) return;
    m_transportTravel = travel;
    for (auto& obj : transportObjects) {
        obj.gpu.world._43 += delta; obj.worldBounds.min.z += delta; obj.worldBounds.max.z += delta;
    }
    for (size_t index : m_transportColliders) if (index < colliders.size()) {
        colliders[index].min.z += delta; colliders[index].max.z += delta;
    }
    if (m_transportLight < lights.size()) { lights[m_transportLight].posA.z += delta; lights[m_transportLight].posB.z += delta; }
}

float StationWorld::FloorHeightAt(const Vec3& p) const {
    if (p.y >= -1.0f) return 0.0f;
    return mission::TransportFloorHeight(p, m_transportTravel);
}

SurfaceType StationWorld::GetSurfaceAt(const Vec3& p) const {
    if (mission::InsideTransport(p, m_transportTravel)) return SURFACE_VCT;
    if (p.y < -1.0f || p.z < -7.65f) return SURFACE_CONCRETE;
    if (p.x > 10.5f && p.z >= -1.5f && p.z <= 1.0f) return SURFACE_CARPET;
    if (p.z > 1.0f) {
        if (p.x < -4.0f) return SURFACE_CERAMIC;
        if (p.x < 4.5f) return SURFACE_CONCRETE;
        if (p.x < 6.8f) return SURFACE_CARPET;
        return SURFACE_VCT;
    }
    if (p.z < -1.5f && p.x > 2.0f) return SURFACE_CARPET;
    return SURFACE_VCT;
}

std::string StationWorld::GetRoomName(const Vec3& p) const {
    if (mission::InsideElevator(p)) return p.y < -1.0f ? "Elevator / B1" : "Elevator / Ground";
    float localZ = p.z - m_transportTravel;
    if (p.y < -1.0f && p.x > 7.8f && p.x < 10.2f && localZ > mission::kTruckRampStart && localZ < mission::kTruckFrontZ) return "SWAT Transport";
    if (mission::InBasement(p)) return "SWAT Basement";
    if (p.y < -1.0f && p.z >= mission::kBasementMaxZ && p.z < mission::kStreetEndZ) return "Night Street / Rain";
    if (p.x > 7.5f && p.x < 10.5f && p.z < -7.5f && p.z > -9.0f) return "Elevator Lobby";
    if (p.z < -7.65f) return "Exterior Porch";
    if (p.x > 10.5f && p.z >= -1.5f && p.z <= 1.0f) return "Personal Office";
    if (p.z >= -1.5f && p.z <= 1.0f) return "Corridor";
    if (p.z < -1.5f) {
        return (p.x < 2.0f) ? "Reception Area" : "Main Office";
    }
    if (p.x < -4.0f) return "Restroom";
    if (p.x < 0.0f) return "Storage Room";
    if (p.x < 4.5f) return "Evidence Storage";
    if (p.x < 6.8f) return "Observation Booth";
    return "Interview Room";
}

} // namespace be
