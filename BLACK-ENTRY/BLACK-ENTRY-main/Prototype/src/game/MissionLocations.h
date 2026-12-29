#pragma once
#include "core/Math.h"

namespace be::mission {

inline constexpr float kBasementY = -8.0f;
inline constexpr float kTruckFloorY = kBasementY + 0.60f;
inline constexpr float kTruckRampStart = -4.65f;
inline constexpr float kTruckRampEnd = -3.80f;
inline constexpr float kTruckGuardZ = kTruckRampStart + 0.24f;
inline constexpr float kElevatorRideDuration = 20.0f;
inline constexpr int kSwatCount = 12;
inline constexpr float kBasementMinX = -3.0f, kBasementMaxX = 21.0f;
inline constexpr float kBasementMinZ = -14.0f, kBasementMaxZ = 8.0f;
inline constexpr float kGarageGateZ = 7.70f;
inline constexpr float kGarageGateWidth = 5.4f;
inline constexpr float kGarageGateHeight = 3.65f;
inline constexpr float kTruckFrontZ = 1.35f;
inline constexpr float kTransportCruiseSpeed = 6.0f;
inline constexpr float kTransportDriveDistance = 150.0f;
inline constexpr float kStreetEndZ = 185.0f;

inline const Vec3 kChair{11.52f, 0.0f, 0.05f};
inline const Vec3 kStand{11.52f, 0.0f, 0.65f};
inline const Vec3 kPhone{12.86f, 0.82f, -0.47f};
inline const Vec3 kExit{-1.20f, 0.0f, -7.59f};
inline const Vec3 kBriefing{6.55f, 0.0f, -6.00f};
inline const Vec3 kElevatorLobby{9.0f, 0.0f, -8.25f};
inline const Vec3 kElevatorPlayer{8.65f, 0.0f, -10.05f};
inline const Vec3 kElevatorGuide{9.40f, 0.0f, -10.05f};
inline const Vec3 kElevatorButton{10.12f, 1.25f, -9.38f};
inline const Vec3 kBasementGuide{8.05f, kBasementY, -8.10f};
inline const Vec3 kLocker{12.65f, kBasementY, -5.35f};
inline const Vec3 kTruckEntry{9.0f, kBasementY, kTruckRampStart};
inline const Vec3 kTruckInterior{9.0f, kTruckFloorY, -3.35f};
inline const Vec3 kPlayerSeat{9.82f, kTruckFloorY, 0.60f};
inline const Vec3 kPlayerStand{9.05f, kTruckFloorY, 0.60f};
inline const Vec3 kTruckDriver{8.55f, kTruckFloorY, 1.92f};

inline bool InsideElevator(const Vec3& p) {
    return p.x > 7.75f && p.x < 10.25f && p.z > -11.45f && p.z < -9.0f;
}

inline bool InBasement(const Vec3& p) {
    return p.y < -1.0f && p.x > kBasementMinX && p.x < kBasementMaxX && p.z > kBasementMinZ && p.z < kBasementMaxZ;
}

inline bool InsideTransport(const Vec3& p, float travel = 0.0f) {
    return p.y < -1.0f && p.x > 8.50f && p.x < 10.12f && p.z > kTruckRampEnd + travel && p.z < kTruckFrontZ + travel;
}

inline bool OnTransport(const Vec3& p, float travel = 0.0f) {
    return p.y < -1.0f && p.x > 7.8f && p.x < 10.2f && p.z > kTruckRampStart + travel && p.z < kTruckFrontZ + travel;
}

inline bool NearTransportSeat(const Vec3& p, float travel = 0.0f) {
    Vec3 seat = kPlayerSeat; seat.z += travel;
    return p.y < -1.0f && p.x > 8.70f && p.x < 10.20f && std::abs(p.z - seat.z) < 0.85f;
}

inline bool AtTransportDoor(const Vec3& p, float travel = 0.0f) {
    return p.y < -1.0f && p.x > 8.10f && p.x < 9.90f && p.z - travel < kTruckGuardZ + 0.24f &&
           p.z - travel > kTruckRampStart - 0.05f;
}

inline float TransportFloorHeight(const Vec3& p, float travel = 0.0f) {
    float z = p.z - travel;
    if (p.x < 7.8f || p.x > 10.2f || z < kTruckRampStart || z > kTruckFrontZ) return kBasementY;
    if (z >= kTruckRampEnd) return kTruckFloorY;
    return Lerp(kBasementY, kTruckFloorY, (z - kTruckRampStart) / (kTruckRampEnd - kTruckRampStart));
}

inline float HorizontalDistance(const Vec3& a, const Vec3& b) {
    return Length(Vec3{a.x - b.x, 0.0f, a.z - b.z});
}

} // namespace be::mission
