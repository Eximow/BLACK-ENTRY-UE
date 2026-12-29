#include "player/PlayerController.h"
#include "game/MissionLocations.h"
#include <algorithm>
#include <cmath>

namespace be {

void PlayerController::SetPosition(const Vec3& feetPos, float yawRad, float pitchRad) {
    m_pos = feetPos;
    m_vel = {0, 0, 0};
    m_yaw = yawRad;
    m_pitch = Clamp(pitchRad, -1.48f, 1.48f);
    m_grounded = true;
    m_seated = false;
    m_riding = false;
    m_transportGuard = false;
    m_floorY = feetPos.y < -1.0f ? feetPos.y : 0.0f;
    m_currentHeight = kStandHeight;
    m_eyeHeight = kStandEye;
    m_bobOffset = 0.0f;
    m_currentHorizontalSpeed = 0.0f;
}

void PlayerController::Sit(const Vec3& feetPos, float yawRad, float pitchRad) {
    m_pos = feetPos;
    m_vel = {0, 0, 0};
    m_yaw = yawRad;
    m_pitch = Clamp(pitchRad, -1.48f, 1.48f);
    m_seated = true;
    m_crouching = false;
    m_sprinting = false;
    m_currentHeight = 1.25f;
    m_eyeHeight = 1.20f;
    m_currentHorizontalSpeed = 0.0f;
    m_bobOffset = 0.0f;
    m_grounded = true;
    m_floorY = feetPos.y;
}

void PlayerController::Stand(const Vec3& feetPos) {
    m_pos = feetPos;
    m_vel = {0, 0, 0};
    m_seated = false;
    m_currentHeight = kStandHeight;
    m_eyeHeight = kStandEye;
    m_bobOffset = 0.0f;
    m_currentHorizontalSpeed = 0.0f;
    m_grounded = true;
    m_floorY = feetPos.y;
}

void PlayerController::SetRide(bool active, float y, float vibration) {
    m_riding = active;
    m_pos.y = y;
    m_vel.y = 0.0f;
    m_bobOffset = active ? vibration : 0.0f;
    m_grounded = true;
    m_crouching = false;
    m_sprinting = false;
    m_currentHeight = kStandHeight;
    m_eyeHeight = kStandEye;
    m_floorY = y;
}

bool PlayerController::CollidesAt(const Vec3& pos, float height, const std::vector<AABB>& colliders,
                                  const std::vector<AABB>* dynamicColliders) const {
    AABB playerBox{
        {pos.x - kRadius, pos.y + 0.05f, pos.z - kRadius},
        {pos.x + kRadius, pos.y + height, pos.z + kRadius}
    };
    auto checkList = [&](const std::vector<AABB>& list) {
        for (const auto& c : list) {
            if (!playerBox.Intersects(c)) continue;
            float cx = Clamp(pos.x, c.min.x, c.max.x);
            float cz = Clamp(pos.z, c.min.z, c.max.z);
            float dx = pos.x - cx;
            float dz = pos.z - cz;
            if (dx * dx + dz * dz < kRadius * kRadius) return true;
        }
        return false;
    };
    if (checkList(colliders)) return true;
    if (dynamicColliders && checkList(*dynamicColliders)) return true;
    return false;
}

void PlayerController::ResolveHorizontal(Vec3& pos, float height, const std::vector<AABB>& colliders,
                                         const std::vector<AABB>* dynamicColliders) {
    for (int iter = 0; iter < 4; ++iter) {
        bool moved = false;
        AABB playerBox{
            {pos.x - kRadius, pos.y + 0.05f, pos.z - kRadius},
            {pos.x + kRadius, pos.y + height, pos.z + kRadius}
        };
        auto resolveList = [&](const std::vector<AABB>& list) {
            for (const auto& c : list) {
                if (!playerBox.Intersects(c)) continue;
                float cx = Clamp(pos.x, c.min.x, c.max.x);
                float cz = Clamp(pos.z, c.min.z, c.max.z);
                float dx = pos.x - cx;
                float dz = pos.z - cz;
                float distSq = dx * dx + dz * dz;

                if (distSq < kRadius * kRadius) {
                    if (distSq > 1e-6f) {
                        float dist = std::sqrt(distSq);
                        float pen = kRadius - dist;
                        pos.x += (dx / dist) * pen;
                        pos.z += (dz / dist) * pen;
                    } else {
                        float left = pos.x - c.min.x;
                        float right = c.max.x - pos.x;
                        float back = pos.z - c.min.z;
                        float front = c.max.z - pos.z;
                        float m = std::min({left, right, back, front});
                        if (m == left) pos.x = c.min.x - kRadius;
                        else if (m == right) pos.x = c.max.x + kRadius;
                        else if (m == back) pos.z = c.min.z - kRadius;
                        else pos.z = c.max.z + kRadius;
                    }
                    playerBox.min.x = pos.x - kRadius;
                    playerBox.max.x = pos.x + kRadius;
                    playerBox.min.z = pos.z - kRadius;
                    playerBox.max.z = pos.z + kRadius;
                    moved = true;
                }
            }
        };
        resolveList(colliders);
        if (dynamicColliders) resolveList(*dynamicColliders);
        if (!moved) break;
    }
}

void PlayerController::Update(float dt, const Input& input, const std::vector<AABB>& colliders,
                              const std::vector<AABB>* dynamicColliders) {
    if (dt <= 0.0f) return;

    // 1. Clean raw mouse look
    constexpr float kSens = 0.0021f;
    m_yaw += input.MouseDeltaX() * kSens;
    m_pitch = Clamp(m_pitch - input.MouseDeltaY() * kSens, -1.48f, 1.48f);

    // Flashlight toggle on F
    if (input.WasPressed('F')) {
        m_flashlightOn = !m_flashlightOn;
        m_flashToggled = true;
    }
    m_flashBlend = Lerp(m_flashBlend, m_flashlightOn ? 1.0f : 0.0f, Clamp(dt * 24.0f, 0.0f, 1.0f));

    if (m_seated) {
        m_vel = {0, 0, 0};
        m_currentHorizontalSpeed = 0.0f;
        m_bobOffset = 0.0f;
        return;
    }

    // 2. Crouch & Sprint (the elevator allows normal walking, not sprinting).
    bool wantCrouch = !m_riding && (input.IsDown(VK_CONTROL) || input.IsDown('C'));
    if (wantCrouch) {
        m_crouching = true;
    } else if (m_crouching) {
        if (!CollidesAt(m_pos, kStandHeight, colliders, dynamicColliders)) {
            m_crouching = false;
        }
    }

    float targetHeight = m_crouching ? kCrouchHeight : kStandHeight;
    float targetEye = m_crouching ? kCrouchEye : kStandEye;
    m_currentHeight = Lerp(m_currentHeight, targetHeight, Clamp(dt * 12.0f, 0.0f, 1.0f));
    m_eyeHeight = Lerp(m_eyeHeight, targetEye, Clamp(dt * 10.0f, 0.0f, 1.0f));

    // 3. Movement input
    float forward = 0.0f, strafe = 0.0f;
    if (input.IsDown('W')) forward += 1.0f;
    if (input.IsDown('S')) forward -= 1.0f;
    if (input.IsDown('D')) strafe += 1.0f;
    if (input.IsDown('A')) strafe -= 1.0f;

    Vec3 fwdVec{std::sin(m_yaw), 0.0f, std::cos(m_yaw)};
    Vec3 rightVec{std::cos(m_yaw), 0.0f, -std::sin(m_yaw)};
    Vec3 wishDir = fwdVec * forward + rightVec * strafe;
    if (LengthSq(wishDir) > 1e-4f) wishDir = Normalize(wishDir);

    m_sprinting = !m_riding && !m_crouching && input.IsDown(VK_SHIFT) && (forward > 0.1f);
    float targetSpeed = m_riding ? 1.85f : (m_crouching ? 1.65f : (m_sprinting ? 4.35f : 2.65f));
    Vec3 targetVelXZ = wishDir * targetSpeed;

    float accel = (LengthSq(wishDir) > 0.01f) ? 14.0f : 16.0f;
    m_vel.x = Lerp(m_vel.x, targetVelXZ.x, Clamp(dt * accel, 0.0f, 1.0f));
    m_vel.z = Lerp(m_vel.z, targetVelXZ.z, Clamp(dt * accel, 0.0f, 1.0f));

    // 4. Sub-stepped horizontal collision
    Vec3 horizStep = {m_vel.x * dt, 0.0f, m_vel.z * dt};
    float stepLen = Length(horizStep);
    int subSteps = std::max(1, static_cast<int>(std::ceil(stepLen / 0.10f)));
    Vec3 sub = horizStep / static_cast<float>(subSteps);
    for (int s = 0; s < subSteps; ++s) {
        m_pos.x += sub.x;
        m_pos.z += sub.z;
        ResolveHorizontal(m_pos, m_currentHeight, colliders, dynamicColliders);
        if (m_transportGuard) {
            float localZ = m_pos.z - m_transportTravel;
            if (localZ < mission::kTruckGuardZ) { m_pos.z = m_transportTravel + mission::kTruckGuardZ; m_vel.z = 0.0f; }
            if (localZ < mission::kTruckRampEnd) {
                float oldX = m_pos.x;
                m_pos.x = Clamp(m_pos.x, 8.12f, 9.88f);
                if (std::abs(oldX - m_pos.x) > 0.001f) m_vel.x = 0.0f;
            }
        }
    }

    if (m_riding) {
        m_pos.x = Clamp(m_pos.x, 7.97f, 10.03f);
        m_pos.z = Clamp(m_pos.z, -11.25f, -9.28f);
        m_pos.y = m_floorY;
        m_vel.y = 0.0f;
        m_grounded = true;
        m_currentHorizontalSpeed = std::sqrt(m_vel.x * m_vel.x + m_vel.z * m_vel.z);
        return;
    }

    // 5. Gravity & Ground detection
    m_vel.y -= 9.81f * dt;
    m_pos.y += m_vel.y * dt;

    float floorY = m_transportGuard ? mission::TransportFloorHeight(m_pos, m_transportTravel) : m_floorY;
    for (const auto& c : colliders) {
        if (m_pos.x + kRadius * 0.7f > c.min.x && m_pos.x - kRadius * 0.7f < c.max.x &&
            m_pos.z + kRadius * 0.7f > c.min.z && m_pos.z - kRadius * 0.7f < c.max.z) {
            if (c.max.y <= m_pos.y + 0.15f && c.max.y > floorY) {
                floorY = c.max.y;
            }
        }
    }

    if (m_transportGuard && m_pos.y <= floorY + 0.20f && m_pos.y >= floorY - 0.20f) {
        m_pos.y = floorY;
        m_vel.y = 0.0f;
        m_grounded = true;
    } else if (m_pos.y <= floorY) {
        m_pos.y = floorY;
        m_vel.y = 0.0f;
        m_grounded = true;
    } else {
        m_grounded = false;
    }

    // 6. Subtle, comfortable normal first-person head-bob & footstep cadence
    m_currentHorizontalSpeed = std::sqrt(m_vel.x * m_vel.x + m_vel.z * m_vel.z);
    if (m_grounded && m_currentHorizontalSpeed > 0.25f) {
        float freq = m_sprinting ? 11.5f : (m_crouching ? 6.5f : 8.5f);
        m_bobPhase += dt * freq;
        float amp = m_sprinting ? 0.022f : (m_crouching ? 0.010f : 0.015f);
        m_bobOffset = Lerp(m_bobOffset, std::sin(m_bobPhase) * amp, Clamp(dt * 12.0f, 0.0f, 1.0f));

        m_stepAccum += m_currentHorizontalSpeed * dt;
        float stepDist = m_sprinting ? 1.55f : (m_crouching ? 1.05f : 1.32f);
        if (m_stepAccum >= stepDist) {
            m_stepAccum -= stepDist;
            m_footstepTriggered = true;
        }
    } else {
        m_bobOffset = Lerp(m_bobOffset, 0.0f, Clamp(dt * 10.0f, 0.0f, 1.0f));
    }
}

Vec3 PlayerController::EyePosition() const {
    return {m_pos.x, m_pos.y + m_eyeHeight + m_bobOffset, m_pos.z};
}

XMMATRIX PlayerController::ViewMatrix() const {
    Vec3 eye = EyePosition();
    Vec3 lookDir{
        std::cos(m_pitch) * std::sin(m_yaw),
        std::sin(m_pitch),
        std::cos(m_pitch) * std::cos(m_yaw)
    };
    XMVECTOR eyeV = XMVectorSet(eye.x, eye.y, eye.z, 1.0f);
    XMVECTOR atV = XMVectorSet(eye.x + lookDir.x, eye.y + lookDir.y, eye.z + lookDir.z, 1.0f);
    XMVECTOR upV = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    return XMMatrixLookAtLH(eyeV, atV, upV);
}

FlashlightState PlayerController::GetFlashlightState() const {
    FlashlightState fs{};
    fs.enabled = m_flashlightOn;
    fs.blend = m_flashBlend;
    fs.lensDistort = 0.0f;
    fs.exertion = 0.0f;

    Vec3 eye = EyePosition();
    Vec3 lookDir{
        std::cos(m_pitch) * std::sin(m_yaw),
        std::sin(m_pitch),
        std::cos(m_pitch) * std::cos(m_yaw)
    };
    Vec3 right{std::cos(m_yaw), 0.0f, -std::sin(m_yaw)};
    Vec3 up = Cross(lookDir, right);

    fs.pos = eye + right * 0.14f - up * 0.08f + lookDir * 0.08f;
    fs.dir = Normalize(lookDir);
    fs.range = 24.0f;
    fs.intensity = 2.6f;
    return fs;
}

} // namespace be
