#include "graphics/ShaderLibrary.h"
#include <d3dcompiler.h>
#include <windows.h>
#include <fstream>

namespace be {

static const char* kSceneShaderSrc = R"(
cbuffer FrameCB : register(b0) {
    row_major float4x4 gViewProj;
    row_major float4x4 gView;
    row_major float4x4 gProj;
    row_major float4x4 gInvProj;
    row_major float4x4 gInvView;
    float4 gCameraPosTime;      // xyz = camPos, w = time
    float4 gInternalRes;        // xy = internal W,H, zw = window W,H
    float4 gLightCounts;        // x = numTubeLights, y = ssaoStrength, z = ssrStrength, w = exposure
    float4 gFogAmbient;         // xyz = ambient tint, w = fog density
    float4 gFlashPosRange;      // xyz = flashlight origin, w = range
    float4 gFlashDirInt;        // xyz = normalized dir, w = intensity * activeBlend
    float4 gFlashCone;          // x = cosInner, y = cosOuter, z = lensDistort, w = exertion/moveNorm
    row_major float4x4 gFlashVP;
    float4 gPatrolFeet[2];      // world ankle xyz; w = active
    float4 gWeather;            // x = rain, y = transport speed, z = exterior, w = reserved
};

struct TubeLight {
    float4 posA;        // xyz = start, w = radius/range
    float4 posB;        // xyz = end, w = intensity
    float4 colorShadow; // xyz = color, w = shadowTileIdx (-1 if none)
    row_major float4x4 lightVP;   // shadow view-proj
};

StructuredBuffer<TubeLight> gLights : register(t0);
Texture2DArray gAlbedoArray : register(t1);
Texture2DArray gNormalArray : register(t2);
Texture2DArray gArmArray    : register(t3);
Texture2D gShadowAtlas      : register(t4);
Texture2D gSSAO             : register(t5);
Texture2D gSceneCopy        : register(t6);
Texture2D gFlashShadow      : register(t7);

SamplerState gSampAniso     : register(s0);
SamplerState gSampClamp     : register(s1);
SamplerComparisonState gSampShadow : register(s2);

struct VSIn {
    float3 pos       : POSITION;
    float3 normal    : NORMAL;
    float2 uv        : TEXCOORD0;
    float3 tangent   : TANGENT;
    // Per-instance
    float4 iWorld0   : INSTANCE_M0;
    float4 iWorld1   : INSTANCE_M1;
    float4 iWorld2   : INSTANCE_M2;
    float4 iWorld3   : INSTANCE_M3;
    float4 iMatData  : INSTANCE_MAT; // x=texId, y=uvScale, z=emissiveMul, w=tintPack/roughBias
    float4 iTint     : INSTANCE_TINT; // rgb=tint, a=alpha/metallicOverride
};

struct VSOut {
    float4 svPos     : SV_POSITION;
    float3 worldPos  : TEXCOORD0;
    float3 normalW   : TEXCOORD1;
    float3 tangentW  : TEXCOORD2;
    float2 uv        : TEXCOORD3;
    nointerpolation float4 matData : TEXCOORD4;
    nointerpolation float4 tint    : TEXCOORD5;
};

VSOut VSMain(VSIn v) {
    VSOut o;
    float4x4 world = float4x4(v.iWorld0, v.iWorld1, v.iWorld2, v.iWorld3);
    float4 wp = mul(float4(v.pos, 1.0), world);
    o.worldPos = wp.xyz;
    o.svPos = mul(wp, gViewProj);
    o.normalW = normalize(mul(float4(v.normal, 0.0), world).xyz);
    o.tangentW = normalize(mul(float4(v.tangent, 0.0), world).xyz);
    o.uv = v.uv * v.iMatData.y;
    o.matData = v.iMatData;
    o.tint = v.iTint;
    return o;
}

float4 ShadowVSMain(VSIn v) : SV_POSITION {
    float4x4 world = float4x4(v.iWorld0, v.iWorld1, v.iWorld2, v.iWorld3);
    float4 wp = mul(float4(v.pos, 1.0), world);
    return mul(wp, gViewProj);
}

static const float PI = 3.14159265;

float D_GGX(float NdotH, float rough) {
    float a = rough * rough;
    float a2 = a * a;
    float d = (NdotH * NdotH) * (a2 - 1.0) + 1.0;
    return a2 / max(PI * d * d, 1e-5);
}

float G_SchlickGGX(float NdotV, float rough) {
    float r = rough + 1.0;
    float k = (r * r) / 8.0;
    return NdotV / max(NdotV * (1.0 - k) + k, 1e-5);
}

float3 ClosestPointOnSegment(float3 a, float3 b, float3 p) {
    float3 ab = b - a;
    float denom = dot(ab, ab);
    if (denom < 1e-5) return a;
    float t = saturate(dot(p - a, ab) / denom);
    return a + ab * t;
}

float SampleShadowTile(float3 worldPos, float3 N, int tileIdx, float4x4 lightVP) {
    if (tileIdx < 0) return 1.0;
    float4 lp = mul(float4(worldPos + N * 0.025, 1.0), lightVP);
    if (lp.w <= 0.001) return 1.0;
    float3 ndc = lp.xyz / lp.w;
    if (ndc.x < -1.0 || ndc.x > 1.0 || ndc.y < -1.0 || ndc.y > 1.0 || ndc.z < 0.0 || ndc.z > 1.0)
        return 1.0;

    float2 tileUV = float2(ndc.x * 0.5 + 0.5, -ndc.y * 0.5 + 0.5);
    int tx = tileIdx % 4;
    int ty = tileIdx / 4;
    float2 atlasUV = (float2(tx, ty) + clamp(tileUV, 0.002, 0.998)) * 0.25;
    float texel = 1.0 / 4096.0;

    float sum = 0.0;
    [unroll] for (int dy = -1; dy <= 1; ++dy) {
        [unroll] for (int dx = -1; dx <= 1; ++dx) {
            sum += gShadowAtlas.SampleCmpLevelZero(gSampShadow, atlasUV + float2(dx, dy) * texel * 1.4, ndc.z - 0.0018);
        }
    }
    return sum / 9.0;
}

float SampleFlashShadow(float3 worldPos, float3 N) {
    float4 lp = mul(float4(worldPos + N * 0.02, 1.0), gFlashVP);
    if (lp.w <= 0.001) return 0.0;
    float3 ndc = lp.xyz / lp.w;
    if (ndc.x < -1.0 || ndc.x > 1.0 || ndc.y < -1.0 || ndc.y > 1.0 || ndc.z < 0.0 || ndc.z > 1.0)
        return 0.0;

    float2 uv = float2(ndc.x * 0.5 + 0.5, -ndc.y * 0.5 + 0.5);
    float texel = 1.0 / 1024.0;
    float sum = 0.0;
    [unroll] for (int dy = -1; dy <= 1; ++dy) {
        [unroll] for (int dx = -1; dx <= 1; ++dx) {
            sum += gFlashShadow.SampleCmpLevelZero(gSampShadow, uv + float2(dx, dy) * texel * 1.25, ndc.z - 0.0014);
        }
    }
    return sum / 9.0;
}

struct PSOut {
    float4 color : SV_TARGET0;
    float4 normalRough : SV_TARGET1;
};

PSOut PSMain(VSOut i) {
    PSOut o;
    float texId = i.matData.x;
    float3 albedo = gAlbedoArray.Sample(gSampAniso, float3(i.uv, texId)).rgb * i.tint.rgb;
    float3 nMap = gNormalArray.Sample(gSampAniso, float3(i.uv, texId)).xyz * 2.0 - 1.0;
    if (texId > 30.5 && texId < 31.5 && gWeather.x > 0.01) {
        float2 p = i.worldPos.xz * 2.1;
        float2 cell = floor(p), f = frac(p);
        float h = frac(sin(dot(cell, float2(127.1, 311.7))) * 43758.5453);
        float cycle = frac(gCameraPosTime.w * 0.34 + h);
        float2 center = float2(0.25 + h * 0.50, 0.28 + frac(h * 17.3) * 0.44);
        float2 delta = f - center;
        float dist = length(delta);
        float ring = exp(-abs(dist - cycle * 0.48) * 65.0) * smoothstep(0.04, 0.18, cycle) * (1.0 - smoothstep(0.60, 1.0, cycle));
        nMap.xy += delta / max(dist, 0.05) * ring * 0.18 * gWeather.x;
    }
    float3 arm = gArmArray.Sample(gSampAniso, float3(i.uv, texId)).rgb;

    float ao = arm.r;
    float roughness = clamp(arm.g + i.matData.w, 0.06, 0.98);
    float metallic = clamp(arm.b, 0.0, 1.0);

    float3 N = normalize(i.normalW);
    float3 T = normalize(i.tangentW - N * dot(i.tangentW, N));
    float3 B = cross(N, T);
    if (dot(T, T) > 0.001) {
        N = normalize(T * nMap.x * 0.85 + B * nMap.y * 0.85 + N * max(nMap.z, 0.1));
    }

    float3 V = normalize(gCameraPosTime.xyz - i.worldPos);
    float NdotV = max(dot(N, V), 0.001);
    float3 F0 = lerp(float3(0.04, 0.04, 0.04), albedo, metallic);

    float3 Lo = float3(0, 0, 0);
    int numLights = (int)gLightCounts.x;

    [loop] for (int li = 0; li < numLights; ++li) {
        TubeLight L = gLights[li];
        float3 closest = ClosestPointOnSegment(L.posA.xyz, L.posB.xyz, i.worldPos);
        float3 toL = closest - i.worldPos;
        float distSq = dot(toL, toL);
        float range = L.posA.w;
        if (distSq > range * range) continue;

        float dist = sqrt(max(distSq, 1e-4));
        float3 lDir = toL / dist;
        float NdotL = max(dot(N, lDir), 0.0);
        if (NdotL <= 0.0) continue;

        // Smooth windowing attenuation
        float ratio = dist / range;
        float window = saturate(1.0 - ratio * ratio * ratio * ratio);
        float atten = (window * window) / (1.0 + 0.35 * distSq);

        // Slight downward beam bias for overhead fluorescent troffers
        if (L.posB.w > 0.0) {
            // Check if tube is horizontal ceiling light (posA.y ~ posB.y)
            float isHoriz = step(abs(L.posA.y - L.posB.y), 0.1);
            float downCone = saturate((-lDir.y + 0.35) / 1.15);
            atten *= lerp(1.0, lerp(0.55, 1.05, downCone), isHoriz);
        }

        float shadow = SampleShadowTile(i.worldPos, N, (int)L.colorShadow.w, L.lightVP);
        if (shadow <= 0.001) continue;

        // Representative point specular for tube lights
        float3 R = reflect(-V, N);
        float3 specPt = ClosestPointOnSegment(L.posA.xyz, L.posB.xyz, i.worldPos + R * dist);
        float3 lSpecDir = normalize(specPt - i.worldPos);
        float3 H = normalize(V + lSpecDir);
        float NdotH = max(dot(N, H), 0.0);
        float VdotH = max(dot(V, H), 0.0);

        float NDF = D_GGX(NdotH, roughness);
        float G = G_SchlickGGX(NdotV, roughness) * G_SchlickGGX(NdotL, roughness);
        float3 F = F0 + (1.0 - F0) * pow(1.0 - VdotH, 5.0);

        float3 spec = (NDF * G * F) / max(4.0 * NdotV * NdotL, 0.001);
        // Energy boost for wider area tube highlights
        spec *= (0.45 + 0.55 * (1.0 - roughness));

        float3 kD = (1.0 - F) * (1.0 - metallic);
        float3 radiance = L.colorShadow.rgb * abs(L.posB.w) * atten * shadow;
        Lo += (kD * albedo / PI + spec) * radiance * NdotL;
    }

    // Tactical Flashlight Spotlight (with dedicated dynamic shadow map)
    if (gFlashDirInt.w > 0.001) {
        float3 toF = gFlashPosRange.xyz - i.worldPos;
        float distSq = dot(toF, toF);
        float range = gFlashPosRange.w;
        if (distSq < range * range) {
            float dist = sqrt(max(distSq, 1e-4));
            float3 lDir = toF / dist;
            float NdotL = max(dot(N, lDir), 0.0);
            if (NdotL > 0.0) {
                float cosAng = dot(-lDir, normalize(gFlashDirInt.xyz));
                if (cosAng > gFlashCone.y) {
                    float fShadow = SampleFlashShadow(i.worldPos, N);
                    if (fShadow > 0.001) {
                        float cone = smoothstep(gFlashCone.y, gFlashCone.x, cosAng);
                        float hotspot = pow(saturate((cosAng - gFlashCone.y) / max(1.0 - gFlashCone.y, 1e-4)), 2.8);
                        float ring = 1.0 + 0.08 * cos(saturate((1.0 - cosAng) * 85.0) * 6.28318);
                        float ratio = dist / range;
                        float win = saturate(1.0 - ratio * ratio * ratio * ratio);
                        float atten = (win * win) / (1.0 + 0.14 * distSq);

                        float3 H = normalize(V + lDir);
                        float NdotH = max(dot(N, H), 0.0);
                        float VdotH = saturate(dot(V, H));
                        float rMat = max(roughness, 0.12);
                        float NDF = D_GGX(NdotH, rMat);
                        float G = G_SchlickGGX(NdotV, rMat) * G_SchlickGGX(NdotL, rMat);
                        float3 F = F0 + (1.0 - F0) * pow(saturate(1.0 - VdotH), 5.0);
                        float3 spec = min((NDF * G * F) / max(4.0 * NdotV * NdotL, 0.005), 6.0);
                        float3 kD = (1.0 - F) * (1.0 - metallic);

                        float3 flashCol = float3(1.00, 0.97, 0.91) * gFlashDirInt.w * (cone * 0.65 + hotspot * 0.95) * ring * atten * fShadow;
                        Lo += (kD * albedo / PI + spec) * flashCol * NdotL;
                    }
                }
            }
        }
    }

    // Room-aware hemisphere ambient + subtle wall/floor bounce + material AO
    float hemi = N.y * 0.5 + 0.5;
    float3 skyBounce = gFogAmbient.rgb * 1.15;
    float3 floorBounce = gFogAmbient.rgb * 0.55;
    float3 ambient = lerp(floorBounce, skyBounce, hemi) * albedo * ao * (1.0 - metallic * 0.65);

    // Subtle distance atmospheric depth
    float camDist = length(gCameraPosTime.xyz - i.worldPos);
    float fog = 1.0 - exp(-camDist * gFogAmbient.w);
    float3 emissive = albedo * i.matData.z;

    float3 col = ambient + Lo + emissive;
    col = lerp(col, gFogAmbient.rgb * 0.45, saturate(fog * 0.55));

    // Dynamic, matte contact shadows for the patrol boots. The floor cannot reflect a white
    // halo at either sole, and the moving character remains visibly grounded under room lights.
    if ((texId < 1.5 || (texId > 2.5 && texId < 3.5)) && N.y > 0.65) {
        float contact = 0.0;
        [unroll] for (int foot = 0; foot < 2; ++foot) {
            float4 fp = gPatrolFeet[foot];
            if (fp.w > 0.5) {
                float floorY = fp.y < -1.0 ? -8.0 : 0.0;
                if (i.worldPos.y <= floorY + 0.08 && i.worldPos.y >= floorY - 0.05) {
                    float2 d = (i.worldPos.xz - fp.xz) / float2(0.19, 0.25);
                    float fade = saturate(1.0 - max(fp.y - floorY - 0.11, 0.0) * 6.0);
                    contact = max(contact, exp(-dot(d, d) * 2.0) * fade);
                }
            }
        }
        col *= 1.0 - 0.30 * contact;
        roughness = max(roughness, 0.52 * contact);
    }

    o.color = float4(col, 1.0);
    o.normalRough = float4(N * 0.5 + 0.5, roughness);
    return o;
}

float4 TransparentPSMain(VSOut i, bool isFrontFace : SV_IsFrontFace) : SV_TARGET0 {
    float texId = i.matData.x;
    float4 texCol = gAlbedoArray.Sample(gSampAniso, float3(i.uv, texId));
    float3 arm = gArmArray.Sample(gSampAniso, float3(i.uv, texId)).rgb;
    float roughness = clamp(arm.g + i.matData.w, 0.02, 0.8);

    float3 N = normalize(i.normalW);
    if (!isFrontFace) N = -N;
    float3 V = normalize(gCameraPosTime.xyz - i.worldPos);

    float fresnel = pow(saturate(1.0 - max(dot(N, V), 0.0)), 4.0);
    float2 screenUV = i.svPos.xy / gInternalRes.xy;

    // Subtle screen-space reflection/distortion on glass
    float3 reflDir = reflect(-V, N);
    float2 reflUV = clamp(screenUV + reflDir.xy * float2(0.08, -0.08), 0.005, 0.995);
    float3 behindCol = gSceneCopy.Sample(gSampClamp, screenUV).rgb;
    float3 envCol = gSceneCopy.Sample(gSampClamp, reflUV).rgb;

    // Negative tint.a encodes one-way mirror: front face (+normal) = dark mirror, back face = tinted clear
    bool isOneWay = (i.tint.a < 0.0);
    float baseAlpha = isOneWay ? (isFrontFace ? 0.80 : 0.12) : min(i.tint.a, 0.14);
    float reflBoost = isOneWay ? (isFrontFace ? 0.82 : 0.08) : (fresnel * 0.55 + baseAlpha * 0.25);
    // Subtle smudges/fingerprints from roughness increase opacity slightly
    float smudge = saturate((roughness - 0.08) * 1.2);
    float alpha = saturate(baseAlpha + fresnel * (isOneWay && !isFrontFace ? 0.12 : 0.28) + smudge * 0.12);

    // Light specular catch from nearby lights
    float3 specSum = float3(0, 0, 0);
    int numLights = (int)gLightCounts.x;
    [loop] for (int li = 0; li < numLights; ++li) {
        TubeLight L = gLights[li];
        float3 closest = ClosestPointOnSegment(L.posA.xyz, L.posB.xyz, i.worldPos);
        float3 toL = closest - i.worldPos;
        float distSq = dot(toL, toL);
        float range = L.posA.w;
        if (distSq > range * range) continue;
        float dist = sqrt(max(distSq, 1e-4));
        float3 lDir = toL / dist;
        float3 H = normalize(V + lDir);
        float NdotH = max(dot(N, H), 0.0);
        float spec = D_GGX(NdotH, max(roughness, 0.04)) * 0.16;
        float atten = 1.0 / (1.0 + 0.45 * distSq);
        specSum += L.colorShadow.rgb * abs(L.posB.w) * spec * atten;
    }

    float3 glassTint = texCol.rgb * i.tint.rgb;
    float3 finalRGB = lerp(behindCol * lerp(float3(1,1,1), glassTint, 0.45), envCol * 0.55 + glassTint * 0.20, saturate(reflBoost)) + specSum;
    return float4(finalRGB, alpha);
}

// ==================== GPU-SKINNED CHARACTER SHADERS ====================
cbuffer SkinnedCB : register(b1) {
    row_major float4x4 gCharWorld;
    float4 gCharMorph;     // x=blink, y=brow, z=mouth, w=SWAT uniform
    float4 gCharHairCol;   // rgb=hair color
    row_major float4x4 gBones[24];
};

Texture2D gCharFaceAlb : register(t8);
Texture2D gCharFaceNrm : register(t9);
Texture2D gCharFaceArm : register(t10);
Texture2D gCharEyeTex  : register(t11);
Texture2D gCharUnifAlb : register(t12);
Texture2D gCharUnifNrm : register(t13);
Texture2D gCharUnifArm : register(t14);

struct SkinVSIn {
    float3 pos       : POSITION;
    float3 normal    : NORMAL;
    float2 uv        : TEXCOORD0;
    uint4  boneIdx   : BLENDINDICES;
    float4 boneWgt   : BLENDWEIGHT;
    float3 blinkD    : TEXCOORD1;
    float3 browD     : TEXCOORD2;
    float3 mouthD    : TEXCOORD3;
    uint   matId     : TEXCOORD4;
};

struct SkinVSOut {
    float4 svPos     : SV_POSITION;
    float3 worldPos  : TEXCOORD0;
    float3 normalW   : TEXCOORD1;
    float2 uv        : TEXCOORD2;
    nointerpolation uint matId : TEXCOORD3;
    float2 restHead : TEXCOORD4; // rest-space height and head-bone influence
};

void EvalSkin(SkinVSIn v, out float3 outPosW, out float3 outNormW) {
    float3 localP = v.pos + v.blinkD * gCharMorph.x + v.browD * gCharMorph.y + v.mouthD * gCharMorph.z;
    float4 p4 = float4(localP, 1.0);
    float4 n4 = float4(v.normal, 0.0);

    float4 sp = mul(p4, gBones[v.boneIdx.x]) * v.boneWgt.x
              + mul(p4, gBones[v.boneIdx.y]) * v.boneWgt.y
              + mul(p4, gBones[v.boneIdx.z]) * v.boneWgt.z
              + mul(p4, gBones[v.boneIdx.w]) * v.boneWgt.w;
    float3 sn = mul(n4, gBones[v.boneIdx.x]).xyz * v.boneWgt.x
              + mul(n4, gBones[v.boneIdx.y]).xyz * v.boneWgt.y
              + mul(n4, gBones[v.boneIdx.z]).xyz * v.boneWgt.z
              + mul(n4, gBones[v.boneIdx.w]).xyz * v.boneWgt.w;

    outPosW = mul(float4(sp.xyz, 1.0), gCharWorld).xyz;
    outNormW = normalize(mul(float4(sn, 0.0), gCharWorld).xyz);
}

SkinVSOut SkinnedVSMain(SkinVSIn v) {
    SkinVSOut o;
    float3 wp, wn;
    EvalSkin(v, wp, wn);
    o.worldPos = wp;
    o.svPos = mul(float4(wp, 1.0), gViewProj);
    o.normalW = wn;
    o.uv = v.uv;
    o.matId = v.matId;
    float headWeight = (v.boneIdx.x == 5 ? v.boneWgt.x : 0.0) + (v.boneIdx.y == 5 ? v.boneWgt.y : 0.0) +
                       (v.boneIdx.z == 5 ? v.boneWgt.z : 0.0) + (v.boneIdx.w == 5 ? v.boneWgt.w : 0.0);
    o.restHead = float2(v.pos.y, headWeight);
    return o;
}

float4 SkinnedShadowVSMain(SkinVSIn v) : SV_POSITION {
    float3 wp, wn;
    EvalSkin(v, wp, wn);
    return mul(float4(wp, 1.0), gViewProj);
}

PSOut SkinnedPSMain(SkinVSOut i) {
    PSOut o;
    float3 albedo = float3(0.5, 0.5, 0.5);
    float3 nMap = float3(0, 0, 1);
    float ao = 0.96, roughness = 0.55, metallic = 0.0;
    bool isSkin = (i.matId == 0 && gCharMorph.w < 0.5);
    // Hide the exposed face and head accessories, but retain uniform shoulders and collar rigged to the spine/neck.
    if (gCharMorph.w > 0.5 && i.restHead.x > 1.43 && (i.matId == 0 ||
        ((i.matId == 1 || i.matId == 2 || i.matId == 3) && i.restHead.y > 0.30))) clip(-1.0);

    if (i.matId == 0) {
        if (gCharMorph.w > 0.5) {
            albedo = float3(0.024, 0.031, 0.038); nMap = float3(0, 0, 1); roughness = 0.90;
        } else {
            albedo = gCharFaceAlb.Sample(gSampAniso, i.uv).rgb;
            nMap = gCharFaceNrm.Sample(gSampAniso, i.uv).xyz * 2.0 - 1.0;
            float3 arm = gCharFaceArm.Sample(gSampAniso, i.uv).rgb;
            ao = arm.r; roughness = clamp(arm.g, 0.28, 0.85);
        }
    } else if (i.matId == 1) {
        float2 uuv = i.uv * 5.0;
        albedo = gCharUnifAlb.Sample(gSampAniso, uuv).rgb;
        if (gCharMorph.w > 0.5) {
            float shade = lerp(0.80, 1.22, gCharHairCol.w);
            albedo = lerp(albedo, float3(0.065, 0.072, 0.080), 0.88) * shade;
        }
        nMap = gCharUnifNrm.Sample(gSampAniso, uuv).xyz * 2.0 - 1.0;
        float3 arm = gCharUnifArm.Sample(gSampAniso, uuv).rgb;
        ao = arm.r;
        roughness = clamp(arm.g, 0.72, 0.94);
    } else if (i.matId == 2) {
        albedo = float3(0.016, 0.017, 0.020);
        roughness = 0.42;
        metallic = 0.06;
    } else if (i.matId == 3) {
        if (gCharMorph.w > 0.5) { albedo = float3(0.055, 0.070, 0.080); roughness = 0.68; metallic = 0.10; }
        else { albedo = float3(0.84, 0.72, 0.34); roughness = 0.22; metallic = 0.92; }
    } else if (i.matId == 4) {
        if (gCharMorph.w > 0.5) clip(-1.0);
        albedo = gCharEyeTex.Sample(gSampAniso, i.uv).rgb;
        roughness = 0.14; // realistic corneal wet glint without SSR artifact
    } else if (i.matId == 5) {
        if (gCharMorph.w > 0.5) clip(-1.0);
        float hairStr = sin(i.uv.x * 240.0 + sin(i.uv.y * 18.0) * 1.5) * 0.5 + 0.5;
        float hairStr2 = cos(i.uv.x * 520.0 + i.uv.y * 36.0) * 0.5 + 0.5;
        float strandTone = lerp(0.62, 1.16, hairStr * 0.65 + hairStr2 * 0.35);
        albedo = pow(max(gCharHairCol.rgb, 0.002), 2.2) * strandTone;
        ao = 0.88;
        roughness = 0.76;
    } else if (i.matId == 6) {
        if (gCharMorph.w > 0.5) clip(-1.0);
        clip(gCharMorph.z - 0.08); // hide teeth when the lips are closed
        albedo = float3(0.82, 0.79, 0.72);
        roughness = 0.28;
    } else if (i.matId == 7) {
        albedo = float3(0.027, 0.031, 0.035); // matte tactical boot leather
        roughness = 0.64;
        metallic = 0.04;
    } else if (i.matId == 8) {
        albedo = float3(0.012, 0.014, 0.016); // matte rubber boot sole
        roughness = 0.92;
    } else {
        albedo = float3(0.82, 0.79, 0.72);
        roughness = 0.28;
    }

    // Compute quad derivatives outside per-pixel matId branch to avoid quad NaN artifacts
    float3 dpdx = ddx(i.worldPos);
    float3 dpdy = ddy(i.worldPos);
    float2 duvdx = ddx(i.uv);
    float2 duvdy = ddy(i.uv);

    float nLenSq = dot(i.normalW, i.normalW);
    float3 N = (nLenSq > 1e-6) ? normalize(i.normalW) : float3(0, 1, 0);
    if (i.matId == 0 || i.matId == 1) {
        float3 dp2perp = cross(dpdy, N);
        float3 dp1perp = cross(N, dpdx);
        float3 T = dp2perp * duvdx.x + dp1perp * duvdy.x;
        float3 B = dp2perp * duvdx.y + dp1perp * duvdy.y;
        float maxTB = max(dot(T, T), dot(B, B));
        if (maxTB > 1e-8) {
            float invmax = rsqrt(maxTB + 1e-6);
            N = normalize(N + (T * nMap.x + B * nMap.y) * invmax * 0.55);
        }
    }

    float3 V = normalize(gCameraPosTime.xyz - i.worldPos);
    float NdotV = max(dot(N, V), 0.001);
    float3 F0 = lerp(float3(0.04, 0.04, 0.04), albedo, metallic);

    float3 Lo = float3(0, 0, 0);
    int numLights = (int)gLightCounts.x;
    [loop] for (int li = 0; li < numLights; ++li) {
        TubeLight L = gLights[li];
        float3 closest = ClosestPointOnSegment(L.posA.xyz, L.posB.xyz, i.worldPos);
        float3 toL = closest - i.worldPos;
        float distSq = dot(toL, toL);
        float range = L.posA.w;
        if (distSq > range * range) continue;
        float dist = sqrt(max(distSq, 1e-4));
        float3 lDir = toL / dist;
        float rawNdotL = dot(N, lDir);
        float NdotL = max(rawNdotL, 0.0);
        if (!isSkin && NdotL <= 0.0) continue;

        float ratio = dist / range;
        float window = saturate(1.0 - ratio * ratio * ratio * ratio);
        float atten = (window * window) / (1.0 + 0.35 * distSq);
        float shadow = SampleShadowTile(i.worldPos, N, (int)L.colorShadow.w, L.lightVP);
        if (shadow <= 0.001) continue;

        float3 radiance = L.colorShadow.rgb * abs(L.posB.w) * atten * shadow;
        if (isSkin) {
            // Subsurface scattering wrap + warm dermal terminator scatter
            float wrapNdotL = saturate((rawNdotL + 0.35) / 1.35);
            float scatterBand = saturate(1.0 - abs(rawNdotL)) * saturate(rawNdotL + 0.32);
            float3 sssTint = lerp(float3(1, 1, 1), float3(1.0, 0.55, 0.40), scatterBand * 0.50);
            float3 H = normalize(V + lDir);
            float NdotH = max(dot(N, H), 0.0);
            float VdotH = saturate(dot(V, H));
            float rSkin = max(roughness, 0.28);
            float spec = min((D_GGX(NdotH, rSkin) * G_SchlickGGX(NdotV, rSkin) * G_SchlickGGX(max(NdotL, 0.05), rSkin) * (0.028 + 0.972 * pow(saturate(1.0 - VdotH), 5.0))) / max(4.0 * NdotV * max(NdotL, 0.05), 0.005), 4.0);
            Lo += (albedo / PI * sssTint * wrapNdotL + spec * NdotL) * radiance;
        } else {
            float3 H = normalize(V + lDir);
            float NdotH = max(dot(N, H), 0.0);
            float VdotH = saturate(dot(V, H));
            float rMat = max(roughness, 0.14);
            float NDF = D_GGX(NdotH, rMat);
            float G = G_SchlickGGX(NdotV, rMat) * G_SchlickGGX(NdotL, rMat);
            float3 F = F0 + (1.0 - F0) * pow(saturate(1.0 - VdotH), 5.0);
            float3 spec = min((NDF * G * F) / max(4.0 * NdotV * NdotL, 0.005), 6.0);
            if (i.matId == 7 || i.matId == 8) spec *= 0.22;
            float3 kD = (1.0 - F) * (1.0 - metallic);
            Lo += (kD * albedo / PI + spec) * radiance * NdotL;
        }
    }

    if (gFlashDirInt.w > 0.001) {
        float3 toF = gFlashPosRange.xyz - i.worldPos;
        float distSq = dot(toF, toF);
        float range = gFlashPosRange.w;
        if (distSq < range * range) {
            float dist = sqrt(max(distSq, 1e-4));
            float3 lDir = toF / dist;
            float rawNdotL = dot(N, lDir);
            float NdotL = max(rawNdotL, 0.0);
            if (NdotL > 0.0 || isSkin) {
                float cosAng = dot(-lDir, normalize(gFlashDirInt.xyz));
                if (cosAng > gFlashCone.y) {
                    float fShadow = SampleFlashShadow(i.worldPos, N);
                    if (fShadow > 0.001) {
                        float cone = smoothstep(gFlashCone.y, gFlashCone.x, cosAng);
                        float hotspot = pow(saturate((cosAng - gFlashCone.y) / max(1.0 - gFlashCone.y, 1e-4)), 2.8);
                        float ratio = dist / range;
                        float win = saturate(1.0 - ratio * ratio * ratio * ratio);
                        float atten = (win * win) / (1.0 + 0.45 * distSq);
                        float3 flashCol = float3(1.00, 0.97, 0.91) * gFlashDirInt.w * (cone * 0.50 + hotspot * 0.55) * atten * fShadow;
                        float wrap = isSkin ? saturate((rawNdotL + 0.28) / 1.28) : NdotL;
                        float3 H = normalize(V + lDir);
                        float NdotH = max(dot(N, H), 0.0);
                        float VdotH = saturate(dot(V, H));
                        float rF = max(roughness, 0.16);
                        float NDF_F = D_GGX(NdotH, rF);
                        float G_F = G_SchlickGGX(NdotV, rF) * G_SchlickGGX(max(NdotL, 0.05), rF);
                        float3 F_F = F0 + (1.0 - F0) * pow(saturate(1.0 - VdotH), 5.0);
                        float3 specF = min((NDF_F * G_F * F_F) / max(4.0 * NdotV * max(NdotL, 0.05), 0.005), 1.5);
                        if (i.matId == 1 || i.matId == 5) specF *= 0.25;
                        if (i.matId == 7 || i.matId == 8) specF *= 0.22;
                        float3 kD_F = (1.0 - F_F) * (1.0 - metallic);
                        Lo += (kD_F * albedo / PI * wrap + specF * NdotL) * flashCol;
                    }
                }
            }
        }
    }

    float hemi = N.y * 0.5 + 0.5;
    float3 ambient = lerp(gFogAmbient.rgb * 0.60, gFogAmbient.rgb * 1.25, hemi) * albedo * ao * (1.0 - metallic * 0.65);
    float3 col = ambient + Lo;
    if (any(isnan(col)) || any(isinf(col))) col = float3(0, 0, 0);
    if (any(isnan(N)) || any(isinf(N))) N = float3(0, 1, 0);
    o.color = float4(clamp(col, 0.0, 24.0), 1.0);
    o.normalRough = float4(N * 0.5 + 0.5, clamp(roughness, 0.04, 1.0));
    return o;
}
)";

