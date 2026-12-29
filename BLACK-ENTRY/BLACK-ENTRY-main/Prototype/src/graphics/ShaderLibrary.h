#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <string>

namespace be {

using Microsoft::WRL::ComPtr;

class ShaderLibrary {
public:
    bool Init(ID3D11Device* device);

    ID3D11VertexShader* SceneVS() const { return m_sceneVS.Get(); }
    ID3D11PixelShader* ScenePS() const { return m_scenePS.Get(); }
    ID3D11PixelShader* TransparentPS() const { return m_transparentPS.Get(); }
    ID3D11InputLayout* SceneLayout() const { return m_sceneLayout.Get(); }

    ID3D11VertexShader* ShadowVS() const { return m_shadowVS.Get(); }

    ID3D11VertexShader* SkinnedVS() const { return m_skinnedVS.Get(); }
    ID3D11VertexShader* SkinnedShadowVS() const { return m_skinnedShadowVS.Get(); }
    ID3D11PixelShader* SkinnedPS() const { return m_skinnedPS.Get(); }
    ID3D11InputLayout* SkinnedLayout() const { return m_skinnedLayout.Get(); }

    ID3D11VertexShader* FullscreenVS() const { return m_fullscreenVS.Get(); }
    ID3D11PixelShader* SSAOPS() const { return m_ssaoPS.Get(); }
    ID3D11PixelShader* BlurHPS() const { return m_blurHPS.Get(); }
    ID3D11PixelShader* BlurVPS() const { return m_blurVPS.Get(); }
    ID3D11PixelShader* SSRPS() const { return m_ssrPS.Get(); }
    ID3D11PixelShader* BloomPrefilterPS() const { return m_bloomPrefilterPS.Get(); }
    ID3D11PixelShader* PostUpscalePS() const { return m_postUpscalePS.Get(); }

private:
    bool CompileShader(const char* source, const char* entry, const char* target, ID3DBlob** outBlob);

    ComPtr<ID3D11VertexShader> m_sceneVS;
    ComPtr<ID3D11PixelShader> m_scenePS;
    ComPtr<ID3D11PixelShader> m_transparentPS;
    ComPtr<ID3D11InputLayout> m_sceneLayout;

    ComPtr<ID3D11VertexShader> m_shadowVS;

    ComPtr<ID3D11VertexShader> m_skinnedVS;
    ComPtr<ID3D11VertexShader> m_skinnedShadowVS;
    ComPtr<ID3D11PixelShader> m_skinnedPS;
    ComPtr<ID3D11InputLayout> m_skinnedLayout;

    ComPtr<ID3D11VertexShader> m_fullscreenVS;
    ComPtr<ID3D11PixelShader> m_ssaoPS;
    ComPtr<ID3D11PixelShader> m_blurHPS;
    ComPtr<ID3D11PixelShader> m_blurVPS;
    ComPtr<ID3D11PixelShader> m_ssrPS;
    ComPtr<ID3D11PixelShader> m_bloomPrefilterPS;
    ComPtr<ID3D11PixelShader> m_postUpscalePS;
};

} // namespace be
