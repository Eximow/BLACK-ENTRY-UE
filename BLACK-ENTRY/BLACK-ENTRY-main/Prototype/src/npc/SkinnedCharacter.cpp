#include "npc/SkinnedCharacter.h"
#include <windows.h>
#include <wincodec.h>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace be {

namespace {

void LogCharacterFailure(const char* stage, HRESULT hr, const std::wstring& path = {}) {
    std::ofstream log("character_init.log", std::ios::app);
    log << stage << " hr=0x" << std::hex << static_cast<unsigned>(hr) << " " << std::string(path.begin(), path.end()) << "\n";
}

struct AssetBytes {
    const uint8_t* data = nullptr;
    size_t size = 0;
    std::vector<uint8_t> owned;

    bool Load(const wchar_t* name, const std::wstring& path) {
        HMODULE module = GetModuleHandleW(nullptr);
        HRSRC resource = FindResourceW(module, name, MAKEINTRESOURCEW(10));
        if (resource) {
            HGLOBAL handle = LoadResource(module, resource);
            if (handle) {
                data = static_cast<const uint8_t*>(LockResource(handle));
                size = SizeofResource(module, resource);
                if (data && size) return true;
            }
        }

        std::ifstream file(std::filesystem::path(path), std::ios::binary | std::ios::ate);
        if (!file) return false;
        std::streamoff length = file.tellg();
        if (length <= 0 || length > 64 * 1024 * 1024) return false;
        size = static_cast<size_t>(length);
        owned.resize(size);
        file.seekg(0);
        if (!file.read(reinterpret_cast<char*>(owned.data()), static_cast<std::streamsize>(size))) return false;
        data = owned.data();
        return true;
    }
};

struct AssetReader {
    const uint8_t* data = nullptr;
    size_t size = 0, offset = 0;

    bool Read(void* out, size_t count) {
        if (!data || offset > size || count > size - offset) return false;
        std::memcpy(out, data + offset, count);
        offset += count;
        return true;
    }
};

std::wstring ResolveCharAssetDir() {
    wchar_t modulePath[MAX_PATH]{};
    if (GetModuleFileNameW(nullptr, modulePath, MAX_PATH) > 0) {
        std::filesystem::path dir = std::filesystem::path(modulePath).parent_path();
        for (int level = 0; level < 4; ++level) {
            auto assets = (dir / L"assets/characters").make_preferred();
            if (std::filesystem::exists(assets / L"officers.bin")) return assets.wstring();
            if (dir == dir.parent_path()) break;
            dir = dir.parent_path();
        }
    }

    const wchar_t* candidates[] = {
        L"assets/characters",
        L"../assets/characters",
        L"../../assets/characters",
        L"C:/BLACK_ENTRY/Prototype/assets/characters"
    };
    for (const auto* c : candidates) {
        std::filesystem::path dir = std::filesystem::absolute(std::filesystem::path(c)).make_preferred();
        if (std::filesystem::exists(dir / L"officers.bin")) return dir.wstring();
    }
    return std::filesystem::absolute(L"assets/characters").make_preferred().wstring();
}

} // namespace

bool SkinnedCharacterLibrary::LoadTexturePNG(ID3D11Device* device, ID3D11DeviceContext* ctx, const wchar_t* resourceName,
                                             const std::wstring& path, bool srgb, ComPtr<ID3D11ShaderResourceView>& outSRV) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    AssetBytes bytes;
    if (!bytes.Load(resourceName, path)) { LogCharacterFailure("asset", HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND), path); return false; }
    ComPtr<IWICImagingFactory> wic;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
    if (FAILED(hr)) { LogCharacterFailure("factory", hr, path); return false; }

    ComPtr<IWICStream> stream;
    hr = wic->CreateStream(&stream);
    if (FAILED(hr)) { LogCharacterFailure("stream", hr, path); return false; }
    hr = stream->InitializeFromMemory(const_cast<BYTE*>(bytes.data), static_cast<DWORD>(bytes.size));
    if (FAILED(hr)) { LogCharacterFailure("memory", hr, path); return false; }
    ComPtr<IWICBitmapDecoder> dec;
    hr = wic->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &dec);
    if (FAILED(hr)) { LogCharacterFailure("decoder", hr, path); return false; }
    ComPtr<IWICBitmapFrameDecode> frame;
    hr = dec->GetFrame(0, &frame);
    if (FAILED(hr)) { LogCharacterFailure("frame", hr, path); return false; }

    ComPtr<IWICFormatConverter> conv;
    hr = wic->CreateFormatConverter(&conv);
    if (FAILED(hr)) { LogCharacterFailure("converter", hr, path); return false; }
    hr = conv->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom);
    if (FAILED(hr)) { LogCharacterFailure("initialize", hr, path); return false; }

    UINT w = 0, h = 0;
    conv->GetSize(&w, &h);
    std::vector<uint8_t> pixels(w * h * 4);
    hr = conv->CopyPixels(nullptr, w * 4, static_cast<UINT>(pixels.size()), pixels.data());
    if (FAILED(hr)) { LogCharacterFailure("pixels", hr, path); return false; }

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = w;
    desc.Height = h;
    desc.MipLevels = 0;
    desc.ArraySize = 1;
    desc.Format = srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;

    ComPtr<ID3D11Texture2D> tex;
    hr = device->CreateTexture2D(&desc, nullptr, &tex);
    if (FAILED(hr)) { LogCharacterFailure("texture", hr, path); return false; }
    ctx->UpdateSubresource(tex.Get(), 0, nullptr, pixels.data(), w * 4, 0);

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format = desc.Format;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = -1;
    hr = device->CreateShaderResourceView(tex.Get(), &srvDesc, &outSRV);
    if (FAILED(hr)) { LogCharacterFailure("view", hr, path); return false; }
    ctx->GenerateMips(outSRV.Get());
    return true;
}

