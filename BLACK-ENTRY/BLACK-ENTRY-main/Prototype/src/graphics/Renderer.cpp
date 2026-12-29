#include "graphics/Renderer.h"
#include "game/MissionLocations.h"
#include <algorithm>
#include <cmath>
#include <fstream>

namespace be {

bool Renderer::Init(D3DContext* ctx) {
    m_ctx = ctx;
    ID3D11Device* dev = m_ctx->Device();
    ID3D11DeviceContext* dc = m_ctx->Context();

    if (!m_shaders.Init(dev)) return false;
    if (!m_textures.Init(dev, dc)) return false;
    if (!m_meshes.Init(dev)) return false;
    if (!m_characters.Init(dev, dc)) return false;
    if (!m_hud.Init(ctx)) return false;

    D3D11_BUFFER_DESC cbd{};
    cbd.ByteWidth = sizeof(FrameCB);
    cbd.Usage = D3D11_USAGE_DYNAMIC;
    cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(dev->CreateBuffer(&cbd, nullptr, &m_frameCB))) return false;

    cbd.ByteWidth = sizeof(SkinnedCBGPU);
    if (FAILED(dev->CreateBuffer(&cbd, nullptr, &m_skinnedCB))) return false;

    D3D11_BUFFER_DESC ibd{};
    ibd.ByteWidth = m_maxInstances * sizeof(RenderInstanceGPU);
    ibd.Usage = D3D11_USAGE_DYNAMIC;
    ibd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    ibd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(dev->CreateBuffer(&ibd, nullptr, &m_instanceVB))) return false;

    D3D11_BUFFER_DESC lbd{};
    lbd.ByteWidth = kMaxLights * sizeof(TubeLightGPU);
    lbd.Usage = D3D11_USAGE_DYNAMIC;
    lbd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    lbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    lbd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    lbd.StructureByteStride = sizeof(TubeLightGPU);
    if (FAILED(dev->CreateBuffer(&lbd, nullptr, &m_lightsSB))) return false;

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format = DXGI_FORMAT_UNKNOWN;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
    srvDesc.Buffer.FirstElement = 0;
    srvDesc.Buffer.NumElements = kMaxLights;
    if (FAILED(dev->CreateShaderResourceView(m_lightsSB.Get(), &srvDesc, &m_lightsSRV))) return false;

    m_scratchInstances.reserve(4096);
    return true;
}

void Renderer::Shutdown() {
    m_hud.Shutdown();
    m_lightsSRV.Reset();
    m_lightsSB.Reset();
    m_instanceVB.Reset();
    m_skinnedCB.Reset();
    m_frameCB.Reset();
}

void Renderer::SetScene(std::vector<SceneObject> objects, std::vector<StationLight> lights) {
    m_objects = std::move(objects);
    m_lights = std::move(lights);
    if (m_lights.size() > kMaxLights) m_lights.resize(kMaxLights);
    m_stats.totalObjects = static_cast<uint32_t>(m_objects.size());
    BakeShadowAtlas();
}

