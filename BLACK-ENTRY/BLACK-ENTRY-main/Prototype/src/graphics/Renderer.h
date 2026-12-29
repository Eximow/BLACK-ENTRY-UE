#pragma once
#include "core/Math.h"
#include "graphics/D3DContext.h"
#include "graphics/MeshGen.h"
#include "graphics/ShaderLibrary.h"
#include "graphics/TextureGen.h"
#include "graphics/HudRenderer.h"
#include "npc/SkinnedCharacter.h"
#include <vector>

namespace be {

struct RenderInstanceGPU {
    XMFLOAT4X4 world;
    XMFLOAT4 matData; // x=texId, y=uvScale, z=emissiveMul, w=roughBias
    XMFLOAT4 tint;    // rgb=tint, a=alpha
};

struct SceneObject {
    MeshId meshId = MESH_UNIT_BOX;
    RenderInstanceGPU gpu{};
    AABB worldBounds{};
    bool transparent = false;
    bool castsShadow = true;
};

struct StationLight {
    Vec3 posA{0, 2.75f, 0};
    Vec3 posB{0, 2.75f, 0};
    float range = 7.0f;
    float baseIntensity = 2.0f;
    Vec3 color{0.92f, 0.96f, 1.0f};
    int shadowTileIdx = -1; // 0..15 or -1
    XMMATRIX lightVP = XMMatrixIdentity();
    float flickerFreq = 0.0f;
    float flickerAmp = 0.0f;
    float phase = 0.0f;
};

struct FlashlightState {
    bool enabled = false;
    float blend = 0.0f;
    Vec3 pos{0, 1.3f, 0};
    Vec3 dir{0, 0, 1};
    float range = 18.0f;
    float intensity = 6.5f;
    float lensDistort = 0.11f;
    float exertion = 0.0f;
};

struct RenderStats {
    uint32_t totalObjects = 0;
    uint32_t visibleOpaque = 0;
    uint32_t visibleTransparent = 0;
    uint32_t drawCalls = 0;
};

class Renderer {
public:
    bool Init(D3DContext* ctx);
    void Shutdown();

    void SetScene(std::vector<SceneObject> objects, std::vector<StationLight> lights);
    void SetTransportLight(size_t index, const StationLight& light) { if (index < m_lights.size()) m_lights[index] = light; }
    void BakeShadowAtlas();

    void RenderFrame(const XMMATRIX& view, const XMMATRIX& proj, const Vec3& camPos, float timeSec,
                     const FlashlightState& flash = FlashlightState{},
                     const std::vector<SceneObject>* dynamicObjects = nullptr,
                     const std::vector<SkinnedDrawCmd>* skinnedOfficers = nullptr,
                     const HudFrame* hud = nullptr);

    const SkinnedCharacterLibrary& Characters() const { return m_characters; }
    const RenderStats& Stats() const { return m_stats; }
    void SetExposure(float e) { m_exposure = e; }
    void SetSSAOStrength(float s) { m_ssaoStrength = s; }
    void SetSSRStrength(float s) { m_ssrStrength = s; }
    void SetTransportSpeed(float speed) { m_transportSpeed = speed; }

private:
    struct alignas(16) FrameCB {
        XMFLOAT4X4 viewProj;
        XMFLOAT4X4 view;
        XMFLOAT4X4 proj;
        XMFLOAT4X4 invProj;
        XMFLOAT4X4 invView;
        XMFLOAT4 cameraPosTime;
        XMFLOAT4 internalRes;
        XMFLOAT4 lightCounts;
        XMFLOAT4 fogAmbient;
        XMFLOAT4 flashPosRange;
        XMFLOAT4 flashDirInt;
        XMFLOAT4 flashCone;
        XMFLOAT4X4 flashVP;
        XMFLOAT4 patrolFeet[2];
        XMFLOAT4 weather;
    };

    struct alignas(16) TubeLightGPU {
        XMFLOAT4 posA;
        XMFLOAT4 posB;
        XMFLOAT4 colorShadow;
        XMFLOAT4X4 lightVP;
    };

    struct alignas(16) SkinnedCBGPU {
        XMFLOAT4X4 world;
        XMFLOAT4 morphWeights;
        XMFLOAT4 hairColor;
        XMFLOAT4X4 bones[24];
    };

    void UpdateFrameCB(const XMMATRIX& view, const XMMATRIX& proj, const Vec3& camPos, float timeSec,
                       const FlashlightState& flash, const XMMATRIX& flashVP);
    void RenderFlashlightShadow(const FlashlightState& flash, const XMMATRIX& flashVP,
                                const std::vector<SceneObject>* dynamicObjects,
                                const std::vector<SkinnedDrawCmd>* skinnedOfficers);
    void UpdateLightsBuffer(float timeSec);
    void DrawInstancedBatch(MeshId meshId, uint32_t startInstance, uint32_t count);
    void DrawSkinnedOfficers(const Frustum& frustum, const std::vector<SkinnedDrawCmd>* skinnedOfficers, bool shadowOnly);

    D3DContext* m_ctx = nullptr;
    ShaderLibrary m_shaders;
    TextureLibrary m_textures;
    MeshLibrary m_meshes;
    SkinnedCharacterLibrary m_characters;
    HudRenderer m_hud;
    XMFLOAT4 m_patrolFeet[2]{};

    ComPtr<ID3D11Buffer> m_frameCB;
    ComPtr<ID3D11Buffer> m_skinnedCB;
    ComPtr<ID3D11Buffer> m_instanceVB;
    ComPtr<ID3D11Buffer> m_lightsSB;
    ComPtr<ID3D11ShaderResourceView> m_lightsSRV;

    std::vector<SceneObject> m_objects;
    std::vector<StationLight> m_lights;
    std::vector<RenderInstanceGPU> m_scratchInstances;

    uint32_t m_maxInstances = 16384;
    static constexpr uint32_t kMaxLights = 64;

    float m_exposure = 1.08f;
    float m_ssaoStrength = 1.05f;
    float m_ssrStrength = 0.72f;
    float m_transportSpeed = 0.0f;
    RenderStats m_stats{};
};

} // namespace be