bool SkinnedCharacterLibrary::Init(ID3D11Device* device, ID3D11DeviceContext* ctx) {
    std::wstring dir = ResolveCharAssetDir();
    AssetBytes bytes;
    std::wstring binaryPath = dir + L"/officers.bin";
    if (!bytes.Load(L"OFFICERS_BIN", binaryPath)) {
        LogCharacterFailure("asset", HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND), binaryPath); return false;
    }
    AssetReader f{bytes.data, bytes.size, 0};

    char magic[4]{};
    if (!f.Read(magic, 4)) return false;
    if (magic[0] != 'B' || magic[1] != 'E' || magic[2] != 'O' || magic[3] != '1') return false;

    uint32_t numOfficers = 0, numBones = 0;
    if (!f.Read(&numOfficers, 4) || !f.Read(&numBones, 4)) return false;
    if (numBones != kCharBones || numOfficers == 0 || numOfficers > 16) return false;
    if (!f.Read(m_boneParents.data(), kCharBones * sizeof(int32_t))) return false;

    if (!LoadTexturePNG(device, ctx, L"UNIFORM_ALBEDO", dir + L"/uniform_albedo.png", true, m_unifAlb)) return false;
    if (!LoadTexturePNG(device, ctx, L"UNIFORM_NORMAL", dir + L"/uniform_normal.png", false, m_unifNrm)) return false;
    if (!LoadTexturePNG(device, ctx, L"UNIFORM_ARM", dir + L"/uniform_arm.png", false, m_unifArm)) return false;
    if (!LoadTexturePNG(device, ctx, L"EYE_BROWN", dir + L"/eye_brown.png", true, m_eyeTex[0])) return false;
    if (!LoadTexturePNG(device, ctx, L"EYE_BLUE", dir + L"/eye_blue.png", true, m_eyeTex[1])) return false;
    if (!LoadTexturePNG(device, ctx, L"EYE_DARK", dir + L"/eye_dark.png", true, m_eyeTex[2])) return false;

    m_officers.resize(numOfficers);
    for (uint32_t i = 0; i < numOfficers; ++i) {
        auto& off = m_officers[i];
        uint32_t nVerts = 0, nIdx = 0, eyeIdx = 0, reserved = 0;
        if (!f.Read(&nVerts, 4) || !f.Read(&nIdx, 4) || !f.Read(&eyeIdx, 4) || !f.Read(&reserved, 4)) return false;
        if (nVerts == 0 || nVerts > 1000000 || nIdx == 0 || nIdx > 4000000) return false;
        off.eyeTexIdx = eyeIdx;
        off.indexCount = nIdx;

        float hc[3]{};
        if (!f.Read(hc, 12)) return false;
        off.hairColor = {hc[0], hc[1], hc[2]};

        if (!f.Read(off.restJoints.data(), kCharBones * sizeof(Vec3))) return false;

        std::vector<SkinnedVertex> verts(nVerts);
        std::vector<uint32_t> indices(nIdx);
        if (!f.Read(verts.data(), nVerts * sizeof(SkinnedVertex)) || !f.Read(indices.data(), nIdx * sizeof(uint32_t))) return false;

        D3D11_BUFFER_DESC vbd{};
        vbd.ByteWidth = static_cast<UINT>(verts.size() * sizeof(SkinnedVertex));
        vbd.Usage = D3D11_USAGE_IMMUTABLE;
        vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA vsd{verts.data(), 0, 0};
        if (FAILED(device->CreateBuffer(&vbd, &vsd, &off.vb))) return false;

        D3D11_BUFFER_DESC ibd{};
        ibd.ByteWidth = static_cast<UINT>(indices.size() * sizeof(uint32_t));
        ibd.Usage = D3D11_USAGE_IMMUTABLE;
        ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
        D3D11_SUBRESOURCE_DATA isd{indices.data(), 0, 0};
        if (FAILED(device->CreateBuffer(&ibd, &isd, &off.ib))) return false;

        std::wstring idxStr = std::to_wstring(i);
        std::wstring resource = L"OFFICER_" + idxStr + L"_FACE_";
        if (!LoadTexturePNG(device, ctx, (resource + L"ALBEDO").c_str(), dir + L"/officer_" + idxStr + L"_face_albedo.png", true, off.faceAlbedo)) return false;
        if (!LoadTexturePNG(device, ctx, (resource + L"NORMAL").c_str(), dir + L"/officer_" + idxStr + L"_face_normal.png", false, off.faceNormal)) return false;
        if (!LoadTexturePNG(device, ctx, (resource + L"ARM").c_str(), dir + L"/officer_" + idxStr + L"_face_arm.png", false, off.faceArm)) return false;
    }

    return true;
}

} // namespace be
