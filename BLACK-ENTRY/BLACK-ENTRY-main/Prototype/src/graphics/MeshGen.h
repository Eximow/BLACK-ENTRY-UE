#pragma once
#include "core/Math.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <vector>

namespace be {

using Microsoft::WRL::ComPtr;

struct Vertex {
    Vec3 pos;
    Vec3 normal;
    Vec2 uv;
    Vec3 tangent;
};

enum MeshId : uint16_t {
    MESH_UNIT_BOX = 0,
    MESH_BEVEL_BOX,
    MESH_CYLINDER,
    MESH_DOME_TANK,
    MESH_HOLLOW_MUG,
    MESH_CASTER_STAR,
    MESH_CHAIR_CUSHION,
    MESH_HANDSET,
    MESH_TOILET_BOWL,
    MESH_SINK_BASIN,
    MESH_TROFFER_TUBE,
    MESH_EXT_HORN,
    MESH_DOOR_PANEL,
    MESH_LEVER_HANDLE,
    MESH_TRASH_BIN,
    MESH_QUAD_PANE,
    MESH_CAPSULE,
    MESH_CHAR_TORSO,
    MESH_CHAR_HEAD,
    MESH_TACTICAL_HELMET,
    MESH_TACTICAL_VISOR,
    MESH_COUNT
};

struct GpuMesh {
    ComPtr<ID3D11Buffer> vb;
    ComPtr<ID3D11Buffer> ib;
    uint32_t indexCount = 0;
    AABB localBounds;
};

class MeshLibrary {
public:
    bool Init(ID3D11Device* device);
    const GpuMesh& Get(MeshId id) const { return m_meshes[id]; }

private:
    bool UploadMesh(ID3D11Device* device, MeshId id, const std::vector<Vertex>& verts, const std::vector<uint32_t>& indices);
    GpuMesh m_meshes[MESH_COUNT]{};
};

} // namespace be
