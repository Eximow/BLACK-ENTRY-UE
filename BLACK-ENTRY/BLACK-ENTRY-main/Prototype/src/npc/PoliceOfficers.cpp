#include "npc/PoliceOfficers.h"
#include "game/MissionLocations.h"
#include "graphics/MeshGen.h"
#include "graphics/TextureGen.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace be {

namespace {

enum BoneIdx {
    B_ROOT = 0, B_PELVIS, B_SPINE01, B_SPINE02, B_NECK, B_HEAD, B_JAW, B_EYE_L, B_EYE_R,
    B_CLAV_L, B_UARM_L, B_FARM_L, B_HAND_L,
    B_CLAV_R, B_UARM_R, B_FARM_R, B_HAND_R,
    B_THIGH_L, B_CALF_L, B_FOOT_L,
    B_THIGH_R, B_CALF_R, B_FOOT_R
};

float WrapAngle(float a) {
    while (a > XM_PI) a -= XM_2PI;
    while (a < -XM_PI) a += XM_2PI;
    return a;
}

float ComputeBlink(float t, float seed) {
    float period = 3.8f + 1.4f * std::sin(seed * 2.3f);
    float phase = std::fmod(t + seed * 1.7f, period);
    if (phase < 0.16f) {
        float u = phase / 0.16f;
        return std::sin(u * XM_PI);
    }
    return 0.0f;
}

float Smooth(float x) {
    x = Clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

float MoveTowards(float value, float target, float maxDelta) {
    return value + Clamp(target - value, -maxDelta, maxDelta);
}

Vec3 V3(XMVECTOR v) {
    XMFLOAT3 f{}; XMStoreFloat3(&f, v); return {f.x, f.y, f.z};
}

XMVECTOR XV(const Vec3& v) { return XMVectorSet(v.x, v.y, v.z, 0.0f); }

XMVECTOR Between(const Vec3& a, const Vec3& b) {
    Vec3 aa = Normalize(a), bb = Normalize(b);
    float dot = Clamp(Dot(aa, bb), -1.0f, 1.0f);
    Vec3 axis = Cross(aa, bb);
    if (LengthSq(axis) < 1e-8f) {
        if (dot > 0.0f) return XMQuaternionIdentity();
        axis = std::abs(aa.y) < 0.8f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
        return XMQuaternionRotationAxis(XV(Normalize(Cross(aa, axis))), XM_PI);
    }
    return XMQuaternionRotationAxis(XV(Normalize(axis)), std::atan2(Length(axis), dot));
}

struct LimbPose { XMVECTOR upper, lower; Vec3 joint; };

XMVECTOR FootOrientation(const LimbPose& leg, float pitch, XMMATRIX parent = XMMatrixIdentity()) {
    XMMATRIX upper = XMMatrixRotationQuaternion(leg.upper);
    XMMATRIX lower = XMMatrixRotationQuaternion(leg.lower);
    XMMATRIX global = XMMatrixMultiply(XMMatrixMultiply(lower, upper), parent);
    XMMATRIX desired = XMMatrixRotationX(pitch);
    return XMQuaternionRotationMatrix(XMMatrixMultiply(desired, XMMatrixTranspose(global)));
}

LimbPose SolveLimb(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& target, const Vec3& pole) {
    float l1 = Length(b - a), l2 = Length(c - b);
    Vec3 delta = target - a;
    float d = Clamp(Length(delta), std::abs(l1 - l2) + 0.001f, l1 + l2 - 0.001f);
    Vec3 axis = LengthSq(delta) > 1e-8f ? Normalize(delta) : Normalize(c - a);
    float along = (l1 * l1 - l2 * l2 + d * d) / (2.0f * d);
    float height = std::sqrt(std::max(0.0f, l1 * l1 - along * along));
    Vec3 bend = pole - a;
    bend = bend - axis * Dot(bend, axis);
    if (LengthSq(bend) < 1e-6f) bend = Cross(axis, std::abs(axis.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0});
    Vec3 joint = a + axis * along + Normalize(bend) * height;
    XMVECTOR qUpper = Between(b - a, joint - a);
    XMMATRIX mUpper = XMMatrixRotationQuaternion(qUpper);
    Vec3 movedLower = V3(XMVector3TransformNormal(XV(c - b), mUpper));
    XMVECTOR qLowerGlobal = Between(movedLower, target - joint);
    XMMATRIX mLower = XMMatrixMultiply(XMMatrixRotationQuaternion(qLowerGlobal), XMMatrixTranspose(mUpper));
    return {qUpper, XMQuaternionRotationMatrix(mLower), joint};
}

LimbPose SolveHierarchicalLimb(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& target, const Vec3& pole) {
    LimbPose limb = SolveLimb(a, b, c, target, pole);
    XMMATRIX upper = XMMatrixRotationQuaternion(limb.upper);
    Vec3 movedLower = V3(XMVector3TransformNormal(XV(c - b), upper));
    XMVECTOR correction = Between(movedLower, target - limb.joint);
    // Hierarchical row-vector skinning applies the local rotation before its parent:
    // lower * upper = upper * correction. Express the correction in the parent's frame.
    XMMATRIX lower = XMMatrixMultiply(XMMatrixMultiply(upper, XMMatrixRotationQuaternion(correction)), XMMatrixTranspose(upper));
    limb.lower = XMQuaternionRotationMatrix(lower);
    return limb;
}

constexpr float kWalkStance = 0.60f;

float WalkCadence(float speed) { return 0.82f + 0.34f * speed; }

struct WalkFoot { float z, lift, pitch; };

WalkFoot FootMotion(float phase, float travel) {
    WalkFoot f{};
    if (phase < kWalkStance) {
        float u = phase / kWalkStance;
        f.z = travel * (0.5f - u);
        if (u < 0.18f) f.pitch = Lerp(-0.20f, 0.0f, Smooth(u / 0.18f));
        else if (u > 0.70f) f.pitch = 0.28f * Smooth((u - 0.70f) / 0.30f);
    } else {
        float v = (phase - kWalkStance) / (1.0f - kWalkStance);
        float v2 = v * v, v3 = v2 * v;
        // Both swing endpoints match the backward ground velocity of the stance.
        float d = -travel * (1.0f - kWalkStance) / kWalkStance;
        f.z = (2.0f * v3 - 3.0f * v2 + 1.0f) * (-travel * 0.5f) + (v3 - 2.0f * v2 + v) * d +
              (-2.0f * v3 + 3.0f * v2) * (travel * 0.5f) + (v3 - v2) * d;
        f.lift = 0.095f * std::sin(v * XM_PI) * std::sin(v * XM_PI);
        if (v < 0.65f) f.pitch = Lerp(0.28f, -0.18f, Smooth(v / 0.65f));
        else f.pitch = Lerp(-0.18f, -0.20f, Smooth((v - 0.65f) / 0.35f));
    }
    return f;
}

float FootContactHeight(float pitch) {
    // The baked boot sole lies 0.082 m below the ankle, from heel -0.055 to toe +0.18.
    return 0.082f * std::cos(pitch) + std::max(-0.055f * std::sin(pitch), 0.18f * std::sin(pitch));
}

Vec3 Mix(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }

int PatrolPartner(size_t waypoint) { return waypoint == 1 ? 2 : 4; }

Vec3 PatrolMeeting(size_t waypoint) {
    switch (waypoint) {
    case 3: return {-3.80f, 0.0f, 0.35f};
    case 4: return {9.30f, 0.0f, 0.35f};
    default: return {6.65f, 0.0f, 0.35f};
    }
}

Vec3 SeniorHome() { return {9.25f, 0.0f, -5.35f}; }

std::vector<Vec3> SeniorRoute(const Vec3& from, const Vec3& target) {
    std::vector<Vec3> route;
    const Vec3 officeA{6.0f, 0.0f, -7.15f}, officeB{8.85f, 0.0f, -7.15f};
    const Vec3 corridor{5.95f, 0.0f, 0.35f};
    if (target.z > -1.5f && from.z < -1.5f) {
        if (from.x > 6.35f) route.push_back(officeB);
        if (from.x > 6.25f || from.z < -3.0f) route.push_back(officeA);
        route.push_back(corridor);
    } else if (target.z < -1.5f && from.z > -1.5f) {
        route.push_back(corridor);
        route.push_back(officeA);
        route.push_back(officeB);
    } else if (target.z < -1.5f && from.x < 8.6f) {
        if (from.x < 6.35f) route.push_back(officeA);
        route.push_back(officeB);
    }
    route.push_back(target);
    return route;
}

void FaceOfficer(Officer& off, const Vec3& target, float dt, float rate = 4.2f) {
    Vec3 d = target - off.pos; d.y = 0.0f;
    if (LengthSq(d) < 1e-6f) return;
    float diff = WrapAngle(std::atan2(d.x, d.z) - off.yaw);
    off.yaw = WrapAngle(off.yaw + diff * (1.0f - std::exp(-dt * rate)));
}

void MoveOfficer(Officer& off, const Vec3& target, float dt, float maxSpeed, float stoppingDistance = 0.06f, float acceleration = 1.6f) {
    Vec3 d = target - off.pos; d.y = 0.0f;
    float dist = Length(d);
    if (dist < 0.025f) { off.currentSpeed = 0.0f; return; }
    Vec3 dir = d / dist;
    float desiredYaw = std::atan2(dir.x, dir.z);
    float diff = std::abs(WrapAngle(desiredYaw - off.yaw));
    float turnSlow = diff > 0.75f ? 0.0f : (1.0f - Smooth(diff / 0.75f));
    float desiredSpeed = std::min(maxSpeed * turnSlow, std::sqrt(std::max(0.0f, 2.0f * 2.0f * (dist - stoppingDistance))));
    FaceOfficer(off, target, dt);
    off.currentSpeed = MoveTowards(off.currentSpeed, desiredSpeed, dt * (desiredSpeed > off.currentSpeed ? acceleration : (acceleration > 2.0f ? 3.4f : 2.6f)));
    if (off.currentSpeed < 0.012f) off.currentSpeed = 0.0f;
    if (off.currentSpeed > 0.0f) {
        Vec3 forward{std::sin(off.yaw), 0.0f, std::cos(off.yaw)};
        float step = std::min(off.currentSpeed * dt, std::max(0.0f, dist - 0.015f));
        off.pos += forward * step;
    }
}

void AdvanceWalkPhase(Officer& off, float dt) {
    if (off.currentSpeed == 0.0f) {
        float rest = std::round(off.walkPhase / XM_PI) * XM_PI;
        if (off.swat) off.walkPhase = std::fmod(Lerp(off.walkPhase, rest, Clamp(dt * 8.0f, 0.0f, 1.0f)), XM_2PI);
        else off.walkPhase = std::fmod(rest, XM_2PI);
    } else off.walkPhase = std::fmod(off.walkPhase + dt * XM_2PI * WalkCadence(off.currentSpeed) * Smooth(off.currentSpeed / 0.12f), XM_2PI);
}

void SetRoute(Officer& off, std::vector<Vec3> route) {
    off.missionRoute = std::move(route);
    off.missionRouteIndex = 0;
    off.behavior = OfficerBehavior::Rushing;
    off.contactMoving = false;
    off.contactTalking = false;
    off.talkPartner = -1;
}

bool FollowRoute(Officer& off, float dt, float speed = 3.15f) {
    if (off.missionRouteIndex >= off.missionRoute.size()) return true;
    const Vec3& target = off.missionRoute[off.missionRouteIndex];
    bool last = off.missionRouteIndex + 1 == off.missionRoute.size();
    float dist = mission::HorizontalDistance(off.pos, target);
    if (dist < (last ? 0.10f : 0.17f) && (!last || off.currentSpeed < 0.30f)) {
        off.pos.x = target.x; off.pos.z = target.z;
        ++off.missionRouteIndex;
        if (last) off.currentSpeed = 0.0f;
    } else {
        MoveOfficer(off, target, dt, speed, last ? 0.04f : 0.02f, 4.0f);
    }
    AdvanceWalkPhase(off, dt);
    return off.missionRouteIndex >= off.missionRoute.size();
}

std::vector<Vec3> ToMainOffice(const Vec3& from, const Vec3& target) {
    std::vector<Vec3> route;
    if (from.x < 2.0f && from.z < -1.5f) {
        route.push_back({-7.10f, 0, -3.55f}); route.push_back({-7.10f, 0, -2.20f});
        route.push_back({-1.20f, 0, -2.20f}); route.push_back({0.15f, 0, -2.20f});
        route.push_back({0.15f, 0, -0.25f}); route.push_back({5.95f, 0, -0.25f});
    } else if (from.z > -1.5f) {
        route.push_back({5.95f, 0, -0.25f});
    }
    if (from.x < 2.0f || from.z > -1.5f || from.x < 5.8f) route.push_back({5.95f, 0, -6.35f});
    route.push_back(target);
    return route;
}

std::vector<Vec3> ToComputer(int index, const Vec3& from) {
    if (index == 0) {
        std::vector<Vec3> route = ToMainOffice(from, {6.0f, 0, -6.40f});
        route.push_back({3.0f, 0, -6.40f}); route.push_back({3.0f, 0, -3.08f});
        return route;
    }
    if (index == 1) return {{6.45f, 0, -4.72f}, {6.45f, 0, -4.20f}, {6.65f, 0, -4.20f}, {6.65f, 0, -4.72f}, {7.75f, 0, -4.72f}};
    if (index == 2) return {{6.00f, 0, -6.60f}, {6.00f, 0, -4.75f}, {5.65f, 0, -4.75f}, {4.35f, 0, -4.75f}};
    if (index == 3) return {{6.00f, 0, -6.28f}, {6.00f, 0, -3.98f}, {5.65f, 0, -3.98f}, {4.35f, 0, -3.98f}};
    if (index == 4) return {{8.95f, 0, -4.65f}, {8.95f, 0, -4.02f}, {7.75f, 0, -4.02f}};
    return {};
}

float ComputerYaw(int index) {
    static const float yaw[] = {0.0f, XM_PI - 0.12f, XM_PI + 0.18f, 0.24f, -0.15f};
    return index >= 0 && index < 5 ? yaw[index] : 0.0f;
}

Vec3 SwatSpawn(int index) {
    static const Vec3 positions[] = {
        {5.15f, mission::kBasementY, -7.20f}, {6.55f, mission::kBasementY, -7.70f},
        {7.20f, mission::kBasementY, -6.25f}, {5.65f, mission::kBasementY, -5.55f},
        {4.40f, mission::kBasementY, -6.25f}, {6.65f, mission::kBasementY, -4.85f},
        {10.75f, mission::kBasementY, -7.70f}, {12.15f, mission::kBasementY, -7.40f},
        {11.75f, mission::kBasementY, -5.85f}, {13.35f, mission::kBasementY, -6.75f},
        {11.25f, mission::kBasementY, -5.05f}, {13.30f, mission::kBasementY, -4.05f}
    };
    return positions[std::clamp(index, 0, mission::kSwatCount - 1)];
}

float SwatYaw(int index) {
    static const float angles[] = {0.65f, -0.35f, 0.45f, 1.05f, -0.45f, 0.65f,
                                   -0.55f, -0.80f, -0.75f, -1.00f, -0.80f, -1.20f};
    return angles[std::clamp(index, 0, mission::kSwatCount - 1)];
}

Vec3 SwatSeat(int index) {
    bool left = index < mission::kSwatCount / 2;
    int seat = index % (mission::kSwatCount / 2);
    return {left ? 8.15f : 9.85f, mission::kTruckFloorY, -3.0f + seat * 0.60f};
}

} // namespace

void OfficerSystem::Init() {
    m_officers.clear();
    m_swat.clear();
    m_driver = {};
    m_driver.assetIdx = 3;
    m_driver.behavior = OfficerBehavior::SeatedTyping;
    m_driver.pos = mission::kTruckDriver;
    m_driver.yaw = 0.0f;
    m_driver.seed = 73.4f;
    m_driver.swat = true;
    m_driver.driver = true;
    m_driver.swatIndex = 12;
    m_driver.activity = SwatActivity::Ready;
    m_guideState = GuideState::Patrol;
    m_briefing = false;
    m_notified = false;
    m_guideEnterRequested = false;
    m_boarding = false;
    m_boardTime = 0.0f;

    // 0: Reception Officer (seated behind Reception Desk #1 facing monitor at Z=-4.35)
    {
        Officer o{};
        o.assetIdx = 0;
        o.behavior = OfficerBehavior::SeatedTyping;
        o.pos = {-5.85f, 0.0f, -3.55f};
        o.yaw = XM_PI + 0.12f;
        o.seed = 1.3f;
        m_officers.push_back(o);
    }

    // 1: Main Office Seated Officer (Desk #2 at X=7.75, Z=-4.72 facing monitor at Z=-5.55)
    {
        Officer o{};
        o.assetIdx = 1;
        o.behavior = OfficerBehavior::SeatedTyping;
        o.pos = {7.75f, 0.0f, -4.72f};
        o.yaw = XM_PI - 0.12f;
        o.seed = 4.7f;
        m_officers.push_back(o);
    }

    // 2: Main Office Conversing Officer A (holding clipboard)
    {
        Officer o{};
        o.assetIdx = 2;
        o.behavior = OfficerBehavior::StandingTalking;
        o.pos = {6.85f, 0.0f, -6.58f};
        o.yaw = 1.28f;
        o.seed = 7.9f;
        o.hasClipboard = true;
        o.talkPartner = 3;
        m_officers.push_back(o);
    }

    // 3: Main Office Conversing Officer B
    {
        Officer o{};
        o.assetIdx = 3;
        o.behavior = OfficerBehavior::StandingTalking;
        o.pos = {7.82f, 0.0f, -6.28f};
        o.yaw = -1.86f;
        o.seed = 11.4f;
        o.talkPartner = 2;
        m_officers.push_back(o);
    }

    // 4: Senior Sergeant Reviewing Paperwork near Filing Cabinets
    {
        Officer o{};
        o.assetIdx = 4;
        o.behavior = OfficerBehavior::StandingReviewing;
        o.pos = {9.25f, 0.0f, -5.35f};
        o.yaw = XM_PIDIV2;
        o.seed = 15.2f;
        o.hasClipboard = true;
        o.contactTarget = SeniorHome();
        m_officers.push_back(o);
    }

    // 5: Patrolling Officer (Female officer w/ patrol cap walking Corridor <-> Main Office)
    {
        Officer o{};
        o.assetIdx = 5;
        o.behavior = OfficerBehavior::PatrollingWalk;
        o.pos = {1.80f, 0.0f, -0.25f};
        o.yaw = XM_PIDIV2;
        o.seed = 21.6f;
        o.waypoints = {
            { 5.95f, 0.0f, -0.25f},
            { 5.95f, 0.0f, -6.55f},
            { 5.95f, 0.0f, -0.25f},
            {-4.60f, 0.0f, -0.25f},
            { 8.60f, 0.0f, -0.25f},
        };
        o.wpIndex = 0;
        m_officers.push_back(o);
    }
}

void OfficerSystem::PrepareBriefing() {
    if (m_briefing || m_notified || m_officers.size() < 6) return;
    m_briefing = true;
    m_guideState = GuideState::Briefing;
    SetRoute(m_officers[0], ToMainOffice(m_officers[0].pos, {6.20f, 0, -6.65f}));
    std::vector<Vec3> guideRoute = ToMainOffice(m_officers[5].pos, {6.0f, 0, -7.10f});
    guideRoute.push_back({8.15f, 0, -7.10f}); guideRoute.push_back({8.15f, 0, -6.90f});
    SetRoute(m_officers[5], std::move(guideRoute));
    if (mission::HorizontalDistance(m_officers[4].pos, SeniorHome()) > 0.30f) {
        SetRoute(m_officers[4], SeniorRoute(m_officers[4].pos, SeniorHome()));
    }
}

bool OfficerSystem::BriefingReady() const {
    if (m_officers.size() < 6) return false;
    const auto& reception = m_officers[0]; const auto& guide = m_officers[5]; const auto& senior = m_officers[4];
    return m_briefing && mission::HorizontalDistance(reception.pos, {6.20f, 0, -6.65f}) < 0.65f &&
           mission::HorizontalDistance(guide.pos, {8.15f, 0, -6.90f}) < 0.65f &&
           mission::HorizontalDistance(senior.pos, SeniorHome()) < 0.75f;
}

void OfficerSystem::Notify() {
    if (m_notified || m_officers.size() < 6) return;
    m_briefing = true;
    m_notified = true;
    for (int i = 0; i < 5; ++i) {
        Officer& off = m_officers[i];
        off.hasClipboard = false;
        SetRoute(off, ToComputer(i, off.pos));
        static const float delay[] = {0.0f, 0.10f, 0.20f, 0.65f, 0.35f};
        off.missionDelay = delay[i];
    }
    Officer& guide = m_officers[5];
    std::vector<Vec3> route;
    if (guide.pos.x < 2.0f || guide.pos.z > -1.5f) route = ToMainOffice(guide.pos, {6.0f, 0, -6.95f});
    else if (guide.pos.x < 7.8f) route.push_back({6.0f, 0, -7.10f});
    route.push_back({8.90f, 0, -7.0f}); route.push_back(mission::kElevatorLobby);
    SetRoute(guide, std::move(route));
    m_guideState = GuideState::Lobby;
    m_guideEnterRequested = false;
}

bool OfficerSystem::RushedToComputers() const {
    if (!m_notified || m_officers.size() < 6) return false;
    for (int i = 0; i < 5; ++i) if (m_officers[i].behavior != OfficerBehavior::SeatedTyping) return false;
    return true;
}

bool OfficerSystem::GuideAtLobby() const {
    return m_officers.size() >= 6 && m_guideState == GuideState::Lobby &&
           mission::HorizontalDistance(m_officers[5].pos, mission::kElevatorLobby) < 0.35f;
}

void OfficerSystem::GuideEnterElevator() {
    if (m_guideState == GuideState::Lobby) m_guideEnterRequested = true;
}

bool OfficerSystem::GuideReady() const {
    return m_officers.size() >= 6 && m_guideState == GuideState::Inside &&
           mission::HorizontalDistance(m_officers[5].pos, mission::kElevatorGuide) < 0.15f;
}

void OfficerSystem::SetElevatorHeight(float y) {
    if (m_officers.size() < 6 || m_guideState != GuideState::Inside) return;
    m_officers[5].pos.y = y;
    m_officers[5].yaw = -1.05f;
}

void OfficerSystem::GuideExitElevator() {
    if (m_officers.size() < 6 || m_guideState != GuideState::Inside) return;
    m_guideState = GuideState::Exiting;
    SetRoute(m_officers[5], {{9.0f, mission::kBasementY, -8.12f}, mission::kBasementGuide});
}

void OfficerSystem::SpawnSwat() {
    if (!m_swat.empty()) return;
    static const int assets[] = {1, 3, 4, 0, 2};
    for (int i = 0; i < mission::kSwatCount; ++i) {
        Officer off{};
        off.assetIdx = assets[i % 5];
        off.behavior = OfficerBehavior::StandingReady;
        off.pos = SwatSpawn(i);
        off.yaw = SwatYaw(i);
        off.seed = 30.0f + i * 2.7f;
        off.swat = true;
        off.swatIndex = i;
        off.activity = static_cast<SwatActivity>(i);
        m_swat.push_back(off);
    }
}

void OfficerSystem::BoardSwat() {
    if (m_boarding) return;
    SpawnSwat();
    m_boarding = true;
    m_boardTime = 0.0f;
    for (int i = 0; i < static_cast<int>(m_swat.size()); ++i) {
        Officer& off = m_swat[i];
        bool left = i < mission::kSwatCount / 2;
        float aisle = left ? 7.95f : 10.05f;
        Vec3 seat = SwatSeat(i);
        SetRoute(off, {{aisle, mission::kBasementY, off.pos.z}, {aisle, mission::kBasementY, -5.05f},
                       {9.0f, mission::kBasementY, -4.65f}, {9.0f, mission::kBasementY, -3.15f},
                       {9.0f, mission::kBasementY, seat.z}, seat});
        off.missionDelay = (i % (mission::kSwatCount / 2)) * 0.62f + (left ? 0.0f : 0.30f);
        off.behavior = OfficerBehavior::StandingReady;
    }
}

int OfficerSystem::SwatBoardedCount() const {
    int count = 0;
    for (const auto& off : m_swat) if (off.boarded) ++count;
    return count;
}

void OfficerSystem::TranslateSwat(float delta) {
    for (auto& off : m_swat) if (off.boarded) off.pos.z += delta;
    m_driver.pos.z += delta;
}

void OfficerSystem::SetTransportTravel(float travel, float speed) {
    m_driver.pos.z = mission::kTruckDriver.z + travel;
    m_driver.currentSpeed = speed;
}

void OfficerSystem::UpdateMissionOfficers(float dt, const Vec3& playerPos) {
    if (m_officers.size() < 6) return;
    if (m_briefing && !m_notified) {
        for (int index : {0, 4, 5}) {
            Officer& off = m_officers[index];
            if (off.behavior == OfficerBehavior::Rushing && FollowRoute(off, dt, 2.7f)) off.behavior = OfficerBehavior::StandingReady;
        }
    }
    if (m_notified) {
        for (int i = 0; i < 5; ++i) {
            Officer& off = m_officers[i];
            if (off.behavior != OfficerBehavior::Rushing) continue;
            if (off.missionDelay > 0.0f) { off.missionDelay = std::max(0.0f, off.missionDelay - dt); continue; }
            if (FollowRoute(off, dt)) {
                off.behavior = OfficerBehavior::SeatedTyping;
                off.yaw = ComputerYaw(i);
            }
        }
        Officer& guide = m_officers[5];
        if (m_guideState == GuideState::Lobby) {
            if (guide.behavior == OfficerBehavior::Rushing && FollowRoute(guide, dt, 3.5f)) guide.behavior = OfficerBehavior::StandingReady;
            if (GuideAtLobby()) {
                FaceOfficer(guide, playerPos, dt);
                if (m_guideEnterRequested) {
                    m_guideState = GuideState::Entering;
                    SetRoute(guide, {mission::kElevatorGuide});
                }
            }
        } else if (m_guideState == GuideState::Entering) {
            if (FollowRoute(guide, dt, 2.3f)) { m_guideState = GuideState::Inside; guide.behavior = OfficerBehavior::StandingReady; guide.yaw = -1.05f; }
        } else if (m_guideState == GuideState::Exiting) {
            if (FollowRoute(guide, dt, 2.4f)) { m_guideState = GuideState::Released; guide.behavior = OfficerBehavior::StandingReady; guide.yaw = 0.0f; }
        }
    }
    if (m_boarding) {
        m_boardTime += dt;
        for (int i = 0; i < static_cast<int>(m_swat.size()); ++i) {
            Officer& off = m_swat[i];
            if (off.boarded || m_boardTime < off.missionDelay) continue;
            if (off.behavior == OfficerBehavior::StandingReady) off.behavior = OfficerBehavior::Rushing;
            if (FollowRoute(off, dt, 2.65f)) {
                off.boarded = true;
                off.behavior = OfficerBehavior::SeatedTyping;
                off.yaw = i < mission::kSwatCount / 2 ? XM_PIDIV2 : -XM_PIDIV2;
            }
            off.pos.y = mission::TransportFloorHeight(off.pos);
        }
    }
}

void OfficerSystem::Update(float dt, float timeSec, const Vec3& playerPos, const SkinnedCharacterLibrary& chars) {
    m_skinnedCmds.clear();
    m_propObjects.clear();
    m_colliders.clear();

    if (!m_briefing && !m_notified && m_officers.size() >= 6) {
        Officer& patrol = m_officers[5];
        Officer& senior = m_officers[4];
        Officer& officeContact = m_officers[2];
        int partner = PatrolPartner(patrol.wpIndex);
        Vec3 seniorTarget = partner == 4 ? PatrolMeeting(patrol.wpIndex) : SeniorHome();
        if (LengthSq(senior.contactTarget - seniorTarget) > 0.01f) {
            senior.contactTarget = seniorTarget;
            senior.contactRoute = SeniorRoute(senior.pos, seniorTarget);
            senior.contactRouteIndex = 0;
        }
        if (senior.contactRoute.empty() && LengthSq(senior.pos - seniorTarget) > 0.08f) {
            senior.contactRoute = SeniorRoute(senior.pos, seniorTarget);
            senior.contactRouteIndex = 0;
        }

        senior.contactTalking = false;
        senior.contactMoving = false;
        if (senior.contactRouteIndex < senior.contactRoute.size()) {
            Vec3 target = senior.contactRoute[senior.contactRouteIndex];
            Vec3 d = target - senior.pos; d.y = 0.0f;
            if (Length(d) < 0.10f && senior.currentSpeed < 0.20f) {
                senior.pos = target;
                ++senior.contactRouteIndex;
            } else {
                MoveOfficer(senior, target, dt, 1.75f);
                senior.contactMoving = true;
            }
        } else {
            senior.currentSpeed = MoveTowards(senior.currentSpeed, 0.0f, dt * 2.6f);
            if (senior.currentSpeed < 0.012f) senior.currentSpeed = 0.0f;
            if (partner == 4 && patrol.patrolState != PatrolState::Walking) {
                FaceOfficer(senior, patrol.pos, dt);
                if (patrol.patrolState == PatrolState::Talking) senior.contactTalking = true;
            } else if (LengthSq(senior.pos - SeniorHome()) < 0.20f) {
                float diff = WrapAngle(XM_PIDIV2 - senior.yaw);
                senior.yaw = WrapAngle(senior.yaw + diff * (1.0f - std::exp(-dt * 4.0f)));
            }
        }
        AdvanceWalkPhase(senior, dt);

        if (partner == 2 && patrol.patrolState != PatrolState::Walking) {
            officeContact.talkPartner = 5;
            FaceOfficer(officeContact, patrol.pos, dt);
        } else {
            officeContact.talkPartner = 3;
            float diff = WrapAngle(1.28f - officeContact.yaw);
            officeContact.yaw = WrapAngle(officeContact.yaw + diff * (1.0f - std::exp(-dt * 4.0f)));
        }

        if (!patrol.waypoints.empty()) {
            Vec3 target = patrol.waypoints[patrol.wpIndex];
            Vec3 d = target - patrol.pos; d.y = 0.0f;
            float dist = Length(d);
            Vec3 toPlayer = playerPos - patrol.pos; toPlayer.y = 0.0f;
            float pDist = Length(toPlayer);
            Vec3 dir = dist > 1e-4f ? d / dist : Vec3{0, 0, 1};
            bool blockedByPlayer = pDist < 0.95f && Dot(toPlayer, dir) > 0.25f;
            if (patrol.patrolState == PatrolState::Walking) {
                if (dist < 0.10f && patrol.currentSpeed < 0.18f) {
                    patrol.pos = target;
                    patrol.currentSpeed = 0.0f;
                    patrol.patrolState = PatrolState::WaitingForOfficer;
                    patrol.conversationTimer = 0.0f;
                } else if (blockedByPlayer) {
                    FaceOfficer(patrol, playerPos, dt);
                    patrol.currentSpeed = MoveTowards(patrol.currentSpeed, 0.0f, dt * 2.2f);
                } else {
                    MoveOfficer(patrol, target, dt, 1.25f);
                }
            } else {
                const Officer& contact = m_officers[partner];
                FaceOfficer(patrol, contact.pos, dt);
                patrol.currentSpeed = MoveTowards(patrol.currentSpeed, 0.0f, dt * 2.6f);
                if (patrol.currentSpeed < 0.012f) patrol.currentSpeed = 0.0f;
                float separation = Length(contact.pos - patrol.pos);
                if (patrol.patrolState == PatrolState::WaitingForOfficer && separation < 1.25f &&
                    (partner != 4 || senior.contactRouteIndex >= senior.contactRoute.size())) {
                    patrol.patrolState = PatrolState::Talking;
                    patrol.conversationTimer = 0.0f;
                } else if (patrol.patrolState == PatrolState::Talking) {
                    patrol.conversationTimer += dt;
                    if (patrol.conversationTimer >= 4.8f) {
                        ++patrol.conversations;
                        patrol.wpIndex = (patrol.wpIndex + 1) % patrol.waypoints.size();
                        patrol.patrolState = PatrolState::Walking;
                        patrol.conversationTimer = 0.0f;
                    }
                }
            }
            patrol.talkPartner = patrol.patrolState == PatrolState::Walking ? -1 : partner;
            AdvanceWalkPhase(patrol, dt);
        }
    }

    UpdateMissionOfficers(dt, playerPos);
    for (const auto& off : m_officers) {
        EvaluateOfficer(off, timeSec, playerPos, chars);
        if (off.behavior != OfficerBehavior::SeatedTyping && !(off.assetIdx == 5 && m_guideState == GuideState::Inside)) {
            m_colliders.push_back(AABB::FromCenterSize({off.pos.x, off.pos.y + 0.88f, off.pos.z}, {0.56f, 1.76f, 0.56f}));
        }
    }
    for (const auto& off : m_swat) {
        EvaluateOfficer(off, timeSec, playerPos, chars);
        if (!m_boarding && off.behavior != OfficerBehavior::SeatedTyping) {
            m_colliders.push_back(AABB::FromCenterSize({off.pos.x, off.pos.y + 0.88f, off.pos.z}, {0.56f, 1.76f, 0.56f}));
        }
    }
    if (m_driver.driver && !m_swat.empty()) EvaluateOfficer(m_driver, timeSec, playerPos, chars);
}

void OfficerSystem::EvaluateOfficer(const Officer& off, float timeSec, const Vec3& playerPos, const SkinnedCharacterLibrary& chars) {
    if (off.assetIdx < 0 || off.assetIdx >= chars.Count()) return;

    const auto& asset = chars.Officer(off.assetIdx);
    const auto& parents = chars.BoneParents();
    float t = timeSec + off.seed * 3.17f;
    float breath = std::sin(t * (1.30f + 0.10f * std::sin(off.seed)));

    std::array<Vec3, kCharBones> rot{};
    std::array<Vec3, kCharBones> posOff{};
    std::array<XMVECTOR, kCharBones> ik{};
    std::array<bool, kCharBones> useIK{};
    for (auto& q : ik) q = XMQuaternionIdentity();
    if (off.assetIdx == 5) posOff[B_ROOT].y = 0.010f;

    // The source A-pose is removed in the asset bake. Keep the upper arms close to the torso at rest.
    rot[B_UARM_L].z = -0.070f;
    rot[B_UARM_R].z = +0.070f;
    rot[B_FARM_L].x = -0.075f;
    rot[B_FARM_R].x = -0.075f;
    rot[B_HAND_L].z = -0.025f;
    rot[B_HAND_R].z = +0.025f;

    // Subtle natural eye gaze & blink
    float blink = ComputeBlink(timeSec, off.seed);
    float brow = 0.0f;
    float mouth = 0.0f;
    float eyeYaw = std::sin(t * 0.72f) * 0.05f;
    float eyePitch = std::sin(t * 0.53f) * 0.03f;

    // Notice if player is standing right in front of an idle officer -> subtle glance
    Vec3 toP = playerPos - off.pos;
    float pDist = std::sqrt(toP.x * toP.x + toP.z * toP.z);
    float pAngleDiff = WrapAngle(std::atan2(toP.x, toP.z) - off.yaw);
    bool isTalking = off.behavior == OfficerBehavior::StandingTalking || off.contactTalking ||
                     (off.behavior == OfficerBehavior::PatrollingWalk && off.patrolState == PatrolState::Talking);
    bool isWalking = off.behavior == OfficerBehavior::PatrollingWalk || off.behavior == OfficerBehavior::Rushing || off.contactMoving;

    if (off.behavior == OfficerBehavior::SeatedTyping) {
        const auto& j = asset.restJoints;
        posOff[B_ROOT].y = (off.driver ? 0.28f : (off.swat ? 0.18f : 0.50f)) - j[B_PELVIS].y;
        posOff[B_ROOT].z = 0.01f;
        rot[B_SPINE01].x = 0.035f;
        rot[B_SPINE02].x = 0.045f + breath * 0.009f;

        // IK keeps the pelvis on the cushion, knees under the desk and both soles on the floor.
        for (int side = 0; side < 2; ++side) {
            int hip = side ? B_THIGH_R : B_THIGH_L;
            int knee = side ? B_CALF_R : B_CALF_L;
            int foot = side ? B_FOOT_R : B_FOOT_L;
            float sign = side ? -1.0f : 1.0f;
            Vec3 target{sign * 0.14f, j[foot].y - posOff[B_ROOT].y, 0.42f};
            Vec3 pole{sign * 0.15f, j[hip].y - 0.04f, 0.62f};
            LimbPose leg = SolveLimb(j[hip], j[knee], j[foot], target, pole);
            ik[hip] = leg.upper; ik[knee] = leg.lower; useIK[hip] = useIK[knee] = true;
            ik[foot] = FootOrientation(leg, -0.08f); useIK[foot] = true;
        }

        float typeCycle = std::sin(t * 0.42f) + 0.35f * std::sin(t * 0.17f);
        float typing = off.swat ? 0.0f : Smooth((typeCycle + 0.30f) / 0.60f);
        for (int side = 0; side < 2; ++side) {
            int shoulder = side ? B_UARM_R : B_UARM_L;
            int elbow = side ? B_FARM_R : B_FARM_L;
            int hand = side ? B_HAND_R : B_HAND_L;
            float sign = side ? -1.0f : 1.0f;
            float tap = std::sin(t * (side ? 9.7f : 8.8f) + side * 1.4f) * 0.012f * typing;
            Vec3 target{sign * 0.13f, (off.swat ? 0.56f : 0.785f) - posOff[B_ROOT].y + tap, 0.43f - 0.035f * (1.0f - typing)};
            Vec3 pole{sign * 0.32f, j[shoulder].y - 0.26f, 0.04f};
            LimbPose arm = SolveLimb(j[shoulder], j[elbow], j[hand], target, pole);
            ik[shoulder] = arm.upper; ik[elbow] = arm.lower; useIK[shoulder] = useIK[elbow] = true;
        }

        float glance = std::pow(std::max(0.0f, std::sin(t * 0.29f)), 5.0f);
        rot[B_NECK] = {0.045f, glance * 0.13f * std::sin(off.seed), 0.0f};
        rot[B_HEAD] = {0.055f + 0.025f * std::sin(t * 0.7f), glance * 0.15f * std::sin(off.seed), 0.0f};
        eyePitch = 0.045f;
        brow = 0.10f * std::max(0.0f, std::sin(t * 0.5f));
    } else if (isTalking) {
        float shift = std::sin(t * 0.52f);
        rot[B_PELVIS].z = shift * 0.025f;
        rot[B_SPINE01].z = -shift * 0.02f;
        rot[B_SPINE02].x = 0.02f + breath * 0.015f;
        rot[B_SPINE02].y = std::sin(t * 0.38f) * 0.05f;

        float speakTurn = std::sin(timeSec * 0.40f + (off.seed > 9.0f ? XM_PI : 0.0f));
        if (off.assetIdx == 5 || off.talkPartner == 5 || off.contactTalking) {
            speakTurn = std::sin(timeSec * 1.05f + (off.assetIdx == 5 ? 0.0f : XM_PI));
        }
        float speaking = Smooth((speakTurn + 0.28f) / 0.56f);
        float nod = std::pow(std::max(0.0f, std::sin(t * 1.4f)), 4.0f);
        rot[B_HEAD] = {Lerp(0.025f + nod * 0.075f, std::sin(t * 1.7f) * 0.035f, speaking),
                       std::sin(t * 0.65f) * 0.065f, std::sin(t * 0.55f) * 0.025f};
        brow = 0.20f * speaking * std::max(0.0f, std::sin(t * 1.4f));
        mouth = speaking * (0.18f + 0.20f * std::sin(t * 6.9f));
        rot[B_JAW].x = speaking * 0.025f * std::max(0.0f, std::sin(t * 6.9f));

        if (off.hasClipboard) {
            const auto& j = asset.restJoints;
            LimbPose arm = SolveLimb(j[B_UARM_L], j[B_FARM_L], j[B_HAND_L],
                                     {0.18f, 1.08f, 0.27f}, {0.33f, 1.10f, 0.05f});
            ik[B_UARM_L] = arm.upper; ik[B_FARM_L] = arm.lower; useIK[B_UARM_L] = useIK[B_FARM_L] = true;
            rot[B_UARM_R] = {-0.065f * speaking + std::sin(t * 2.1f) * 0.025f * speaking, 0.025f, 0.075f};
            rot[B_FARM_R].x = -0.09f - 0.13f * speaking * (0.5f + 0.5f * std::cos(t * 2.8f));
        } else {
            rot[B_UARM_L] = {-0.065f * speaking + std::sin(t * 2.1f) * 0.025f * speaking, -0.025f, -0.075f};
            rot[B_UARM_R] = {-0.055f * speaking + std::cos(t * 2.0f) * 0.025f * speaking, 0.025f, 0.075f};
            rot[B_FARM_L].x = -0.08f - 0.13f * speaking * (0.5f + 0.5f * std::cos(t * 2.8f));
            rot[B_FARM_R].x = -0.08f - 0.13f * speaking * (0.5f + 0.5f * std::sin(t * 2.7f));
        }
    } else if (off.behavior == OfficerBehavior::StandingReviewing && !isWalking) {
        const auto& j = asset.restJoints;
        rot[B_SPINE02].x = 0.04f + breath * 0.009f;
        LimbPose left = SolveLimb(j[B_UARM_L], j[B_FARM_L], j[B_HAND_L], {0.18f, 1.05f, 0.28f}, {0.34f, 1.08f, 0.02f});
        ik[B_UARM_L] = left.upper; ik[B_FARM_L] = left.lower; useIK[B_UARM_L] = useIK[B_FARM_L] = true;
        float pageFlip = std::pow(std::max(0.0f, std::sin(t * 0.62f)), 5.0f);
        LimbPose right = SolveLimb(j[B_UARM_R], j[B_FARM_R], j[B_HAND_R], {-0.10f, 1.08f + pageFlip * 0.045f, 0.30f}, {-0.32f, 1.08f, 0.04f});
        ik[B_UARM_R] = right.upper; ik[B_FARM_R] = right.lower; useIK[B_UARM_R] = useIK[B_FARM_R] = true;
        float lookUp = std::pow(std::max(0.0f, std::sin(t * 0.26f)), 6.0f);
        rot[B_NECK].x = Lerp(0.07f, 0.0f, lookUp);
        rot[B_HEAD].x = Lerp(0.16f, -0.02f, lookUp);
        rot[B_HEAD].y = Lerp(0.035f, -0.20f, lookUp);
        eyePitch = Lerp(0.075f, 0.0f, lookUp);
    } else if (isWalking) {
        float speed = off.currentSpeed;
        float strength = Smooth(speed / 0.45f);
        float legBlend = Smooth(speed / 0.12f);
        float rush = off.behavior == OfficerBehavior::Rushing ? Smooth((speed - 1.30f) / 1.50f) : 0.0f;
        float p = off.walkPhase;
        float s = std::sin(p), c = std::cos(p);
        const auto& j = asset.restJoints;
        posOff[B_ROOT].x = 0.008f * s * strength;
        posOff[B_ROOT].y = 0.010f - 0.040f * (0.5f + 0.5f * std::cos(2.0f * p - 0.20f * XM_PI)) * strength;
        rot[B_PELVIS].x = 0.010f * std::cos(2.0f * p) * strength;
        rot[B_PELVIS].y = -c * 0.055f * strength;
        rot[B_PELVIS].z = s * 0.025f * strength;
        rot[B_SPINE01].y = c * 0.018f * strength;
        rot[B_SPINE01].x = (0.025f + 0.045f * rush) * strength;
        rot[B_SPINE02].y = c * 0.035f * strength;
        rot[B_SPINE02].z = -s * 0.014f * strength;
        rot[B_SPINE02].x = (0.025f + 0.045f * rush) * strength + breath * 0.008f;

        XMMATRIX pelvis = XMMatrixRotationRollPitchYaw(rot[B_PELVIS].x, rot[B_PELVIS].y, rot[B_PELVIS].z);
        XMMATRIX inversePelvis = XMMatrixTranspose(pelvis);
        // The stance moves backward at exactly the character's speed (away from the start/stop blend).
        float travel = speed * kWalkStance / WalkCadence(speed);
        for (int side = 0; side < 2; ++side) {
            int hip = side ? B_THIGH_R : B_THIGH_L;
            int knee = side ? B_CALF_R : B_CALF_L;
            int foot = side ? B_FOOT_R : B_FOOT_L;
            float phase = std::fmod(p + (side ? XM_PI : 0.0f) + XM_2PI, XM_2PI) / XM_2PI;
            WalkFoot motion = FootMotion(phase, travel);
            float pitch = motion.pitch * strength;
            float floorHeight = Lerp(j[foot].y + 0.010f, FootContactHeight(pitch), strength);
            Vec3 target{j[foot].x, floorHeight + motion.lift * strength, j[foot].z + motion.z};
            Vec3 targetLocal = V3(XMVector3TransformNormal(XV(target - j[B_PELVIS] - posOff[B_ROOT]), inversePelvis));
            Vec3 hipLocal = j[hip] - j[B_PELVIS], kneeLocal = j[knee] - j[B_PELVIS], footLocal = j[foot] - j[B_PELVIS];
            Vec3 pole = kneeLocal + Vec3{0.0f, 0.02f, 0.42f};
            LimbPose leg = SolveHierarchicalLimb(hipLocal, kneeLocal, footLocal, targetLocal, pole);
            ik[hip] = XMQuaternionSlerp(XMQuaternionIdentity(), leg.upper, legBlend);
            ik[knee] = XMQuaternionSlerp(XMQuaternionIdentity(), leg.lower, legBlend); useIK[hip] = useIK[knee] = true;
            ik[foot] = XMQuaternionSlerp(XMQuaternionIdentity(), FootOrientation(leg, pitch, pelvis), legBlend); useIK[foot] = true;
        }

        // Short, opposing swings stay beside the thighs; hands follow with almost no lateral flare.
        float arm = c + s * 0.10f;
        for (int side = 0; side < 2; ++side) {
            int shoulder = side ? B_UARM_R : B_UARM_L;
            int elbow = side ? B_FARM_R : B_FARM_L;
            int hand = side ? B_HAND_R : B_HAND_L;
            float sign = side ? -1.0f : 1.0f;
            float swing = arm * sign * (0.26f + 0.08f * rush);
            float forward = 0.5f - 0.5f * Clamp(arm * sign / 1.01f, -1.0f, 1.0f);
            rot[shoulder] = {swing * strength, 0.0f, -sign * (0.070f + 0.010f * strength)};
            rot[elbow].x = -0.075f - (0.075f + 0.075f * forward) * strength;
            rot[elbow].y = sign * 0.018f * strength;
            rot[hand].x = -0.035f * strength - swing * 0.055f * strength;
            rot[hand].y = sign * s * 0.018f * strength;
            rot[hand].z = -sign * (0.025f + 0.010f * strength);
        }
        rot[B_HEAD].x = 0.008f * std::sin(2.0f * p) * strength;
        rot[B_HEAD].y = std::sin(t * 0.45f) * 0.08f - c * 0.025f * strength;
    }

    if (off.swat) {
        const auto& j = asset.restJoints;
        float idle = !off.driver && !off.boarded && (off.behavior == OfficerBehavior::StandingReady ||
                     (off.behavior == OfficerBehavior::Rushing && off.currentSpeed < 0.15f)) ? 1.0f : 0.0f;
        float walk = Smooth(off.currentSpeed / 0.75f);
        float pulse = std::sin(t * 0.74f), pulse2 = std::sin(t * 1.15f + 0.8f);
        Vec3 left{0.13f, j[B_SPINE02].y - 0.10f, 0.32f}, right{-0.10f, j[B_SPINE02].y - 0.12f, 0.32f};
        float headYaw = std::sin(t * 0.42f) * 0.09f, headPitch = 0.025f;
        if (idle) {
            rot[B_PELVIS].z = pulse * 0.012f;
            rot[B_SPINE02].x = 0.025f + breath * 0.010f;
            rot[B_SPINE02].y = pulse * 0.025f;
            switch (off.activity) {
            case SwatActivity::Radio:
                right = {-0.13f, j[B_HEAD].y - 0.08f + pulse2 * 0.012f, 0.19f}; headYaw = -0.18f; headPitch = 0.06f; break;
            case SwatActivity::RifleCheck:
                left = {0.17f, j[B_SPINE02].y - 0.04f, 0.34f}; right = {-0.09f + pulse * 0.025f, j[B_SPINE02].y + 0.03f, 0.31f}; headPitch = 0.19f; break;
            case SwatActivity::VestAdjust:
                left = {0.18f, j[B_SPINE02].y + 0.08f, 0.23f}; right = {-0.15f, j[B_SPINE02].y + 0.01f + pulse * 0.025f, 0.25f}; headPitch = 0.13f; break;
            case SwatActivity::MagazineCheck:
                left = {0.16f, j[B_SPINE02].y - 0.08f, 0.30f}; right = {-0.10f, j[B_SPINE02].y - 0.08f + pulse * 0.045f, 0.34f}; headPitch = 0.15f; break;
            case SwatActivity::Scan:
                headYaw = std::sin(t * 0.38f) * 0.34f; headPitch = -0.025f; break;
            case SwatActivity::Ready:
                headYaw = std::sin(t * 0.30f) * 0.12f; break;
            case SwatActivity::Tablet:
                left = {0.18f, j[B_SPINE02].y + 0.01f, 0.33f}; right = {-0.04f + pulse2 * 0.025f, j[B_SPINE02].y + 0.02f + pulse2 * 0.012f, 0.37f}; headPitch = 0.22f; break;
            case SwatActivity::Gloves:
                left = {0.10f, j[B_SPINE02].y - 0.04f, 0.31f}; right = {-0.07f, j[B_SPINE02].y - 0.03f + pulse * 0.035f, 0.36f}; headPitch = 0.17f; break;
            case SwatActivity::Equipment:
                right = {-0.18f, j[B_SPINE02].y + 0.15f + pulse * 0.015f, 0.19f}; headYaw = -0.20f; headPitch = 0.08f; break;
            case SwatActivity::Partner:
                right = {-0.13f, j[B_SPINE02].y + 0.10f + pulse * 0.035f, 0.29f}; headYaw = -0.28f + pulse * 0.08f; break;
            case SwatActivity::Guard:
                headYaw = std::sin(t * 0.30f) * 0.28f; headPitch = -0.02f; break;
            case SwatActivity::Stance:
                right = {-0.12f, j[B_SPINE02].y - 0.05f, 0.30f + pulse * 0.025f}; headYaw = 0.15f; headPitch = 0.10f; break;
            }
        }
        if (off.driver) {
            float steering = std::sin(t * 0.42f) * (0.025f + std::min(off.currentSpeed, 6.0f) * 0.008f);
            left = {0.17f + steering, 0.58f, 0.40f};
            right = {-0.17f + steering, 0.58f, 0.40f};
            headYaw = std::sin(t * 0.30f) * 0.07f; headPitch = 0.035f;
        } else if (off.behavior == OfficerBehavior::SeatedTyping) {
            left = {0.13f, 0.68f - posOff[B_ROOT].y, 0.32f};
            right = {-0.10f, 0.68f - posOff[B_ROOT].y, 0.32f};
            headYaw = std::sin(t * 0.28f) * 0.08f; headPitch = 0.05f;
        } else if (walk > 0.001f) {
            Vec3 lowL{0.13f, j[B_SPINE02].y - 0.10f, 0.32f}, lowR{-0.10f, j[B_SPINE02].y - 0.12f, 0.32f};
            left = Mix(left, lowL, walk); right = Mix(right, lowR, walk);
            left.z += std::sin(off.walkPhase) * 0.018f * walk;
            right.z -= std::sin(off.walkPhase) * 0.018f * walk;
            headYaw *= 1.0f - walk; headPitch = Lerp(headPitch, 0.025f, walk);
        }
        for (int side = 0; side < 2; ++side) {
            int shoulder = side ? B_UARM_R : B_UARM_L;
            int elbow = side ? B_FARM_R : B_FARM_L;
            int hand = side ? B_HAND_R : B_HAND_L;
            Vec3 target = side ? right : left;
            if (off.driver) {
                int clavicle = side ? B_CLAV_R : B_CLAV_L;
                XMMATRIX parent = XMMatrixIdentity();
                for (int b : std::array<int, 5>{B_ROOT, B_PELVIS, B_SPINE01, B_SPINE02, clavicle}) {
                    int par = chars.BoneParents()[b];
                    Vec3 rest = j[b] - (par >= 0 ? j[par] : Vec3{});
                    XMMATRIX rotation = useIK[b] ? XMMatrixRotationQuaternion(ik[b]) : XMMatrixRotationRollPitchYaw(rot[b].x, rot[b].y, rot[b].z);
                    XMMATRIX local = rotation * XMMatrixTranslation(rest.x + posOff[b].x, rest.y + posOff[b].y, rest.z + posOff[b].z);
                    parent = par >= 0 ? local * parent : local;
                }
                XMMATRIX skinParent = XMMatrixTranslation(-j[clavicle].x, -j[clavicle].y, -j[clavicle].z) * parent;
                target = V3(XMVector3TransformCoord(XMVectorSet(target.x, target.y, target.z, 1.0f), XMMatrixInverse(nullptr, skinParent)));
            }
            Vec3 pole{side ? -0.31f : 0.31f, j[shoulder].y - 0.20f, 0.04f};
            // The steering pose needs exact row-vector hierarchical IK; other officer arm poses retain their existing blend.
            LimbPose arm = off.driver ? SolveHierarchicalLimb(j[shoulder], j[elbow], j[hand], target, pole)
                                      : SolveLimb(j[shoulder], j[elbow], j[hand], target, pole);
            ik[shoulder] = arm.upper; ik[elbow] = arm.lower; useIK[shoulder] = useIK[elbow] = true;
        }
        rot[B_HEAD].x = headPitch; rot[B_HEAD].y = headYaw;
        brow = 0.10f;
    }

    // Natural glance toward nearby player if within 2.5m in front arc
    if (pDist < 2.5f && std::abs(pAngleDiff) < 1.15f && off.behavior != OfficerBehavior::SeatedTyping) {
        float w = Clamp((2.5f - pDist) / 1.5f, 0.0f, 1.0f);
        rot[B_HEAD].y = Lerp(rot[B_HEAD].y, pAngleDiff * 0.55f, w * 0.65f);
        eyeYaw = Lerp(eyeYaw, pAngleDiff * 0.28f, w * 0.7f);
    }
    rot[B_EYE_L] = {eyePitch, eyeYaw, 0.0f};
    rot[B_EYE_R] = {eyePitch, eyeYaw, 0.0f};

    // Compute hierarchical 23-bone skinning matrices:
    // animWorld[b] = R(rot[b]) * T(localRestOffset[b] + posOff[b]) * animWorld[parent]
    // skinMatrix[b] = T(-restJoint[b]) * animWorld[b]
    std::array<XMMATRIX, kCharBones> animWorld{};
    SkinnedDrawCmd cmd{};
    cmd.officerIdx = off.assetIdx;
    cmd.world = XMMatrixRotationY(off.yaw) * XMMatrixTranslation(off.pos.x, off.pos.y, off.pos.z);
    cmd.morphWeights = {off.swat ? 0.0f : blink, off.swat ? 0.0f : brow, off.swat ? 0.0f : mouth, off.swat ? 1.0f : 0.0f};
    cmd.variant = off.swat ? static_cast<float>(off.swatIndex % 5) / 4.0f : 0.0f;

    for (int b = 0; b < kCharBones; ++b) {
        int par = parents[b];
        Vec3 localRest = asset.restJoints[b] - (par >= 0 ? asset.restJoints[par] : Vec3{0, 0, 0});
        Vec3 p = localRest + posOff[b];
        XMMATRIX rotation = useIK[b] ? XMMatrixRotationQuaternion(ik[b]) : XMMatrixRotationRollPitchYaw(rot[b].x, rot[b].y, rot[b].z);
        XMMATRIX localM = rotation * XMMatrixTranslation(p.x, p.y, p.z);
        animWorld[b] = (par >= 0) ? (localM * animWorld[par]) : localM;
        XMMATRIX skinM = XMMatrixTranslation(-asset.restJoints[b].x, -asset.restJoints[b].y, -asset.restJoints[b].z) *
                         animWorld[b];
        XMStoreFloat4x4(&cmd.bones[b], skinM);
    }
    XMStoreFloat4x4(&cmd.bones[23], XMMatrixIdentity());

    AABB localBox{{-0.55f, -0.05f, -0.55f}, {0.55f, off.swat ? 2.05f : 1.85f, 0.55f}};
    cmd.worldBounds = TransformAABB(localBox, cmd.world);
    m_skinnedCmds.push_back(cmd);

    if (off.swat) {
        auto boneWorld = [&](int bone) {
            const Vec3& j = asset.restJoints[bone];
            return XMMatrixTranslation(j.x, j.y, j.z) * XMLoadFloat4x4(&cmd.bones[bone]) * cmd.world;
        };
        auto gear = [&](MeshId mesh, const XMMATRIX& parent, Vec3 pos, Vec3 scale, Vec3 rot, TexId tex, Vec3 tint,
                        float alpha = 1.0f, bool transparent = false) {
            XMMATRIX W = XMMatrixScaling(scale.x, scale.y, scale.z) * XMMatrixRotationRollPitchYaw(rot.x, rot.y, rot.z) *
                         XMMatrixTranslation(pos.x, pos.y, pos.z) * parent;
            SceneObject obj{}; obj.meshId = mesh; XMStoreFloat4x4(&obj.gpu.world, W);
            obj.gpu.matData = {static_cast<float>(tex), 1.0f, 0.0f, 0.0f}; obj.gpu.tint = {tint.x, tint.y, tint.z, alpha};
            obj.transparent = transparent;
            AABB local{{-0.52f, -0.52f, -0.52f}, {0.52f, 0.52f, 0.52f}};
            if (mesh == MESH_QUAD_PANE) local = {{-0.5f, -0.5f, -0.02f}, {0.5f, 0.5f, 0.02f}};
            obj.worldBounds = TransformAABB(local, W); m_propObjects.push_back(obj);
        };
        XMMATRIX torso = boneWorld(B_SPINE02), head = boneWorld(B_HEAD), pelvis = boneWorld(B_PELVIS);
        const Vec3 vest{0.68f, 0.75f, 0.80f}, edge{0.85f, 0.90f, 0.95f}, black{0.35f, 0.40f, 0.45f};
        Vec3 helmetTint = off.swatIndex % 3 == 0 ? Vec3{0.78f, 0.83f, 0.87f} : (off.swatIndex % 3 == 1 ? Vec3{0.62f, 0.72f, 0.73f} : Vec3{0.53f, 0.61f, 0.66f});
        gear(MESH_BEVEL_BOX, torso, {0, -0.025f, 0.14f}, {0.41f, 0.44f, 0.15f}, {}, TEX_TACTICAL_GEAR, vest);
        gear(MESH_BEVEL_BOX, torso, {0, -0.02f, -0.14f}, {0.38f, 0.40f, 0.12f}, {}, TEX_TACTICAL_GEAR, vest);
        for (float x : {-0.13f, 0.13f}) {
            gear(MESH_BEVEL_BOX, torso, {x, 0.20f, 0.10f}, {0.075f, 0.18f, 0.08f}, {}, TEX_TACTICAL_GEAR, edge);
            gear(MESH_BEVEL_BOX, torso, {x * 0.65f, -0.13f, 0.235f}, {0.105f, 0.14f, 0.075f}, {}, TEX_TACTICAL_GEAR, edge);
            gear(MESH_BEVEL_BOX, torso, {x * 0.75f, 0.17f, 0.225f}, {0.06f, 0.045f, 0.025f}, {}, TEX_PLASTIC_DARK, black);
        }
        gear(MESH_QUAD_PANE, torso, {0, 0.10f, 0.23f}, {0.16f, 0.055f, 1}, {}, TEX_SWAT_SIGN, {0.95f, 0.95f, 0.85f});
        gear(MESH_BEVEL_BOX, torso, {-0.08f, 0.02f, 0.225f}, {0.045f, 0.40f, 0.035f}, {0, 0, 0.48f}, TEX_PLASTIC_DARK, black);
        for (int i = 0; i < 3; ++i) gear(MESH_BEVEL_BOX, torso, {0.0f, -0.19f + i * 0.055f, 0.24f}, {0.29f, 0.012f, 0.022f}, {}, TEX_TACTICAL_GEAR, edge);
        for (float x : {-0.17f, 0.17f}) {
            gear(MESH_BEVEL_BOX, pelvis, {x, -0.02f, 0.12f}, {0.11f, 0.15f, 0.09f}, {}, TEX_TACTICAL_GEAR, edge);
            gear(MESH_BEVEL_BOX, boneWorld(x < 0 ? B_CALF_R : B_CALF_L), {0, 0.055f, 0.085f}, {0.14f, 0.17f, 0.09f}, {}, TEX_TACTICAL_GEAR, edge);
        }
        gear(MESH_CHAR_HEAD, head, {0, 0.055f, 0.025f}, {0.255f, 0.29f, 0.25f}, {}, TEX_BALACLAVA, {0.78f, 0.85f, 0.92f});
        gear(MESH_CYLINDER, head, {0, -0.085f, 0.040f}, {0.19f, 0.13f, 0.20f}, {}, TEX_BALACLAVA, {0.70f, 0.78f, 0.85f});
        gear(MESH_TACTICAL_HELMET, head, {0, 0.14f, -0.015f}, {0.30f, 0.22f, 0.29f}, {}, TEX_HELMET, helmetTint);
        gear(MESH_BEVEL_BOX, head, {0, 0.105f, 0.115f}, {0.23f, 0.045f, 0.10f}, {}, TEX_HELMET, helmetTint);
        gear(MESH_BEVEL_BOX, head, {0, 0.13f, 0.15f}, {0.065f, 0.075f, 0.045f}, {}, TEX_PLASTIC_DARK, black);
        gear(MESH_BEVEL_BOX, head, {0, 0.155f, 0.175f}, {0.04f, 0.035f, 0.035f}, {}, TEX_STAINLESS_STEEL, {0.38f, 0.45f, 0.50f});
        for (float x : {-0.145f, 0.145f}) {
            gear(MESH_BEVEL_BOX, head, {x, 0.075f, -0.015f}, {0.035f, 0.065f, 0.17f}, {}, TEX_PLASTIC_DARK, black);
            gear(MESH_BEVEL_BOX, head, {x * 0.78f, 0.025f, -0.015f}, {0.065f, 0.13f, 0.10f}, {}, TEX_TACTICAL_GEAR, edge);
            gear(MESH_BEVEL_BOX, head, {x * 0.75f, 0.085f, -0.025f}, {0.025f, 0.045f, 0.21f}, {}, TEX_TACTICAL_GEAR, edge);
            gear(MESH_BEVEL_BOX, head, {x * 0.65f, 0.075f, 0.145f}, {0.018f, 0.085f, 0.035f}, {}, TEX_PLASTIC_DARK, black);
        }
        gear(MESH_TACTICAL_VISOR, head, {0, 0.085f, 0.175f}, {0.205f, 0.080f, 0.12f}, {}, TEX_TACTICAL_VISOR,
             off.swatIndex % 2 ? Vec3{0.85f, 0.94f, 1.0f} : Vec3{0.70f, 0.82f, 0.95f});
        gear(MESH_BEVEL_BOX, head, {0, 0.126f, 0.185f}, {0.205f, 0.015f, 0.03f}, {}, TEX_PLASTIC_DARK, black);
        gear(MESH_BEVEL_BOX, head, {0, 0.045f, 0.185f}, {0.205f, 0.014f, 0.03f}, {}, TEX_PLASTIC_DARK, black);
        gear(MESH_BEVEL_BOX, head, {0, 0.085f, 0.195f}, {0.018f, 0.055f, 0.025f}, {}, TEX_PLASTIC_DARK, black);
        gear(MESH_CYLINDER, head, {0.12f, -0.015f, 0.085f}, {0.012f, 0.18f, 0.012f}, {0.10f, 0, 0.22f}, TEX_PLASTIC_DARK, black);
        if (off.activity == SwatActivity::Radio || off.driver) {
            gear(MESH_BEVEL_BOX, head, {-0.13f, -0.045f, 0.095f}, {0.045f, 0.085f, 0.045f}, {}, TEX_PLASTIC_DARK, black);
            gear(MESH_CYLINDER, head, {-0.13f, 0.015f, 0.095f}, {0.008f, 0.10f, 0.008f}, {}, TEX_PLASTIC_DARK, black);
        }
        for (int hand : {B_HAND_L, B_HAND_R}) gear(MESH_BEVEL_BOX, boneWorld(hand), {0, -0.015f, 0.025f}, {0.075f, 0.065f, 0.09f}, {}, TEX_TACTICAL_GEAR, edge);

        if (off.activity == SwatActivity::Tablet && !off.boarded && off.behavior == OfficerBehavior::StandingReady) {
            XMMATRIX tablet = boneWorld(B_HAND_L);
            gear(MESH_BEVEL_BOX, tablet, {0, -0.035f, 0.075f}, {0.20f, 0.025f, 0.26f}, {-0.22f, 0, 0}, TEX_PLASTIC_DARK, black);
            gear(MESH_BEVEL_BOX, tablet, {0, -0.015f, 0.075f}, {0.16f, 0.008f, 0.21f}, {-0.22f, 0, 0}, TEX_MONITOR_UI, {0.60f, 0.82f, 0.95f});
        }
        if (!off.driver) {
        XMMATRIX rifle = XMMatrixRotationZ(-0.34f) * XMMatrixTranslation(0.02f, -0.08f, 0.32f) * torso;
        gear(MESH_BEVEL_BOX, rifle, {0, 0, 0}, {0.28f, 0.095f, 0.085f}, {}, TEX_PLASTIC_DARK, black);
        gear(MESH_BEVEL_BOX, rifle, {-0.23f, -0.01f, 0}, {0.19f, 0.075f, 0.07f}, {}, TEX_TACTICAL_GEAR, edge);
        gear(MESH_BEVEL_BOX, rifle, {0.20f, 0.01f, 0}, {0.20f, 0.07f, 0.065f}, {}, TEX_PLASTIC_DARK, black);
        gear(MESH_CYLINDER, rifle, {0.39f, 0.015f, 0}, {0.025f, 0.25f, 0.025f}, {0, 0, XM_PIDIV2}, TEX_STAINLESS_STEEL, {0.35f, 0.42f, 0.47f});
        gear(MESH_CYLINDER, rifle, {0.52f, 0.015f, 0}, {0.038f, 0.06f, 0.038f}, {0, 0, XM_PIDIV2}, TEX_PLASTIC_DARK, black);
        gear(MESH_BEVEL_BOX, rifle, {-0.08f, -0.10f, 0}, {0.065f, 0.14f, 0.065f}, {0, 0, -0.20f}, TEX_PLASTIC_DARK, black);
        gear(MESH_BEVEL_BOX, rifle, {0.045f, -0.12f, 0}, {0.075f, 0.18f, 0.065f}, {0, 0, 0.12f}, TEX_TACTICAL_GEAR, edge);
        gear(MESH_BEVEL_BOX, rifle, {-0.025f, 0.085f, 0}, {0.10f, 0.055f, 0.045f}, {}, TEX_PLASTIC_DARK, black);
        gear(MESH_BEVEL_BOX, rifle, {0.17f, 0.075f, 0}, {0.22f, 0.025f, 0.035f}, {}, TEX_STAINLESS_STEEL, {0.30f, 0.38f, 0.43f});
        for (float x : {0.10f, 0.18f, 0.26f}) gear(MESH_BEVEL_BOX, rifle, {x, 0.095f, 0}, {0.025f, 0.025f, 0.045f}, {}, TEX_PLASTIC_DARK, black);
        }
    }

    // Emit attached clipboard prop on left hand if officer holds one
    if (off.hasClipboard && !off.contactMoving) {
        XMMATRIX handW = XMMatrixTranslation(asset.restJoints[B_HAND_L].x, asset.restJoints[B_HAND_L].y, asset.restJoints[B_HAND_L].z) *
                         XMLoadFloat4x4(&cmd.bones[B_HAND_L]) * cmd.world;
        // Local offset on palm
        XMMATRIX boardW = XMMatrixScaling(0.24f, 0.015f, 0.31f) *
                          XMMatrixRotationX(0.32f) *
                          XMMatrixTranslation(-0.04f, -0.06f, 0.14f) * handW;
        SceneObject board{};
        board.meshId = MESH_BEVEL_BOX;
        XMStoreFloat4x4(&board.gpu.world, boardW);
        board.gpu.matData = {static_cast<float>(TEX_WOOD_LAMINATE), 1.0f, 0.0f, 0.0f};
        board.gpu.tint = {0.72f, 0.62f, 0.50f, 1.0f};
        board.worldBounds = TransformAABB({{-0.52f, -0.52f, -0.52f}, {0.52f, 0.52f, 0.52f}}, boardW);
        m_propObjects.push_back(board);

        XMMATRIX paperW = XMMatrixScaling(0.20f, 0.005f, 0.26f) *
                          XMMatrixRotationX(0.32f) *
                          XMMatrixTranslation(-0.04f, -0.048f, 0.14f) * handW;
        SceneObject paper{};
        paper.meshId = MESH_BEVEL_BOX;
        XMStoreFloat4x4(&paper.gpu.world, paperW);
        paper.gpu.matData = {static_cast<float>(TEX_PAPER_DOCS), 1.0f, 0.0f, 0.0f};
        paper.gpu.tint = {0.96f, 0.95f, 0.92f, 1.0f};
        paper.worldBounds = TransformAABB({{-0.52f, -0.52f, -0.52f}, {0.52f, 0.52f, 0.52f}}, paperW);
        m_propObjects.push_back(paper);
    }
}

} // namespace be