static const char* kPostShaderSrc = R"(
cbuffer FrameCB : register(b0) {
    row_major float4x4 gViewProj;
    row_major float4x4 gView;
    row_major float4x4 gProj;
    row_major float4x4 gInvProj;
    row_major float4x4 gInvView;
    float4 gCameraPosTime;
    float4 gInternalRes;  // xy = internal W,H, zw = window W,H
    float4 gLightCounts;  // x = numTubeLights, y = ssaoStrength, z = ssrStrength, w = exposure
    float4 gFogAmbient;
    float4 gFlashPosRange;
    float4 gFlashDirInt;
    float4 gFlashCone;
    row_major float4x4 gFlashVP;
    float4 gPatrolFeet[2];
    float4 gWeather;
};

Texture2D gTex0 : register(t0);
Texture2D gTex1 : register(t1);
Texture2D gTex2 : register(t2);
Texture2D gTex3 : register(t3);
Texture2D gDepth : register(t4);

SamplerState gSampClamp : register(s0);
SamplerState gSampPoint : register(s1);

struct FullVSOut {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

FullVSOut FullscreenVSMain(uint id : SV_VertexID) {
    FullVSOut o;
    float2 uv = float2((id << 1) & 2, id & 2);
    o.uv = uv;
    o.pos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    return o;
}

float3 ReconstructViewPos(float2 uv, float depth) {
    float4 ndc = float4(uv.x * 2.0 - 1.0, (1.0 - uv.y) * 2.0 - 1.0, depth, 1.0);
    float4 vp = mul(ndc, gInvProj);
    return vp.xyz / vp.w;
}

float Hash12(float2 p) {
    float3 p3 = frac(float3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return frac((p3.x + p3.y) * p3.z);
}

float CloudNoise(float2 p) {
    float2 cell = floor(p), f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(Hash12(cell), Hash12(cell + float2(1, 0)), f.x),
                lerp(Hash12(cell + float2(0, 1)), Hash12(cell + float2(1, 1)), f.x), f.y);
}

// t0 = depth, t1 = normalRough
float SSAOPSMain(FullVSOut i) : SV_TARGET0 {
    float depth = gTex0.SampleLevel(gSampPoint, i.uv, 0).r;
    if (depth >= 0.9999) return 1.0;

    float3 vp = ReconstructViewPos(i.uv, depth);
    float3 wnRaw = gTex1.SampleLevel(gSampPoint, i.uv, 0).xyz * 2.0 - 1.0;
    if (any(isnan(wnRaw)) || any(isinf(wnRaw)) || dot(wnRaw, wnRaw) < 1e-5) wnRaw = float3(0, 1, 0);
    float3 wn = normalize(wnRaw);
    float3 vn = normalize(mul(float4(wn, 0.0), gView).xyz);

    static const float3 dirs[12] = {
        float3( 0.355,  0.125,  0.24), float3(-0.312,  0.295,  0.31),
        float3( 0.145, -0.415,  0.22), float3(-0.225, -0.185,  0.45),
        float3( 0.565, -0.095,  0.18), float3(-0.485,  0.115,  0.29),
        float3( 0.085,  0.545,  0.25), float3(-0.115, -0.525,  0.21),
        float3( 0.412,  0.415,  0.55), float3(-0.425, -0.395,  0.48),
        float3( 0.195, -0.225,  0.75), float3(-0.165,  0.245,  0.72)
    };

    float angle = Hash12(i.uv * gInternalRes.xy) * 6.283185;
    float s = sin(angle), c = cos(angle);
    float radius = 0.42;
    float occ = 0.0;

    [unroll] for (int k = 0; k < 12; ++k) {
        float3 d = dirs[k];
        float3 rd = float3(d.x * c - d.y * s, d.x * s + d.y * c, d.z);
        if (dot(rd, vn) < 0.0) rd = -rd;
        float3 samplePos = vp + rd * radius;
        float4 proj = mul(float4(samplePos, 1.0), gProj);
        float2 suv = float2(proj.x / proj.w * 0.5 + 0.5, 1.0 - (proj.y / proj.w * 0.5 + 0.5));
        if (suv.x < 0.0 || suv.x > 1.0 || suv.y < 0.0 || suv.y > 1.0) continue;

        float sDepth = gTex0.SampleLevel(gSampPoint, suv, 0).r;
        float3 sVP = ReconstructViewPos(suv, sDepth);
        float rangeCheck = smoothstep(0.0, 1.0, radius / max(abs(vp.z - sVP.z), 0.001));
        occ += (sVP.z <= samplePos.z - 0.015 ? 1.0 : 0.0) * rangeCheck;
    }

    float ao = 1.0 - (occ / 12.0) * gLightCounts.y;
    if (isnan(ao) || isinf(ao)) ao = 1.0;
    return saturate(ao);
}

// Generic separable 5-tap blur (t0 = input)
float4 BlurHPSMain(FullVSOut i) : SV_TARGET0 {
    float2 texel = 1.0 / (gInternalRes.xy * 0.5);
    static const float w[5] = {0.06, 0.24, 0.40, 0.24, 0.06};
    float4 sum = 0;
    [unroll] for (int k = -2; k <= 2; ++k) {
        sum += gTex0.SampleLevel(gSampClamp, i.uv + float2(k * texel.x, 0), 0) * w[k + 2];
    }
    return sum;
}

float4 BlurVPSMain(FullVSOut i) : SV_TARGET0 {
    float2 texel = 1.0 / (gInternalRes.xy * 0.5);
    static const float w[5] = {0.06, 0.24, 0.40, 0.24, 0.06};
    float4 sum = 0;
    [unroll] for (int k = -2; k <= 2; ++k) {
        sum += gTex0.SampleLevel(gSampClamp, i.uv + float2(0, k * texel.y), 0) * w[k + 2];
    }
    return sum;
}

// Screen-space reflections for smooth surfaces (t0=hdr, t1=depth, t2=normalRough)
float4 SSRPSMain(FullVSOut i) : SV_TARGET0 {
    float4 nr = gTex2.SampleLevel(gSampPoint, i.uv, 0);
    float rough = nr.a;
    if (rough > 0.38 || any(isnan(nr))) return float4(0, 0, 0, 0);

    float depth = gTex1.SampleLevel(gSampPoint, i.uv, 0).r;
    if (depth >= 0.9999) return float4(0, 0, 0, 0);

    float3 vp = ReconstructViewPos(i.uv, depth);
    float3 wnRaw = nr.xyz * 2.0 - 1.0;
    if (dot(wnRaw, wnRaw) < 1e-5) return float4(0, 0, 0, 0);
    float3 wn = normalize(wnRaw);
    float3 vn = normalize(mul(float4(wn, 0.0), gView).xyz);
    float3 vDir = normalize(vp);
    float3 rDir = normalize(reflect(vDir, vn));
    if (rDir.z < 0.0) return float4(0, 0, 0, 0); // don't trace behind camera

    float stepSize = 0.16;
    float3 rayPos = vp + vn * 0.03;
    float2 hitUV = float2(-1, -1);
    float hitMask = 0.0;

    [loop] for (int s = 1; s <= 24; ++s) {
        rayPos += rDir * stepSize;
        stepSize *= 1.08;
        float4 proj = mul(float4(rayPos, 1.0), gProj);
        if (proj.w <= 0.001) break;
        float2 suv = float2(proj.x / proj.w * 0.5 + 0.5, 1.0 - (proj.y / proj.w * 0.5 + 0.5));
        if (suv.x < 0.0 || suv.x > 1.0 || suv.y < 0.0 || suv.y > 1.0) break;

        float sDepth = gTex1.SampleLevel(gSampPoint, suv, 0).r;
        float3 sVP = ReconstructViewPos(suv, sDepth);
        float dz = rayPos.z - sVP.z;
        if (dz > 0.01 && dz < 0.45) {
            hitUV = suv;
            float edgeFade = saturate(min(min(suv.x, 1.0 - suv.x), min(suv.y, 1.0 - suv.y)) * 8.0);
            float roughFade = saturate(1.0 - rough / 0.38);
            float fresnel = pow(saturate(1.0 - max(dot(-vDir, vn), 0.0)), 3.0);
            hitMask = edgeFade * roughFade * lerp(0.18, 0.85, fresnel) * gLightCounts.z;
            break;
        }
    }

    if (hitMask <= 0.001 || isnan(hitMask)) return float4(0, 0, 0, 0);
    float3 col = gTex0.SampleLevel(gSampClamp, hitUV, 0).rgb;
    if (any(isnan(col)) || any(isinf(col))) return float4(0, 0, 0, 0);
    return float4(clamp(col, 0.0, 16.0), saturate(hitMask));
}

// Bloom prefilter (t0 = hdr) — NaN/Inf safe
float4 BloomPrefilterPSMain(FullVSOut i) : SV_TARGET0 {
    float3 col = gTex0.SampleLevel(gSampClamp, i.uv, 0).rgb;
    if (any(isnan(col)) || any(isinf(col))) col = float3(0, 0, 0);
    col = clamp(col, 0.0, 24.0);
    float lum = dot(col, float3(0.2126, 0.7152, 0.0722));
    float knee = max(lum - 1.05, 0.0) / max(lum, 0.001);
    return float4(col * knee * 0.50, 1.0);
}

float RainLayer(float2 uv, float2 grid, float time, float seed, float density) {
    float2 p = uv * grid;
    float wind = 0.10f + 0.045f * sin(time * 0.17f + seed);
    p.x -= p.y * wind * (grid.x / grid.y);
    p.y -= time * (1.35f + seed * 0.28f);
    float2 cell = floor(p), f = frac(p);
    float h = Hash12(cell + seed * 31.7);
    if (h > density) return 0.0;
    float h2 = Hash12(cell + seed * 13.1 + 7.3);
    float h3 = Hash12(cell + seed * 8.3 + 19.1);
    float x = f.x - (0.15 + h2 * 0.70);
    float width = 0.012f + h3 * 0.025f;
    float streak = 1.0 - smoothstep(width * 0.20, width, abs(x));
    float center = 0.48 + (h3 - 0.5) * 0.18;
    float length = 0.14 + h2 * 0.32;
    float q = (f.y - center) / length;
    float tail = exp(-q * q * 4.0) * (1.0 - smoothstep(0.72, 1.0, abs(q)));
    return streak * tail * (0.35 + h3 * 0.65);
}

float3 ACESFilm(float3 x) {
    float a = 2.51;
    float b = 0.03;
    float c = 2.43;
    float d = 0.59;
    float e = 0.14;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

// Final retro-realistic composite & careful sharp-bilinear upscale
// t0=hdr, t1=ssaoBlur, t2=ssr, t3=bloom
float4 PostUpscalePSMain(FullVSOut i) : SV_TARGET0 {
    // Sharp-bilinear upscale: preserves crisp low-res pixel edges without harsh nearest aliasing
    float2 texSize = gInternalRes.xy;
    float2 texel = i.uv * texSize - 0.5;
    float2 f = frac(texel);
    float2 sharpF = smoothstep(0.18, 0.82, f);
    float2 sampleUV = (floor(texel) + sharpF + 0.5) / texSize;

    // Subtle edge-only analog chromatic softness (~0.6 internal pixel at corners)
    float2 centered = i.uv - 0.5;
    float r2 = dot(centered, centered);
    float ca = r2 * 0.0020;
    float3 colR = gTex0.SampleLevel(gSampClamp, sampleUV + centered * ca, 0).rgb;
    float3 colG = gTex0.SampleLevel(gSampClamp, sampleUV, 0).rgb;
    float3 colB = gTex0.SampleLevel(gSampClamp, sampleUV - centered * ca, 0).rgb;
    float3 hdr = float3(colR.r, colG.g, colB.b);

    float ssao = gTex1.SampleLevel(gSampClamp, sampleUV, 0).r;
    float4 ssr = gTex2.SampleLevel(gSampClamp, sampleUV, 0);
    float3 bloom = gTex3.SampleLevel(gSampClamp, i.uv, 0).rgb;

    if (any(isnan(hdr)) || any(isinf(hdr))) hdr = float3(0, 0, 0);
    if (isnan(ssao) || isinf(ssao)) ssao = 1.0;
    if (any(isnan(ssr)) || any(isinf(ssr))) ssr = float4(0, 0, 0, 0);
    if (any(isnan(bloom)) || any(isinf(bloom))) bloom = float3(0, 0, 0);

    // Apply SSAO softly to ambient/shadowed regions without crushing lights
    hdr *= lerp(1.0, ssao, 0.72);
    hdr = lerp(hdr, ssr.rgb, saturate(ssr.a * 0.65));
    hdr += bloom * 0.42;

    float depth = gDepth.SampleLevel(gSampPoint, i.uv, 0).r;
    if (gWeather.z > 0.01) {
        float viewDepth = depth >= 0.9999 ? 100.0 : length(ReconstructViewPos(i.uv, depth));
        if (depth >= 0.9999) {
            float horizon = exp(-abs(i.uv.y - 0.53) * 3.2);
            float2 cloudUV = i.uv * float2(12, 7) + float2(gCameraPosTime.w * 0.035, 0);
            float cloud = CloudNoise(cloudUV) * 0.72 + CloudNoise(cloudUV * 2.1 + 9.0) * 0.28;
            float3 sky = lerp(float3(0.008, 0.017, 0.036), float3(0.040, 0.060, 0.090), horizon);
            sky += cloud * 0.010 * (1.0 - horizon * 0.5);
            hdr = lerp(hdr, sky, gWeather.z);
        }
        float farMask = smoothstep(2.5, 8.0, viewDepth);
        float midMask = smoothstep(4.0, 12.0, viewDepth);
        float nearMask = smoothstep(8.0, 18.0, viewDepth);
        float speed = 1.0 + gWeather.y * 0.65;
        float rain = RainLayer(i.uv, float2(67, 27), gCameraPosTime.w * speed, 1.0, 0.32) * farMask * 0.72;
        rain += RainLayer(i.uv, float2(39, 15), gCameraPosTime.w * speed * 1.22, 2.0, 0.26) * midMask * 0.85;
        rain += RainLayer(i.uv, float2(18, 7), gCameraPosTime.w * speed * 1.48, 3.0, 0.20) * nearMask * 0.55;
        hdr += float3(0.34, 0.44, 0.58) * rain * gWeather.x * 0.16;
    }

    // Exposure + muted atmospheric filmic grade (Fears to Fathom realism)
    hdr *= gLightCounts.w;
    float3 mapped = ACESFilm(hdr);

    // Subtle cool-slate shadow / desaturated realism grade
    float luma = dot(mapped, float3(0.299, 0.587, 0.114));
    mapped = lerp(float3(luma, luma, luma), mapped, 0.86);
    mapped = pow(max(mapped, 0.0), float3(1.0 / 2.2, 1.0 / 2.2, 1.0 / 2.2));

    // Subtle vignette
    float vig = 1.0 - r2 * 0.38;
    mapped *= saturate(vig);

    // Mild analog film grain (tied to internal pixel grid for cohesive retro camera feel)
    float2 grainCoord = floor(i.uv * texSize) + frac(gCameraPosTime.w * float2(17.3, 31.7)) * 256.0;
    float grain = (Hash12(grainCoord) - 0.5) * 0.026;
    mapped += grain;

    // Subtle 6-bit-per-channel ordered Bayer dither / retro compression feel (very mild)
    float2 bayerPos = fmod(floor(i.uv * texSize), 4.0);
    float bayer = frac((bayerPos.x * 0.25 + bayerPos.y * 0.0625) * 3.7) - 0.5;
    mapped = floor(saturate(mapped) * 96.0 + bayer * 0.75) / 96.0;

    return float4(saturate(mapped), 1.0);
}
)";

bool ShaderLibrary::CompileShader(const char* source, const char* entry, const char* target, ID3DBlob** outBlob) {
    ComPtr<ID3DBlob> err;
    UINT flags = D3DCOMPILE_ENABLE_STRICTNESS;
#if defined(_DEBUG)
    flags |= D3DCOMPILE_DEBUG;
#else
    flags |= D3DCOMPILE_OPTIMIZATION_LEVEL3;
#endif
    HRESULT hr = D3DCompile(source, strlen(source), nullptr, nullptr, nullptr, entry, target, flags, 0, outBlob, &err);
    if (FAILED(hr)) {
        std::ofstream f("shader_error.log", std::ios::app);
        f << "D3DCompile FAILED hr=0x" << std::hex << hr << " entry=" << entry << "\n";
        if (err) {
            const char* msg = static_cast<const char*>(err->GetBufferPointer());
            OutputDebugStringA(msg);
            f << msg << "\n";
        }
        return false;
    }
    return true;
}

bool ShaderLibrary::Init(ID3D11Device* device) {
    ComPtr<ID3DBlob> vsBlob, psBlob;
    std::ofstream slog("shader_error.log", std::ios::trunc);
    auto chk = [&](HRESULT hr, const char* name) {
        if (FAILED(hr)) { slog << "Create failed: " << name << " hr=0x" << std::hex << hr << "\n"; return false; }
        return true;
    };

    if (!CompileShader(kSceneShaderSrc, "VSMain", "vs_5_0", &vsBlob)) return false;
    if (!chk(device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &m_sceneVS), "sceneVS")) return false;

