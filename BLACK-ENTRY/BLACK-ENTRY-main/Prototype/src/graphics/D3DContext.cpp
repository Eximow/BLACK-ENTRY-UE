#include "graphics/D3DContext.h"
#include <wincodec.h>
#include <algorithm>
#include <vector>

namespace be {

bool D3DContext::Init(HWND hwnd, uint32_t windowW, uint32_t windowH, uint32_t internalW, uint32_t internalH) {
    m_hwnd = hwnd;
    m_windowW = std::max(320u, windowW);
    m_windowH = std::max(240u, windowH);
    m_internalW = std::max(320u, internalW);
    m_internalH = std::max(180u, internalH);

    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
#if defined(_DEBUG)
    flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

    D3D_FEATURE_LEVEL featureLevels[] = {
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_11_0
    };
    D3D_FEATURE_LEVEL chosenLevel{};

    HRESULT hr = D3D11CreateDevice(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        flags,
        featureLevels,
        _countof(featureLevels),
        D3D11_SDK_VERSION,
        &m_device,
        &chosenLevel,
        &m_context
    );
    if (FAILED(hr) && (flags & D3D11_CREATE_DEVICE_DEBUG)) {
        flags &= ~D3D11_CREATE_DEVICE_DEBUG;
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
                               featureLevels, _countof(featureLevels), D3D11_SDK_VERSION,
                               &m_device, &chosenLevel, &m_context);
    }
    if (FAILED(hr)) return false;

    ComPtr<IDXGIDevice> dxgiDevice;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    if (FAILED(m_device.As(&dxgiDevice))) return false;
    if (FAILED(dxgiDevice->GetAdapter(&adapter))) return false;
    if (FAILED(adapter->GetParent(IID_PPV_ARGS(&factory)))) return false;

    DXGI_SWAP_CHAIN_DESC1 scDesc{};
    scDesc.Width = m_windowW;
    scDesc.Height = m_windowH;
    scDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scDesc.SampleDesc.Count = 1;
    scDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scDesc.BufferCount = 2;
    scDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    scDesc.Flags = 0;

    hr = factory->CreateSwapChainForHwnd(m_device.Get(), hwnd, &scDesc, nullptr, nullptr, &m_swapChain);
    if (FAILED(hr)) {
        scDesc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        hr = factory->CreateSwapChainForHwnd(m_device.Get(), hwnd, &scDesc, nullptr, nullptr, &m_swapChain);
        if (FAILED(hr)) return false;
    }

    factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);

    if (!CreateBackbuffer()) return false;
    if (!CreateInternalTargets()) return false;
    if (!CreateDepth(m_shadowAtlas, kShadowAtlasSize, kShadowAtlasSize, true)) return false;
    if (!CreateDepth(m_flashlightShadow, kFlashShadowSize, kFlashShadowSize, true)) return false;
    if (!CreateRenderStates()) return false;

    return true;
}

void D3DContext::Shutdown() {
    if (m_context) m_context->ClearState();
    m_shadowAtlas.Reset();
    m_flashlightShadow.Reset();
    m_hdrColor.Reset();
    m_sceneCopy.Reset();
    m_normalRough.Reset();
    m_sceneDepth.Reset();
    m_ssaoRaw.Reset();
    m_ssaoBlur.Reset();
    m_ssrTarget.Reset();
    m_bloomA.Reset();
    m_bloomB.Reset();
    m_backbufferRTV.Reset();
    m_swapChain.Reset();
    m_context.Reset();
    m_device.Reset();
}

bool D3DContext::CreateBackbuffer() {
    m_backbufferRTV.Reset();
    ComPtr<ID3D11Texture2D> backbuffer;
    if (FAILED(m_swapChain->GetBuffer(0, IID_PPV_ARGS(&backbuffer)))) return false;
    if (FAILED(m_device->CreateRenderTargetView(backbuffer.Get(), nullptr, &m_backbufferRTV))) return false;
    return true;
}

bool D3DContext::CreateRT(RenderTarget2D& rt, uint32_t w, uint32_t h, DXGI_FORMAT fmt) {
    rt.Reset();
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = w;
    desc.Height = h;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = fmt;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

    if (FAILED(m_device->CreateTexture2D(&desc, nullptr, &rt.texture))) return false;
    if (FAILED(m_device->CreateRenderTargetView(rt.texture.Get(), nullptr, &rt.rtv))) return false;
    if (FAILED(m_device->CreateShaderResourceView(rt.texture.Get(), nullptr, &rt.srv))) return false;
    rt.width = w;
    rt.height = h;
    return true;
}

