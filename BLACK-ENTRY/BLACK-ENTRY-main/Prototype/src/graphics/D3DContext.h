#pragma once
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <cstdint>
#include <string>

namespace be {

using Microsoft::WRL::ComPtr;

struct RenderTarget2D {
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11ShaderResourceView> srv;
    uint32_t width = 0;
    uint32_t height = 0;

    void Reset() {
        srv.Reset();
        rtv.Reset();
        texture.Reset();
        width = height = 0;
    }
};

struct DepthTarget2D {
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11DepthStencilView> dsv;
    ComPtr<ID3D11ShaderResourceView> srv;
    uint32_t width = 0;
    uint32_t height = 0;

    void Reset() {
        srv.Reset();
        dsv.Reset();
        texture.Reset();
        width = height = 0;
    }
};

class D3DContext {
public:
    bool Init(HWND hwnd, uint32_t windowW, uint32_t windowH, uint32_t internalW, uint32_t internalH);
    void Shutdown();

    void ResizeWindow(uint32_t windowW, uint32_t windowH);
    void SetInternalResolution(uint32_t internalW, uint32_t internalH);

    void Present(bool vsync);
    bool SaveBackbufferPNG(const std::wstring& filePath);

    ID3D11Device* Device() const { return m_device.Get(); }
    ID3D11DeviceContext* Context() const { return m_context.Get(); }
    ID3D11RenderTargetView* BackbufferRTV() const { return m_backbufferRTV.Get(); }

    uint32_t WindowWidth() const { return m_windowW; }
    uint32_t WindowHeight() const { return m_windowH; }
    uint32_t InternalWidth() const { return m_internalW; }
    uint32_t InternalHeight() const { return m_internalH; }

    const RenderTarget2D& HDRColor() const { return m_hdrColor; }
    const RenderTarget2D& SceneCopy() const { return m_sceneCopy; }
    const RenderTarget2D& NormalRough() const { return m_normalRough; }
    const DepthTarget2D& SceneDepth() const { return m_sceneDepth; }
    const RenderTarget2D& SSAORaw() const { return m_ssaoRaw; }
    const RenderTarget2D& SSAOBlur() const { return m_ssaoBlur; }
    const RenderTarget2D& SSRTarget() const { return m_ssrTarget; }
    const RenderTarget2D& BloomA() const { return m_bloomA; }
    const RenderTarget2D& BloomB() const { return m_bloomB; }
    const DepthTarget2D& ShadowAtlas() const { return m_shadowAtlas; }
    const DepthTarget2D& FlashlightShadow() const { return m_flashlightShadow; }

    // Common states
    ID3D11RasterizerState* CullBackRS() const { return m_rsCullBack.Get(); }
    ID3D11RasterizerState* CullNoneRS() const { return m_rsCullNone.Get(); }
    ID3D11RasterizerState* ShadowRS() const { return m_rsShadow.Get(); }
    ID3D11DepthStencilState* DepthDefaultDSS() const { return m_dssDefault.Get(); }
    ID3D11DepthStencilState* DepthReadOnlyDSS() const { return m_dssReadOnly.Get(); }
    ID3D11DepthStencilState* DepthDisabledDSS() const { return m_dssDisabled.Get(); }
    ID3D11BlendState* BlendOpaqueBS() const { return m_bsOpaque.Get(); }
    ID3D11BlendState* BlendAlphaBS() const { return m_bsAlpha.Get(); }

    ID3D11SamplerState* SamplerWrapAniso() const { return m_sampWrapAniso.Get(); }
    ID3D11SamplerState* SamplerWrapLinear() const { return m_sampWrapLinear.Get(); }
    ID3D11SamplerState* SamplerClampLinear() const { return m_sampClampLinear.Get(); }
    ID3D11SamplerState* SamplerClampPoint() const { return m_sampClampPoint.Get(); }
    ID3D11SamplerState* SamplerShadowCmp() const { return m_sampShadowCmp.Get(); }

    static constexpr uint32_t kShadowAtlasSize = 4096;
    static constexpr uint32_t kShadowGrid = 4; // 4x4 tiles of 1024x1024
    static constexpr uint32_t kFlashShadowSize = 1024;

private:
    bool CreateBackbuffer();
    bool CreateInternalTargets();
    bool CreateRenderStates();
    bool CreateRT(RenderTarget2D& rt, uint32_t w, uint32_t h, DXGI_FORMAT fmt);
    bool CreateDepth(DepthTarget2D& dt, uint32_t w, uint32_t h, bool shadow32);

    HWND m_hwnd = nullptr;
    uint32_t m_windowW = 1280;
    uint32_t m_windowH = 720;
    uint32_t m_internalW = 960;
    uint32_t m_internalH = 540;

    ComPtr<ID3D11Device> m_device;
    ComPtr<ID3D11DeviceContext> m_context;
    ComPtr<IDXGISwapChain1> m_swapChain;
    ComPtr<ID3D11RenderTargetView> m_backbufferRTV;

    RenderTarget2D m_hdrColor;
    RenderTarget2D m_sceneCopy;
    RenderTarget2D m_normalRough;
    DepthTarget2D m_sceneDepth;
    RenderTarget2D m_ssaoRaw;
    RenderTarget2D m_ssaoBlur;
    RenderTarget2D m_ssrTarget;
    RenderTarget2D m_bloomA;
    RenderTarget2D m_bloomB;
    DepthTarget2D m_shadowAtlas;
    DepthTarget2D m_flashlightShadow;

    ComPtr<ID3D11RasterizerState> m_rsCullBack;
    ComPtr<ID3D11RasterizerState> m_rsCullNone;
    ComPtr<ID3D11RasterizerState> m_rsShadow;
    ComPtr<ID3D11DepthStencilState> m_dssDefault;
    ComPtr<ID3D11DepthStencilState> m_dssReadOnly;
    ComPtr<ID3D11DepthStencilState> m_dssDisabled;
    ComPtr<ID3D11BlendState> m_bsOpaque;
    ComPtr<ID3D11BlendState> m_bsAlpha;

    ComPtr<ID3D11SamplerState> m_sampWrapAniso;
    ComPtr<ID3D11SamplerState> m_sampWrapLinear;
    ComPtr<ID3D11SamplerState> m_sampClampLinear;
    ComPtr<ID3D11SamplerState> m_sampClampPoint;
    ComPtr<ID3D11SamplerState> m_sampShadowCmp;
};

} // namespace be
