#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>

namespace be {

using Microsoft::WRL::ComPtr;

enum TexId : int {
    TEX_VCT_FLOOR = 0,
    TEX_CARPET = 1,
    TEX_CERAMIC_TILE = 2,
    TEX_CONCRETE = 3,
    TEX_DRYWALL = 4,
    TEX_CMU_BLOCK = 5,
    TEX_CEILING_TILE = 6,
    TEX_WOOD_LAMINATE = 7,
    TEX_PAINTED_STEEL = 8,
    TEX_STAINLESS_STEEL = 9,
    TEX_DARK_FABRIC = 10,
    TEX_PLASTIC_DARK = 11,
    TEX_PAPER_DOCS = 12,
    TEX_CORKBOARD = 13,
    TEX_MONITOR_UI = 14,
    TEX_SIGN_PRECINCT = 15,
    TEX_SIGN_EXIT = 16,
    TEX_POSTER_EVAC = 17,
    TEX_CLOCK_FACE = 18,
    TEX_CARDBOARD = 19,
    TEX_FIRE_EXT = 20,
    TEX_GLASS_SMUDGE = 21,
    TEX_FLUORESCENT = 22,
    TEX_ELEC_PANEL = 23,
    TEX_UNIFORM_NAVY = 24,
    TEX_SKIN_TONE = 25,
    TEX_TACTICAL_GEAR = 26,
    TEX_OFFICE_NAME = 27,
    TEX_ELEVATOR_SIGN = 28,
    TEX_SWAT_SIGN = 29,
    TEX_LOCKER_SIGN = 30,
    TEX_WET_ASPHALT = 31,
    TEX_CITY_WINDOWS = 32,
    TEX_SHUTTER = 33,
    TEX_BALACLAVA = 34,
    TEX_HELMET = 35,
    TEX_SWAT_LIVERY = 36,
    TEX_TACTICAL_VISOR = 37,
    TEX_COUNT = 38
};

class TextureLibrary {
public:
    bool Init(ID3D11Device* device, ID3D11DeviceContext* ctx);

    ID3D11ShaderResourceView* AlbedoSRV() const { return m_albedoSRV.Get(); }
    ID3D11ShaderResourceView* NormalSRV() const { return m_normalSRV.Get(); }
    ID3D11ShaderResourceView* ArmSRV() const { return m_armSRV.Get(); }

private:
    ComPtr<ID3D11ShaderResourceView> m_albedoSRV;
    ComPtr<ID3D11ShaderResourceView> m_normalSRV;
    ComPtr<ID3D11ShaderResourceView> m_armSRV;
};

} // namespace be