bool D3DContext::CreateDepth(DepthTarget2D& dt, uint32_t w, uint32_t h, bool shadow32) {
    dt.Reset();
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = w;
    desc.Height = h;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = shadow32 ? DXGI_FORMAT_R32_TYPELESS : DXGI_FORMAT_R24G8_TYPELESS;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;

    if (FAILED(m_device->CreateTexture2D(&desc, nullptr, &dt.texture))) return false;

    D3D11_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
    dsvDesc.Format = shadow32 ? DXGI_FORMAT_D32_FLOAT : DXGI_FORMAT_D24_UNORM_S8_UINT;
    dsvDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    if (FAILED(m_device->CreateDepthStencilView(dt.texture.Get(), &dsvDesc, &dt.dsv))) return false;

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format = shadow32 ? DXGI_FORMAT_R32_FLOAT : DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = 1;
    if (FAILED(m_device->CreateShaderResourceView(dt.texture.Get(), &srvDesc, &dt.srv))) return false;

    dt.width = w;
    dt.height = h;
    return true;
}

bool D3DContext::CreateInternalTargets() {
    uint32_t w = m_internalW;
    uint32_t h = m_internalH;
    uint32_t hw = std::max(160u, w / 2);
    uint32_t hh = std::max(90u, h / 2);
    uint32_t qw = std::max(80u, w / 4);
    uint32_t qh = std::max(45u, h / 4);

    if (!CreateRT(m_hdrColor, w, h, DXGI_FORMAT_R16G16B16A16_FLOAT)) return false;
    if (!CreateRT(m_sceneCopy, w, h, DXGI_FORMAT_R16G16B16A16_FLOAT)) return false;
    if (!CreateRT(m_normalRough, w, h, DXGI_FORMAT_R16G16B16A16_FLOAT)) return false;
    if (!CreateDepth(m_sceneDepth, w, h, false)) return false;
    if (!CreateRT(m_ssaoRaw, hw, hh, DXGI_FORMAT_R8_UNORM)) return false;
    if (!CreateRT(m_ssaoBlur, hw, hh, DXGI_FORMAT_R8_UNORM)) return false;
    if (!CreateRT(m_ssrTarget, hw, hh, DXGI_FORMAT_R16G16B16A16_FLOAT)) return false;
    if (!CreateRT(m_bloomA, qw, qh, DXGI_FORMAT_R16G16B16A16_FLOAT)) return false;
    if (!CreateRT(m_bloomB, qw, qh, DXGI_FORMAT_R16G16B16A16_FLOAT)) return false;
    return true;
}

bool D3DContext::CreateRenderStates() {
    D3D11_RASTERIZER_DESC rs{};
    rs.FillMode = D3D11_FILL_SOLID;
    rs.CullMode = D3D11_CULL_BACK;
    rs.FrontCounterClockwise = FALSE;
    rs.DepthClipEnable = TRUE;
    if (FAILED(m_device->CreateRasterizerState(&rs, &m_rsCullBack))) return false;

    rs.CullMode = D3D11_CULL_NONE;
    if (FAILED(m_device->CreateRasterizerState(&rs, &m_rsCullNone))) return false;

    rs.CullMode = D3D11_CULL_BACK;
    rs.DepthBias = 450;
    rs.SlopeScaledDepthBias = 2.0f;
    rs.DepthBiasClamp = 0.02f;
    if (FAILED(m_device->CreateRasterizerState(&rs, &m_rsShadow))) return false;

    D3D11_DEPTH_STENCIL_DESC dss{};
    dss.DepthEnable = TRUE;
    dss.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    dss.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    if (FAILED(m_device->CreateDepthStencilState(&dss, &m_dssDefault))) return false;

    dss.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    if (FAILED(m_device->CreateDepthStencilState(&dss, &m_dssReadOnly))) return false;

    dss.DepthEnable = FALSE;
    dss.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    if (FAILED(m_device->CreateDepthStencilState(&dss, &m_dssDisabled))) return false;

    D3D11_BLEND_DESC bs{};
    bs.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(m_device->CreateBlendState(&bs, &m_bsOpaque))) return false;

    bs.RenderTarget[0].BlendEnable = TRUE;
    bs.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bs.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bs.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bs.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bs.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bs.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    if (FAILED(m_device->CreateBlendState(&bs, &m_bsAlpha))) return false;

    D3D11_SAMPLER_DESC samp{};
    samp.Filter = D3D11_FILTER_ANISOTROPIC;
    samp.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
    samp.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
    samp.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    samp.MaxAnisotropy = 4;
    samp.MipLODBias = 0.35f; // subtle retro texture softness
    samp.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(m_device->CreateSamplerState(&samp, &m_sampWrapAniso))) return false;

    samp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samp.MaxAnisotropy = 1;
    samp.MipLODBias = 0.0f;
    if (FAILED(m_device->CreateSamplerState(&samp, &m_sampWrapLinear))) return false;

    samp.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    samp.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    samp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    if (FAILED(m_device->CreateSamplerState(&samp, &m_sampClampLinear))) return false;

    samp.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    if (FAILED(m_device->CreateSamplerState(&samp, &m_sampClampPoint))) return false;

    D3D11_SAMPLER_DESC cmp{};
    cmp.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    cmp.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    cmp.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    cmp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    cmp.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
    cmp.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(m_device->CreateSamplerState(&cmp, &m_sampShadowCmp))) return false;

    return true;
}