void Renderer::UpdateFrameCB(const XMMATRIX& view, const XMMATRIX& proj, const Vec3& camPos, float timeSec,
                             const FlashlightState& flash, const XMMATRIX& flashVP) {
    ID3D11DeviceContext* dc = m_ctx->Context();
    XMMATRIX vp = XMMatrixMultiply(view, proj);
    XMMATRIX invProj = XMMatrixInverse(nullptr, proj);
    XMMATRIX invView = XMMatrixInverse(nullptr, view);

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(dc->Map(m_frameCB.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        FrameCB* cb = static_cast<FrameCB*>(mapped.pData);
        XMStoreFloat4x4(&cb->viewProj, vp);
        XMStoreFloat4x4(&cb->view, view);
        XMStoreFloat4x4(&cb->proj, proj);
        XMStoreFloat4x4(&cb->invProj, invProj);
        XMStoreFloat4x4(&cb->invView, invView);
        cb->cameraPosTime = {camPos.x, camPos.y, camPos.z, timeSec};
        cb->internalRes = {
            static_cast<float>(m_ctx->InternalWidth()),
            static_cast<float>(m_ctx->InternalHeight()),
            static_cast<float>(m_ctx->WindowWidth()),
            static_cast<float>(m_ctx->WindowHeight())
        };
        cb->lightCounts = {
            static_cast<float>(m_lights.size()),
            m_ssaoStrength,
            m_ssrStrength,
            m_exposure
        };
        float exterior = camPos.y < -1.0f ? Clamp((camPos.z - (mission::kGarageGateZ - 4.5f)) / 5.0f, 0.0f, 1.0f) : 0.0f;
        exterior = exterior * exterior * (3.0f - 2.0f * exterior);
        cb->fogAmbient = {Lerp(0.098f, 0.045f, exterior), Lerp(0.108f, 0.065f, exterior), Lerp(0.118f, 0.105f, exterior), Lerp(0.014f, 0.024f, exterior)};
        cb->weather = {exterior, Clamp(m_transportSpeed / mission::kTransportCruiseSpeed, 0.0f, 1.0f), exterior, 0.0f};
        cb->flashPosRange = {flash.pos.x, flash.pos.y, flash.pos.z, flash.range};
        cb->flashDirInt = {flash.dir.x, flash.dir.y, flash.dir.z, flash.intensity * flash.blend};
        cb->flashCone = {0.978f, 0.835f, flash.lensDistort, flash.exertion};
        XMStoreFloat4x4(&cb->flashVP, flashVP);
        cb->patrolFeet[0] = m_patrolFeet[0];
        cb->patrolFeet[1] = m_patrolFeet[1];
        dc->Unmap(m_frameCB.Get(), 0);
    }
}

void Renderer::DrawSkinnedOfficers(const Frustum& frustum, const std::vector<SkinnedDrawCmd>* skinnedOfficers, bool shadowOnly) {
    if (!skinnedOfficers || skinnedOfficers->empty()) return;
    ID3D11DeviceContext* dc = m_ctx->Context();

    dc->IASetInputLayout(m_shaders.SkinnedLayout());
    dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    dc->VSSetShader(shadowOnly ? m_shaders.SkinnedShadowVS() : m_shaders.SkinnedVS(), nullptr, 0);
    if (!shadowOnly) {
        dc->PSSetShader(m_shaders.SkinnedPS(), nullptr, 0);
        ID3D11ShaderResourceView* unifSRVs[3] = {
            m_characters.UniformAlbedo(),
            m_characters.UniformNormal(),
            m_characters.UniformArm()
        };
        dc->PSSetShaderResources(12, 3, unifSRVs);
    }

    ID3D11Buffer* cbs[2] = {m_frameCB.Get(), m_skinnedCB.Get()};
    dc->VSSetConstantBuffers(0, 2, cbs);
    if (!shadowOnly) dc->PSSetConstantBuffers(0, 2, cbs);

    for (const auto& cmd : *skinnedOfficers) {
        if (cmd.officerIdx < 0 || cmd.officerIdx >= m_characters.Count()) continue;
        if (!frustum.TestAABB(cmd.worldBounds)) continue;

        const auto& asset = m_characters.Officer(cmd.officerIdx);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (SUCCEEDED(dc->Map(m_skinnedCB.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            SkinnedCBGPU* scb = static_cast<SkinnedCBGPU*>(mapped.pData);
            XMStoreFloat4x4(&scb->world, cmd.world);
            scb->morphWeights = cmd.morphWeights;
            scb->hairColor = {asset.hairColor.x, asset.hairColor.y, asset.hairColor.z, cmd.variant};
            for (int b = 0; b < 24; ++b) scb->bones[b] = cmd.bones[b];
            dc->Unmap(m_skinnedCB.Get(), 0);
        }

        if (!shadowOnly) {
            ID3D11ShaderResourceView* faceSRVs[4] = {
                asset.faceAlbedo.Get(),
                asset.faceNormal.Get(),
                asset.faceArm.Get(),
                m_characters.EyeSRV(asset.eyeTexIdx)
            };
            dc->PSSetShaderResources(8, 4, faceSRVs);
        }

        UINT stride = sizeof(SkinnedVertex);
        UINT offset = 0;
        ID3D11Buffer* vbPtr = asset.vb.Get();
        dc->IASetVertexBuffers(0, 1, &vbPtr, &stride, &offset);
        dc->IASetIndexBuffer(asset.ib.Get(), DXGI_FORMAT_R32_UINT, 0);
        dc->DrawIndexed(asset.indexCount, 0, 0);
        m_stats.drawCalls++;
    }
}

void Renderer::RenderFlashlightShadow(const FlashlightState& flash, const XMMATRIX& flashVP,
                                      const std::vector<SceneObject>* dynamicObjects,
                                      const std::vector<SkinnedDrawCmd>* skinnedOfficers) {
    if (flash.blend <= 0.001f) return;
    ID3D11DeviceContext* dc = m_ctx->Context();
    const auto& dt = m_ctx->FlashlightShadow();

    dc->ClearDepthStencilView(dt.dsv.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
    dc->OMSetRenderTargets(0, nullptr, dt.dsv.Get());
    dc->RSSetState(m_ctx->ShadowRS());
    dc->OMSetDepthStencilState(m_ctx->DepthDefaultDSS(), 0);
    dc->OMSetBlendState(m_ctx->BlendOpaqueBS(), nullptr, 0xFFFFFFFF);
    dc->IASetInputLayout(m_shaders.SceneLayout());
    dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    dc->VSSetShader(m_shaders.ShadowVS(), nullptr, 0);
    dc->PSSetShader(nullptr, nullptr, 0);

    D3D11_VIEWPORT vp{0, 0, static_cast<float>(dt.width), static_cast<float>(dt.height), 0, 1};
    dc->RSSetViewports(1, &vp);

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(dc->Map(m_frameCB.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        FrameCB* cb = static_cast<FrameCB*>(mapped.pData);
        XMStoreFloat4x4(&cb->viewProj, flashVP);
        dc->Unmap(m_frameCB.Get(), 0);
    }
    ID3D11Buffer* cbPtr = m_frameCB.Get();
    dc->VSSetConstantBuffers(0, 1, &cbPtr);

    Frustum fFrustum;
    fFrustum.ExtractFromViewProj(flashVP);

    std::vector<const SceneObject*> buckets[MESH_COUNT];
    auto collect = [&](const std::vector<SceneObject>& list) {
        for (const auto& obj : list) {
            if (obj.transparent || !obj.castsShadow) continue;
            if (!fFrustum.TestAABB(obj.worldBounds)) continue;
            buckets[obj.meshId].push_back(&obj);
        }
    };
    collect(m_objects);
    if (dynamicObjects) collect(*dynamicObjects);

    m_scratchInstances.clear();
    uint32_t offsets[MESH_COUNT]{};
    uint32_t counts[MESH_COUNT]{};
    for (int m = 0; m < MESH_COUNT; ++m) {
        offsets[m] = static_cast<uint32_t>(m_scratchInstances.size());
        for (const SceneObject* obj : buckets[m]) {
            if (m_scratchInstances.size() >= m_maxInstances) break;
            m_scratchInstances.push_back(obj->gpu);
        }
        counts[m] = static_cast<uint32_t>(m_scratchInstances.size()) - offsets[m];
    }

    if (!m_scratchInstances.empty()) {
        D3D11_MAPPED_SUBRESOURCE instMap{};
        if (SUCCEEDED(dc->Map(m_instanceVB.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &instMap))) {
            memcpy(instMap.pData, m_scratchInstances.data(), m_scratchInstances.size() * sizeof(RenderInstanceGPU));
            dc->Unmap(m_instanceVB.Get(), 0);
        }
        for (int m = 0; m < MESH_COUNT; ++m) {
            if (counts[m] > 0) DrawInstancedBatch(static_cast<MeshId>(m), offsets[m], counts[m]);
        }
    }
    Frustum fFrustum2;
    fFrustum2.ExtractFromViewProj(flashVP);
    DrawSkinnedOfficers(fFrustum2, skinnedOfficers, true);
    dc->OMSetRenderTargets(0, nullptr, nullptr);
}

void Renderer::UpdateLightsBuffer(float timeSec) {
    ID3D11DeviceContext* dc = m_ctx->Context();
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(dc->Map(m_lightsSB.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        TubeLightGPU* dst = static_cast<TubeLightGPU*>(mapped.pData);
        for (size_t i = 0; i < m_lights.size(); ++i) {
            const auto& L = m_lights[i];
            float mod = 1.0f;
            if (L.flickerAmp > 0.0f) {
                float s1 = std::sin(timeSec * L.flickerFreq + L.phase);
                float s2 = std::sin(timeSec * L.flickerFreq * 2.71f + L.phase * 1.7f);
                float dip = (s1 * s2 > 0.55f) ? (1.0f - L.flickerAmp) : 1.0f;
                mod = dip;
            }
            dst[i].posA = {L.posA.x, L.posA.y, L.posA.z, L.range};
            dst[i].posB = {L.posB.x, L.posB.y, L.posB.z, L.baseIntensity * mod};
            dst[i].colorShadow = {L.color.x, L.color.y, L.color.z, static_cast<float>(L.shadowTileIdx)};
            XMStoreFloat4x4(&dst[i].lightVP, L.lightVP);
        }
        dc->Unmap(m_lightsSB.Get(), 0);
    }
}

void Renderer::DrawInstancedBatch(MeshId meshId, uint32_t startInstance, uint32_t count) {
    if (count == 0) return;
    ID3D11DeviceContext* dc = m_ctx->Context();
    const GpuMesh& mesh = m_meshes.Get(meshId);

    ID3D11Buffer* vbs[2] = {mesh.vb.Get(), m_instanceVB.Get()};
    UINT strides[2] = {sizeof(Vertex), sizeof(RenderInstanceGPU)};
    UINT offsets[2] = {0, 0};
    dc->IASetVertexBuffers(0, 2, vbs, strides, offsets);
    dc->IASetIndexBuffer(mesh.ib.Get(), DXGI_FORMAT_R32_UINT, 0);
    dc->DrawIndexedInstanced(mesh.indexCount, count, 0, 0, startInstance);
    m_stats.drawCalls++;
}

void Renderer::BakeShadowAtlas() {
    ID3D11DeviceContext* dc = m_ctx->Context();
    const auto& atlas = m_ctx->ShadowAtlas();

    dc->ClearDepthStencilView(atlas.dsv.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
    dc->OMSetRenderTargets(0, nullptr, atlas.dsv.Get());
    dc->RSSetState(m_ctx->ShadowRS());
    dc->OMSetDepthStencilState(m_ctx->DepthDefaultDSS(), 0);
    dc->OMSetBlendState(m_ctx->BlendOpaqueBS(), nullptr, 0xFFFFFFFF);
    dc->IASetInputLayout(m_shaders.SceneLayout());
    dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    dc->VSSetShader(m_shaders.ShadowVS(), nullptr, 0);
    dc->PSSetShader(nullptr, nullptr, 0);

    ID3D11Buffer* cbPtr = m_frameCB.Get();
    dc->VSSetConstantBuffers(0, 1, &cbPtr);

    float tileSz = static_cast<float>(D3DContext::kShadowAtlasSize / D3DContext::kShadowGrid);

    for (const auto& L : m_lights) {
        if (L.shadowTileIdx < 0 || L.shadowTileIdx >= 16) continue;

        int tx = L.shadowTileIdx % D3DContext::kShadowGrid;
        int ty = L.shadowTileIdx / D3DContext::kShadowGrid;

        D3D11_VIEWPORT vp{};
        vp.TopLeftX = tx * tileSz;
        vp.TopLeftY = ty * tileSz;
        vp.Width = tileSz;
        vp.Height = tileSz;
        vp.MinDepth = 0.0f;
        vp.MaxDepth = 1.0f;
        dc->RSSetViewports(1, &vp);

        // Upload lightVP into FrameCB
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (SUCCEEDED(dc->Map(m_frameCB.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            FrameCB* cb = static_cast<FrameCB*>(mapped.pData);
            XMStoreFloat4x4(&cb->viewProj, L.lightVP);
            dc->Unmap(m_frameCB.Get(), 0);
        }

        // Cull shadow casters by light range sphere vs AABB
        Vec3 lCenter = (L.posA + L.posB) * 0.5f;
        float r2 = L.range * L.range;

        std::vector<uint32_t> buckets[MESH_COUNT];
        for (uint32_t idx = 0; idx < static_cast<uint32_t>(m_objects.size()); ++idx) {
            const auto& obj = m_objects[idx];
            if (obj.transparent || !obj.castsShadow) continue;
            Vec3 c = obj.worldBounds.Center();
            Vec3 ext = obj.worldBounds.Extents();
            float rad = Length(ext);
            if (LengthSq(c - lCenter) > (L.range + rad) * (L.range + rad)) continue;
            buckets[obj.meshId].push_back(idx);
        }

        m_scratchInstances.clear();
        uint32_t offsets[MESH_COUNT]{};
        uint32_t counts[MESH_COUNT]{};
        for (int m = 0; m < MESH_COUNT; ++m) {
            offsets[m] = static_cast<uint32_t>(m_scratchInstances.size());
            for (uint32_t objIdx : buckets[m]) {
                if (m_scratchInstances.size() >= m_maxInstances) break;
                m_scratchInstances.push_back(m_objects[objIdx].gpu);
            }
            counts[m] = static_cast<uint32_t>(m_scratchInstances.size()) - offsets[m];
        }

        if (m_scratchInstances.empty()) continue;

        D3D11_MAPPED_SUBRESOURCE instMap{};
        if (SUCCEEDED(dc->Map(m_instanceVB.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &instMap))) {
            memcpy(instMap.pData, m_scratchInstances.data(), m_scratchInstances.size() * sizeof(RenderInstanceGPU));
            dc->Unmap(m_instanceVB.Get(), 0);
        }

        for (int m = 0; m < MESH_COUNT; ++m) {
            if (counts[m] > 0) {
                DrawInstancedBatch(static_cast<MeshId>(m), offsets[m], counts[m]);
            }
        }
    }

    dc->OMSetRenderTargets(0, nullptr, nullptr);
}

void Renderer::RenderFrame(const XMMATRIX& view, const XMMATRIX& proj, const Vec3& camPos, float timeSec,
                           const FlashlightState& flash, const std::vector<SceneObject>* dynamicObjects,
                           const std::vector<SkinnedDrawCmd>* skinnedOfficers, const HudFrame* hud) {
    m_stats.visibleOpaque = 0;
    m_stats.visibleTransparent = 0;
    m_stats.drawCalls = 0;
    m_patrolFeet[0] = m_patrolFeet[1] = {};
    if (skinnedOfficers) {
        for (const auto& cmd : *skinnedOfficers) {
            if (cmd.officerIdx != 5 || cmd.officerIdx >= m_characters.Count()) continue;
            const auto& joints = m_characters.Officer(cmd.officerIdx).restJoints;
            for (int side = 0; side < 2; ++side) {
                int bone = side ? 22 : 19;
                const Vec3& j = joints[bone];
                XMMATRIX skin = XMLoadFloat4x4(&cmd.bones[bone]);
                XMVECTOR v = XMVector3TransformCoord(XMVectorSet(j.x, j.y - 0.07f, j.z + 0.06f, 1.0f), skin * cmd.world);
                XMFLOAT3 p{}; XMStoreFloat3(&p, v);
                m_patrolFeet[side] = {p.x, p.y + 0.07f, p.z, 1.0f};
            }
            break;
        }
    }

    ID3D11DeviceContext* dc = m_ctx->Context();

    Vec3 fDir = Normalize(flash.dir);
    if (LengthSq(fDir) < 1e-4f) fDir = {0, 0, 1};
    XMVECTOR fEye = XMVectorSet(flash.pos.x, flash.pos.y, flash.pos.z, 1.0f);
    XMVECTOR fAt = XMVectorSet(flash.pos.x + fDir.x, flash.pos.y + fDir.y, flash.pos.z + fDir.z, 1.0f);
    XMVECTOR fUp = std::abs(fDir.y) > 0.95f ? XMVectorSet(0, 0, 1, 0) : XMVectorSet(0, 1, 0, 0);
    XMMATRIX flashVP = XMMatrixLookAtLH(fEye, fAt, fUp) *
                       XMMatrixPerspectiveFovLH(XMConvertToRadians(72.0f), 1.0f, 0.08f, flash.range);

    RenderFlashlightShadow(flash, flashVP, dynamicObjects, skinnedOfficers);

    UpdateFrameCB(view, proj, camPos, timeSec, flash, flashVP);
    UpdateLightsBuffer(timeSec);

    Frustum frustum;
    frustum.ExtractFromViewProj(XMMatrixMultiply(view, proj));

    std::vector<const SceneObject*> opaqueBuckets[MESH_COUNT];
    std::vector<std::pair<float, const SceneObject*>> transObjects;

    auto cullList = [&](const std::vector<SceneObject>& list) {
        for (const auto& obj : list) {
            if (!frustum.TestAABB(obj.worldBounds)) continue;
            if (obj.transparent) {
                float d2 = LengthSq(obj.worldBounds.Center() - camPos);
                transObjects.push_back({d2, &obj});
            } else {
                opaqueBuckets[obj.meshId].push_back(&obj);
                m_stats.visibleOpaque++;
            }
        }
    };
    cullList(m_objects);
    if (dynamicObjects) cullList(*dynamicObjects);

    // 1. Opaque Pass (Internal Resolution HDR + NormalRough MRT)
    D3D11_VIEWPORT vpInt{0, 0, static_cast<float>(m_ctx->InternalWidth()), static_cast<float>(m_ctx->InternalHeight()), 0, 1};
    dc->RSSetViewports(1, &vpInt);

    const float clearHDR[4] = {0.015f, 0.018f, 0.022f, 1.0f};
    const float clearNR[4] = {0.5f, 0.5f, 1.0f, 1.0f};
    dc->ClearRenderTargetView(m_ctx->HDRColor().rtv.Get(), clearHDR);
    dc->ClearRenderTargetView(m_ctx->NormalRough().rtv.Get(), clearNR);
    dc->ClearDepthStencilView(m_ctx->SceneDepth().dsv.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);

    ID3D11RenderTargetView* rtvs[2] = {m_ctx->HDRColor().rtv.Get(), m_ctx->NormalRough().rtv.Get()};
    dc->OMSetRenderTargets(2, rtvs, m_ctx->SceneDepth().dsv.Get());
    dc->RSSetState(m_ctx->CullBackRS());
    dc->OMSetDepthStencilState(m_ctx->DepthDefaultDSS(), 0);
    dc->OMSetBlendState(m_ctx->BlendOpaqueBS(), nullptr, 0xFFFFFFFF);

    dc->IASetInputLayout(m_shaders.SceneLayout());
    dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    dc->VSSetShader(m_shaders.SceneVS(), nullptr, 0);
    dc->PSSetShader(m_shaders.ScenePS(), nullptr, 0);

    ID3D11Buffer* cbPtr = m_frameCB.Get();
    dc->VSSetConstantBuffers(0, 1, &cbPtr);
    dc->PSSetConstantBuffers(0, 1, &cbPtr);

    ID3D11ShaderResourceView* srvs[8] = {
        m_lightsSRV.Get(),
        m_textures.AlbedoSRV(),
        m_textures.NormalSRV(),
        m_textures.ArmSRV(),
        m_ctx->ShadowAtlas().srv.Get(),
        nullptr,
        nullptr,
        m_ctx->FlashlightShadow().srv.Get()
    };
    dc->PSSetShaderResources(0, 8, srvs);

    ID3D11SamplerState* samps[3] = {
        m_ctx->SamplerWrapAniso(),
        m_ctx->SamplerClampLinear(),
        m_ctx->SamplerShadowCmp()
    };
    dc->PSSetSamplers(0, 3, samps);

    m_scratchInstances.clear();
    uint32_t offsets[MESH_COUNT]{};
    uint32_t counts[MESH_COUNT]{};
    for (int m = 0; m < MESH_COUNT; ++m) {
        offsets[m] = static_cast<uint32_t>(m_scratchInstances.size());
        for (const SceneObject* obj : opaqueBuckets[m]) {
            if (m_scratchInstances.size() >= m_maxInstances) break;
            m_scratchInstances.push_back(obj->gpu);
        }
        counts[m] = static_cast<uint32_t>(m_scratchInstances.size()) - offsets[m];
    }

    if (!m_scratchInstances.empty()) {
        D3D11_MAPPED_SUBRESOURCE instMap{};
        if (SUCCEEDED(dc->Map(m_instanceVB.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &instMap))) {
            memcpy(instMap.pData, m_scratchInstances.data(), m_scratchInstances.size() * sizeof(RenderInstanceGPU));
            dc->Unmap(m_instanceVB.Get(), 0);
        }
        for (int m = 0; m < MESH_COUNT; ++m) {
            if (counts[m] > 0) DrawInstancedBatch(static_cast<MeshId>(m), offsets[m], counts[m]);
        }
    }

    // Skinned Police Officers (same HDR + NormalRough MRT pass, before transparent glass)
    DrawSkinnedOfficers(frustum, skinnedOfficers, false);

    // 2. Transparent Pass (Windows, Glass Doors, One-Way Mirror)
    if (!transObjects.empty()) {
        std::sort(transObjects.begin(), transObjects.end(), [](const auto& a, const auto& b) {
            return a.first > b.first;
        });

        dc->OMSetRenderTargets(0, nullptr, nullptr);
        dc->CopyResource(m_ctx->SceneCopy().texture.Get(), m_ctx->HDRColor().texture.Get());

        ID3D11RenderTargetView* hdrOnly = m_ctx->HDRColor().rtv.Get();
        dc->OMSetRenderTargets(1, &hdrOnly, m_ctx->SceneDepth().dsv.Get());
        dc->RSSetState(m_ctx->CullNoneRS());
        dc->OMSetDepthStencilState(m_ctx->DepthReadOnlyDSS(), 0);
        dc->OMSetBlendState(m_ctx->BlendAlphaBS(), nullptr, 0xFFFFFFFF);
        dc->IASetInputLayout(m_shaders.SceneLayout());
        dc->VSSetShader(m_shaders.SceneVS(), nullptr, 0);
        dc->VSSetConstantBuffers(0, 1, &cbPtr);
        dc->PSSetConstantBuffers(0, 1, &cbPtr);
        dc->PSSetShader(m_shaders.TransparentPS(), nullptr, 0);

        ID3D11ShaderResourceView* copySRV = m_ctx->SceneCopy().srv.Get();
        dc->PSSetShaderResources(6, 1, &copySRV);

        m_scratchInstances.clear();
        for (const auto& pair : transObjects) {
            m_scratchInstances.push_back(pair.second->gpu);
        }
        D3D11_MAPPED_SUBRESOURCE instMap{};
        if (SUCCEEDED(dc->Map(m_instanceVB.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &instMap))) {
            memcpy(instMap.pData, m_scratchInstances.data(), m_scratchInstances.size() * sizeof(RenderInstanceGPU));
            dc->Unmap(m_instanceVB.Get(), 0);
        }
        for (uint32_t k = 0; k < static_cast<uint32_t>(transObjects.size()); ++k) {
            DrawInstancedBatch(transObjects[k].second->meshId, k, 1);
            m_stats.visibleTransparent++;
        }
    }

    // Clear SRVs before post passes
    ID3D11ShaderResourceView* nullSRVs[8]{};
    dc->PSSetShaderResources(0, 8, nullSRVs);
    dc->OMSetRenderTargets(0, nullptr, nullptr);

    // Common setup for fullscreen post passes
    dc->IASetInputLayout(nullptr);
    dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    dc->VSSetShader(m_shaders.FullscreenVS(), nullptr, 0);
    dc->RSSetState(m_ctx->CullNoneRS());
    dc->OMSetDepthStencilState(m_ctx->DepthDisabledDSS(), 0);
    dc->OMSetBlendState(m_ctx->BlendOpaqueBS(), nullptr, 0xFFFFFFFF);
    dc->PSSetConstantBuffers(0, 1, &cbPtr);

    ID3D11SamplerState* postSamps[2] = {m_ctx->SamplerClampLinear(), m_ctx->SamplerClampPoint()};
    dc->PSSetSamplers(0, 2, postSamps);

    auto runFull = [&](const RenderTarget2D& dst, ID3D11PixelShader* ps,
                       ID3D11ShaderResourceView* s0, ID3D11ShaderResourceView* s1 = nullptr,
                       ID3D11ShaderResourceView* s2 = nullptr, ID3D11ShaderResourceView* s3 = nullptr) {
        D3D11_VIEWPORT vp{0, 0, static_cast<float>(dst.width), static_cast<float>(dst.height), 0, 1};
        dc->RSSetViewports(1, &vp);
        ID3D11RenderTargetView* rtv = dst.rtv.Get();
        dc->OMSetRenderTargets(1, &rtv, nullptr);
        ID3D11ShaderResourceView* t[4] = {s0, s1, s2, s3};
        dc->PSSetShaderResources(0, 4, t);
        dc->PSSetShader(ps, nullptr, 0);
        dc->Draw(3, 0);
        dc->PSSetShaderResources(0, 4, nullSRVs);
        dc->OMSetRenderTargets(0, nullptr, nullptr);
        m_stats.drawCalls++;
    };

    // 3. SSAO + Separable Blur
    runFull(m_ctx->SSAORaw(), m_shaders.SSAOPS(), m_ctx->SceneDepth().srv.Get(), m_ctx->NormalRough().srv.Get());
    runFull(m_ctx->SSAOBlur(), m_shaders.BlurHPS(), m_ctx->SSAORaw().srv.Get());
    runFull(m_ctx->SSAORaw(), m_shaders.BlurVPS(), m_ctx->SSAOBlur().srv.Get());

    // 4. Screen-Space Reflections
    runFull(m_ctx->SSRTarget(), m_shaders.SSRPS(), m_ctx->HDRColor().srv.Get(),
            m_ctx->SceneDepth().srv.Get(), m_ctx->NormalRough().srv.Get());

    // 5. Bloom Prefilter + Blur
    runFull(m_ctx->BloomA(), m_shaders.BloomPrefilterPS(), m_ctx->HDRColor().srv.Get());
    runFull(m_ctx->BloomB(), m_shaders.BlurHPS(), m_ctx->BloomA().srv.Get());
    runFull(m_ctx->BloomA(), m_shaders.BlurVPS(), m_ctx->BloomB().srv.Get());

    // 6. Final Retro-Realistic Composite & Upscale to Window Backbuffer
    D3D11_VIEWPORT vpWin{0, 0, static_cast<float>(m_ctx->WindowWidth()), static_cast<float>(m_ctx->WindowHeight()), 0, 1};
    dc->RSSetViewports(1, &vpWin);
    ID3D11RenderTargetView* bb = m_ctx->BackbufferRTV();
    dc->OMSetRenderTargets(1, &bb, nullptr);
    ID3D11ShaderResourceView* finalSRVs[5] = {
        m_ctx->HDRColor().srv.Get(),
        m_ctx->SSAORaw().srv.Get(),
        m_ctx->SSRTarget().srv.Get(),
        m_ctx->BloomA().srv.Get(),
        m_ctx->SceneDepth().srv.Get()
    };
    dc->PSSetShaderResources(0, 5, finalSRVs);
    dc->PSSetShader(m_shaders.PostUpscalePS(), nullptr, 0);
    dc->Draw(3, 0);
    dc->PSSetShaderResources(0, 5, nullSRVs);
    m_stats.drawCalls++;

    if (hud) m_hud.Draw(*hud);
}

} // namespace be
