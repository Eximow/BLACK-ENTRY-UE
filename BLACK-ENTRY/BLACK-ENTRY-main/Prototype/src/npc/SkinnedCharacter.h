#pragma once
#include "core/Math.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace be {

using Microsoft::WRL::ComPtr;

static constexpr int kCharBones = 23;

#pragma pack(push, 1)
struct SkinnedVertex {
    float pos[3];
    float normal[3];
    float uv[2];
    uint8_t boneIdx[4];
    float boneWgt[4];
    float blinkDelta[3];
    float browDelta[3];
    float mouthDelta[3];
    uint32_t matId;
};
#pragma pack(pop)
static_assert(sizeof(SkinnedVertex) == 92, "SkinnedVertex size mismatch");

struct SkinnedOfficerAsset {
    ComPtr<ID3D11Buffer> vb;
    ComPtr<ID3D11Buffer> ib;
    uint32_t indexCount = 0;
    uint32_t eyeTexIdx = 0;
    Vec3 hairColor{0.14f, 0.10f, 0.08f};
    std::array<Vec3, kCharBones> restJoints{};
    ComPtr<ID3D11ShaderResourceView> faceAlbedo;
    ComPtr<ID3D11ShaderResourceView> faceNormal;
    ComPtr<ID3D11ShaderResourceView> faceArm;
};

struct SkinnedDrawCmd {
    int officerIdx = 0;
    XMMATRIX world = XMMatrixIdentity();
    XMFLOAT4 morphWeights{0, 0, 0, 0}; // x=blink, y=brow, z=mouth, w=SWAT uniform
    float variant = 0.0f;
    std::array<XMFLOAT4X4, 24> bones{};
    AABB worldBounds{};
};

class SkinnedCharacterLibrary {
public:
    bool Init(ID3D11Device* device, ID3D11DeviceContext* ctx);

    int Count() const { return static_cast<int>(m_officers.size()); }
    const SkinnedOfficerAsset& Officer(int idx) const { return m_officers[idx]; }
    const std::array<int, kCharBones>& BoneParents() const { return m_boneParents; }

    ID3D11ShaderResourceView* UniformAlbedo() const { return m_unifAlb.Get(); }
    ID3D11ShaderResourceView* UniformNormal() const { return m_unifNrm.Get(); }
    ID3D11ShaderResourceView* UniformArm() const { return m_unifArm.Get(); }
    ID3D11ShaderResourceView* EyeSRV(uint32_t idx) const { return m_eyeTex[idx % 3].Get(); }

private:
    bool LoadTexturePNG(ID3D11Device* device, ID3D11DeviceContext* ctx, const wchar_t* resourceName,
                        const std::wstring& path, bool srgb, ComPtr<ID3D11ShaderResourceView>& outSRV);

    std::array<int, kCharBones> m_boneParents{};
    std::vector<SkinnedOfficerAsset> m_officers;
    ComPtr<ID3D11ShaderResourceView> m_unifAlb;
    ComPtr<ID3D11ShaderResourceView> m_unifNrm;
    ComPtr<ID3D11ShaderResourceView> m_unifArm;
    ComPtr<ID3D11ShaderResourceView> m_eyeTex[3];
};

} // namespace be