void D3DContext::ResizeWindow(uint32_t windowW, uint32_t windowH) {
    if (!m_swapChain || windowW == 0 || windowH == 0) return;
    if (windowW == m_windowW && windowH == m_windowH) return;
    m_windowW = windowW;
    m_windowH = windowH;
    m_context->OMSetRenderTargets(0, nullptr, nullptr);
    m_backbufferRTV.Reset();
    m_swapChain->ResizeBuffers(0, m_windowW, m_windowH, DXGI_FORMAT_UNKNOWN, 0);
    CreateBackbuffer();
}

void D3DContext::SetInternalResolution(uint32_t internalW, uint32_t internalH) {
    internalW = std::max(320u, internalW);
    internalH = std::max(180u, internalH);
    if (internalW == m_internalW && internalH == m_internalH) return;
    m_internalW = internalW;
    m_internalH = internalH;
    m_context->OMSetRenderTargets(0, nullptr, nullptr);
    CreateInternalTargets();
}

void D3DContext::Present(bool vsync) {
    m_swapChain->Present(vsync ? 1 : 0, 0);
}

bool D3DContext::SaveBackbufferPNG(const std::wstring& filePath) {
    ComPtr<ID3D11Texture2D> backbuffer;
    if (FAILED(m_swapChain->GetBuffer(0, IID_PPV_ARGS(&backbuffer)))) return false;

    D3D11_TEXTURE2D_DESC desc{};
    backbuffer->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;

    ComPtr<ID3D11Texture2D> staging;
    if (FAILED(m_device->CreateTexture2D(&desc, nullptr, &staging))) return false;
    m_context->CopyResource(staging.Get(), backbuffer.Get());

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(m_context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return false;

    std::vector<uint8_t> bgra(desc.Width * desc.Height * 4);
    const uint8_t* src = static_cast<const uint8_t*>(mapped.pData);
    for (uint32_t y = 0; y < desc.Height; ++y) {
        const uint8_t* row = src + y * mapped.RowPitch;
        uint8_t* dst = bgra.data() + y * desc.Width * 4;
        for (uint32_t x = 0; x < desc.Width; ++x) {
            dst[x * 4 + 0] = row[x * 4 + 2]; // B
            dst[x * 4 + 1] = row[x * 4 + 1]; // G
            dst[x * 4 + 2] = row[x * 4 + 0]; // R
            dst[x * 4 + 3] = 255;
        }
    }
    m_context->Unmap(staging.Get(), 0);

    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ComPtr<IWICImagingFactory> wic;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) {
        return false;
    }

    ComPtr<IWICStream> stream;
    if (FAILED(wic->CreateStream(&stream))) return false;
    if (FAILED(stream->InitializeFromFilename(filePath.c_str(), GENERIC_WRITE))) return false;

    ComPtr<IWICBitmapEncoder> encoder;
    if (FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder))) return false;
    if (FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache))) return false;

    ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(encoder->CreateNewFrame(&frame, nullptr))) return false;
    if (FAILED(frame->Initialize(nullptr))) return false;
    if (FAILED(frame->SetSize(desc.Width, desc.Height))) return false;

    WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
    if (FAILED(frame->SetPixelFormat(&fmt))) return false;
    if (FAILED(frame->WritePixels(desc.Height, desc.Width * 4, static_cast<UINT>(bgra.size()), bgra.data()))) {
        return false;
    }
    if (FAILED(frame->Commit())) return false;
    if (FAILED(encoder->Commit())) return false;
    return true;
}

} // namespace be
