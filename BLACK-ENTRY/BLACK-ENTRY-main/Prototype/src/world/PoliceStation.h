#pragma once
#include "core/Math.h"
#include "graphics/Renderer.h"
#include <string>
#include <vector>

namespace be {

enum SurfaceType {
    SURFACE_VCT = 0,
    SURFACE_CARPET,
    SURFACE_CERAMIC,
    SURFACE_CONCRETE
};

struct StationWorld {
    std::vector<SceneObject> objects;
    std::vector<StationLight> lights;
    std::vector<AABB> colliders;
    std::vector<SceneObject> exitObjects;
    std::vector<SceneObject> elevatorObjects;
    std::vector<SceneObject> gearObjects;
    std::vector<SceneObject> garageObjects;
    std::vector<SceneObject> transportObjects;

    void Build();
    void UpdateExitDoor(float dt);
    void ToggleExitDoor() { m_exitOpen = !m_exitOpen; }
    bool ExitDoorOpen() const { return m_exitOpen; }
    bool ExitDoorUsable() const { return m_exitAngle > 0.70f; }
    float ExitDoorAngle() const { return m_exitAngle; }
    void UpdateElevator(float dt);
    void SetElevatorDoors(bool open) { m_elevatorDoorsOpen = open; }
    bool ElevatorDoorsOpen() const { return m_elevatorDoorsOpen; }
    bool ElevatorDoorsUsable() const { return m_elevatorDoorAngle > 0.72f; }
    float ElevatorDoorAngle() const { return m_elevatorDoorAngle; }
    void SetElevatorHeight(float y);
    float ElevatorHeight() const { return m_elevatorHeight; }
    void SetGearTaken(bool taken);
    bool GearTaken() const { return m_gearTaken; }
    void SetShutterOpen(bool open) { m_shutterOpen = open; }
    bool ShutterOpen() const { return m_shutterOpen; }
    bool ShutterUsable() const { return m_shutterAngle > 0.94f; }
    float ShutterAngle() const { return m_shutterAngle; }
    void UpdateShutter(float dt);
    void SetTransportTravel(float travel);
    float TransportTravel() const { return m_transportTravel; }
    void TrackTransportCollider(size_t index) { m_transportColliders.push_back(index); }
    void TrackTransportLight(size_t index) { m_transportLight = index; }
    void TrackTransportBeacon(int side, size_t index) { m_transportBeacon[side] = index; }
    void UpdateTransportLights(float time);
    size_t TransportLightIndex() const { return m_transportLight; }
    const StationLight& TransportLight() const { return lights[m_transportLight]; }
    void TrackElevatorLight(size_t index) { m_elevatorLight = index; }
    size_t ElevatorLightIndex() const { return m_elevatorLight; }
    const StationLight& ElevatorLight() const { return lights[m_elevatorLight]; }
    float FloorHeightAt(const Vec3& pos) const;
    SurfaceType GetSurfaceAt(const Vec3& pos) const;
    std::string GetRoomName(const Vec3& pos) const;

private:
    void BuildExitDoorObjects();
    void BuildElevatorObjects();
    void BuildGearObjects();
    void BuildGarageObjects();
    bool m_exitOpen = false;
    float m_exitAngle = 0.0f;
    size_t m_exitCollider[2]{};
    bool m_elevatorDoorsOpen = false;
    float m_elevatorDoorAngle = 0.0f;
    float m_elevatorHeight = 0.0f;
    size_t m_elevatorCollider[4]{};
    bool m_gearTaken = false;
    bool m_shutterOpen = false;
    float m_shutterAngle = 0.0f;
    size_t m_shutterCollider = 0;
    float m_transportTravel = 0.0f;
    std::vector<size_t> m_transportColliders;
    size_t m_transportBeacon[2]{};
    size_t m_transportLight = 0;
    size_t m_elevatorLight = 0;
};

} // namespace be