    D3D11_INPUT_ELEMENT_DESC layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TANGENT",  0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 32, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"INSTANCE_M",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0,  D3D11_INPUT_PER_INSTANCE_DATA, 1},
        {"INSTANCE_M",    1, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 16, D3D11_INPUT_PER_INSTANCE_DATA, 1},
        {"INSTANCE_M",    2, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 32, D3D11_INPUT_PER_INSTANCE_DATA, 1},
        {"INSTANCE_M",    3, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 48, D3D11_INPUT_PER_INSTANCE_DATA, 1},
        {"INSTANCE_MAT",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 64, D3D11_INPUT_PER_INSTANCE_DATA, 1},
        {"INSTANCE_TINT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 80, D3D11_INPUT_PER_INSTANCE_DATA, 1},
    };
    if (!chk(device->CreateInputLayout(layout, _countof(layout), vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), &m_sceneLayout), "inputLayout")) return false;

    if (!CompileShader(kSceneShaderSrc, "PSMain", "ps_5_0", &psBlob)) return false;
    if (!chk(device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &m_scenePS), "scenePS")) return false;

    if (!CompileShader(kSceneShaderSrc, "TransparentPSMain", "ps_5_0", &psBlob)) return false;
    if (!chk(device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &m_transparentPS), "transparentPS")) return false;

    if (!CompileShader(kSceneShaderSrc, "ShadowVSMain", "vs_5_0", &vsBlob)) return false;
    if (!chk(device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &m_shadowVS), "shadowVS")) return false;

    if (!CompileShader(kSceneShaderSrc, "SkinnedVSMain", "vs_5_0", &vsBlob)) return false;
    if (!chk(device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &m_skinnedVS), "skinnedVS")) return false;

    D3D11_INPUT_ELEMENT_DESC skinLayout[] = {
        {"POSITION",     0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL",       0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD",     0, DXGI_FORMAT_R32G32_FLOAT,       0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"BLENDINDICES", 0, DXGI_FORMAT_R8G8B8A8_UINT,      0, 32, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"BLENDWEIGHT",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 36, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD",     1, DXGI_FORMAT_R32G32B32_FLOAT,    0, 52, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD",     2, DXGI_FORMAT_R32G32B32_FLOAT,    0, 64, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD",     3, DXGI_FORMAT_R32G32B32_FLOAT,    0, 76, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD",     4, DXGI_FORMAT_R32_UINT,           0, 88, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    if (!chk(device->CreateInputLayout(skinLayout, _countof(skinLayout), vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), &m_skinnedLayout), "skinnedLayout")) return false;

    if (!CompileShader(kSceneShaderSrc, "SkinnedShadowVSMain", "vs_5_0", &vsBlob)) return false;
    if (!chk(device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &m_skinnedShadowVS), "skinnedShadowVS")) return false;

    if (!CompileShader(kSceneShaderSrc, "SkinnedPSMain", "ps_5_0", &psBlob)) return false;
    if (!chk(device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &m_skinnedPS), "skinnedPS")) return false;

    if (!CompileShader(kPostShaderSrc, "FullscreenVSMain", "vs_5_0", &vsBlob)) return false;
    if (!chk(device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &m_fullscreenVS), "fullscreenVS")) return false;

    if (!CompileShader(kPostShaderSrc, "SSAOPSMain", "ps_5_0", &psBlob)) return false;
    if (!chk(device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &m_ssaoPS), "ssaoPS")) return false;

    if (!CompileShader(kPostShaderSrc, "BlurHPSMain", "ps_5_0", &psBlob)) return false;
    if (!chk(device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &m_blurHPS), "blurHPS")) return false;

    if (!CompileShader(kPostShaderSrc, "BlurVPSMain", "ps_5_0", &psBlob)) return false;
    if (!chk(device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &m_blurVPS), "blurVPS")) return false;

    if (!CompileShader(kPostShaderSrc, "SSRPSMain", "ps_5_0", &psBlob)) return false;
    if (!chk(device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &m_ssrPS), "ssrPS")) return false;

    if (!CompileShader(kPostShaderSrc, "BloomPrefilterPSMain", "ps_5_0", &psBlob)) return false;
    if (!chk(device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &m_bloomPrefilterPS), "bloomPrefilterPS")) return false;

    if (!CompileShader(kPostShaderSrc, "PostUpscalePSMain", "ps_5_0", &psBlob)) return false;
    if (!chk(device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &m_postUpscalePS), "postUpscalePS")) return false;

    return true;
}

} // namespace be
