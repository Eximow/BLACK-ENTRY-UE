#pragma once
#include "core/Input.h"
#include "core/Math.h"
#include "graphics/Renderer.h"
#include "world/PoliceStation.h"
#include <vector>

namespace be {

class PlayerController {
public:
    void SetPosition(const Vec3& feetPos, float yawRad = 0.0f, float pitchRad = 0.0f);
    void Update(float dt, const Input& input, const std::vector<AABB>& colliders,
                const std::vector<AABB>* dynamicColliders = nullptr);

    Vec3 FeetPosition() const { return m_pos; }
    Vec3 EyePosition() const;
    float Yaw() const { return m_yaw; }
    float Pitch() const { return m_pitch; }
    bool IsGrounded() const { return m_grounded; }
    bool IsCrouching() const { return m_crouching; }
    bool IsSprinting() const { return m_sprinting; }
    bool IsSeated() const { return m_seated; }
    void Sit(const Vec3& feetPos, float yawRad, float pitchRad = -0.10f);
    void Stand(const Vec3& feetPos);
    void SetFloorHeight(float y) { m_floorY = y; }
    void SetTransportGuard(bool active, float travel = 0.0f) { m_transportGuard = active; m_transportTravel = travel; }
    void Translate(const Vec3& delta) { m_pos += delta; }
    void SetRide(bool active, float y, float vibration = 0.0f);
    bool IsRiding() const { return m_riding; }
    float MoveSpeed() const { return m_currentHorizontalSpeed; }

    bool ConsumeFootstepTrigger() { bool f = m_footstepTriggered; m_footstepTriggered = false; return f; }
    bool ConsumeFlashlightToggle() { bool t = m_flashToggled; m_flashToggled = false; return t; }
    bool IsFlashlightOn() const { return m_flashlightOn; }
    void SetFlashlightOn(bool on) { m_flashlightOn = on; m_flashBlend = on ? 1.0f : 0.0f; }

    FlashlightState GetFlashlightState() const;
    XMMATRIX ViewMatrix() const;

    static constexpr float kRadius = 0.27f;
    static constexpr float kStandHeight = 1.78f;
    static constexpr float kCrouchHeight = 1.15f;
    static constexpr float kStandEye = 1.64f;
    static constexpr float kCrouchEye = 1.04f;

private:
    bool CollidesAt(const Vec3& pos, float height, const std::vector<AABB>& colliders,
                    const std::vector<AABB>* dynamicColliders) const;
    void ResolveHorizontal(Vec3& pos, float height, const std::vector<AABB>& colliders,
                           const std::vector<AABB>* dynamicColliders);

    Vec3 m_pos{-1.2f, 0.0f, -6.4f};
    Vec3 m_vel{0.0f, 0.0f, 0.0f};
    float m_yaw = 0.0f;
    float m_pitch = 0.0f;

    float m_eyeHeight = kStandEye;
    float m_currentHeight = kStandHeight;
    float m_bobPhase = 0.0f;
    float m_bobOffset = 0.0f;

    // Flashlight state
    bool m_flashlightOn = false;
    bool m_flashToggled = false;
    float m_flashBlend = 0.0f;

    float m_currentHorizontalSpeed = 0.0f;
    float m_stepAccum = 0.0f;
    bool m_grounded = true;
    bool m_crouching = false;
    bool m_sprinting = false;
    bool m_seated = false;
    bool m_riding = false;
    bool m_transportGuard = false;
    float m_transportTravel = 0.0f;
    float m_floorY = 0.0f;
    bool m_footstepTriggered = false;
};

} // namespace be
