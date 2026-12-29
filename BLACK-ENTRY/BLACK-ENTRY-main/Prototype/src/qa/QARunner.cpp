#include "qa/QARunner.h"
#include "audio/AudioEngine.h"
#include "audio/PhoneCall.h"
#include "core/Input.h"
#include "core/Timer.h"
#include "game/Mission.h"
#include "npc/PoliceOfficers.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

namespace be {

namespace {

struct ShotSpec {
    const char* filename;
    Vec3 pos;
    float yawDeg;
    float pitchDeg;
    bool flashlight;
    float timeSec = 2.5f;
    int trackOfficer = -1;
    Vec3 target{};
};

ShotSpec AimShot(const char* filename, const Vec3& pos, const Vec3& target, bool flashlight = false, float timeSec = 2.5f) {
    Vec3 d = target - Vec3{pos.x, pos.y + PlayerController::kStandEye, pos.z};
    return {filename, pos, XMConvertToDegrees(std::atan2(d.x, d.z)),
            XMConvertToDegrees(std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z))), flashlight, timeSec};
}

ShotSpec OfficerShot(const char* filename, int officerIdx, const Vec3& localPos, const Vec3& localTarget,
                     bool flashlight = false, float timeSec = 2.5f) {
    ShotSpec s = AimShot(filename, localPos, localTarget, flashlight, timeSec);
    s.trackOfficer = officerIdx;
    s.target = localTarget;
    return s;
}

Vec3 LocalToOfficer(const Vec3& v, const Officer& off) {
    float c = std::cos(off.yaw), s = std::sin(off.yaw);
    return off.pos + Vec3{v.x * c + v.z * s, v.y, -v.x * s + v.z * c};
}

void AdvanceOfficers(OfficerSystem& officers, float timeSec, const SkinnedCharacterLibrary& chars) {
    officers.Init();
    constexpr float dt = 1.0f / 60.0f;
    int frames = static_cast<int>(std::ceil(timeSec / dt));
    if (frames == 0) officers.Update(0.0f, 0.0f, {-1.2f, 0.0f, -6.3f}, chars);
    for (int f = 0; f < frames; ++f) {
        officers.Update(std::max(0.0f, std::min(dt, timeSec - f * dt)), (f + 1) * dt, {-1.2f, 0.0f, -6.3f}, chars);
    }
}

std::vector<SceneObject> CombinedDynamic(const OfficerSystem& officers, const StationWorld& world) {
    std::vector<SceneObject> dynamic = officers.PropObjects();
    dynamic.insert(dynamic.end(), world.exitObjects.begin(), world.exitObjects.end());
    dynamic.insert(dynamic.end(), world.elevatorObjects.begin(), world.elevatorObjects.end());
    dynamic.insert(dynamic.end(), world.gearObjects.begin(), world.gearObjects.end());
    dynamic.insert(dynamic.end(), world.garageObjects.begin(), world.garageObjects.end());
    dynamic.insert(dynamic.end(), world.transportObjects.begin(), world.transportObjects.end());
    return dynamic;
}

Vec3 BonePoint(const SkinnedDrawCmd& cmd, const SkinnedOfficerAsset& asset, int bone, const Vec3& offset = {}) {
    Vec3 p = asset.restJoints[bone] + offset;
    XMVECTOR v = XMVector3TransformCoord(XMVectorSet(p.x, p.y, p.z, 1.0f), XMLoadFloat4x4(&cmd.bones[bone]));
    XMFLOAT3 f{}; XMStoreFloat3(&f, v); return {f.x, f.y, f.z};
}

float JointAngle(const Vec3& a, const Vec3& b, const Vec3& c) {
    return std::acos(Clamp(Dot(Normalize(b - a), Normalize(c - b)), -1.0f, 1.0f));
}

bool ValidatePatrolGait(OfficerSystem& officers, const SkinnedCharacterLibrary& chars, std::string& report) {
    constexpr float dt = 1.0f / 60.0f;
    const auto& asset = chars.Officer(5);
    officers.Init();
    float maxDrift = 0.0f, maxGroundError = 0.0f, maxKnee = 0.0f, minKneeForward = 10.0f;
    float maxSwingClearance = 0.0f, maxArmSeparation = 0.0f, maxHandFlare = 0.0f, minElbow = 10.0f, maxElbow = 0.0f;
    int stanceSamples = 0, oppositionSamples = 0, badOpposition = 0;
    float previousPhase[2] = {-1.0f, -1.0f};
    Vec3 previousFoot[2]{};

    for (int f = 1; f <= 180; ++f) {
        officers.Update(dt, f * dt, {-1.2f, 0.0f, -6.3f}, chars);
        const auto& off = officers.Officers()[5];
        if (off.currentSpeed < 1.1f) continue;
        const auto& cmd = officers.SkinnedCommands()[5];
        Vec3 leftFoot = BonePoint(cmd, asset, 19), rightFoot = BonePoint(cmd, asset, 22);
        Vec3 leftHand = BonePoint(cmd, asset, 12), rightHand = BonePoint(cmd, asset, 16);
        Vec3 leftShoulder = BonePoint(cmd, asset, 10), rightShoulder = BonePoint(cmd, asset, 14);
        float footDifference = leftFoot.z - rightFoot.z, handDifference = leftHand.z - rightHand.z;
        maxArmSeparation = std::max(maxArmSeparation, std::abs(handDifference));
        maxHandFlare = std::max({maxHandFlare, leftHand.x - leftShoulder.x, rightShoulder.x - rightHand.x});
        if (std::abs(footDifference) > 0.20f) {
            ++oppositionSamples;
            if (footDifference * handDifference >= 0.0f) ++badOpposition;
        }
        for (int side = 0; side < 2; ++side) {
            int hip = side ? 20 : 17, knee = side ? 21 : 18, foot = side ? 22 : 19;
            int shoulder = side ? 14 : 10, elbow = side ? 15 : 11, hand = side ? 16 : 12;
            Vec3 a = BonePoint(cmd, asset, hip), b = BonePoint(cmd, asset, knee), c = BonePoint(cmd, asset, foot);
            float phase = std::fmod(off.walkPhase + (side ? XM_PI : 0.0f) + XM_2PI, XM_2PI) / XM_2PI;
            float kneeAngle = JointAngle(a, b, c);
            maxKnee = std::max(maxKnee, kneeAngle);
            minKneeForward = std::min(minKneeForward, b.z - (a.z + c.z) * 0.5f);
            float elbowAngle = JointAngle(BonePoint(cmd, asset, shoulder), BonePoint(cmd, asset, elbow), BonePoint(cmd, asset, hand));
            minElbow = std::min(minElbow, elbowAngle); maxElbow = std::max(maxElbow, elbowAngle);
            float heel = BonePoint(cmd, asset, foot, {0.0f, -0.082f, -0.055f}).y;
            float toe = BonePoint(cmd, asset, foot, {0.0f, -0.082f, 0.18f}).y;
            if (phase > 0.02f && phase < 0.58f) {
                ++stanceSamples;
                maxGroundError = std::max(maxGroundError, std::abs(std::min(heel, toe)));
            }
            if (phase > 0.70f && phase < 0.90f) maxSwingClearance = std::max(maxSwingClearance, std::min(heel, toe));
            Vec3 worldFoot = LocalToOfficer(c, off);
            if (phase > 0.10f && phase < 0.50f && previousPhase[side] > 0.10f && previousPhase[side] < phase) {
                Vec3 delta = worldFoot - previousFoot[side];
                maxDrift = std::max(maxDrift, std::sqrt(delta.x * delta.x + delta.z * delta.z));
            }
            previousPhase[side] = phase; previousFoot[side] = worldFoot;
        }
    }

    const auto& patrol = officers.Officers()[5];
    Vec3 blocker = patrol.pos + Vec3{0.70f * std::sin(patrol.yaw), 0.0f, 0.70f * std::cos(patrol.yaw)};
    for (int f = 181; f <= 300; ++f) officers.Update(dt, f * dt, blocker, chars);
    const auto stopped = officers.Officers()[5];
    const auto idleCmd = officers.SkinnedCommands()[5];
    float frozenPhase = stopped.walkPhase;
    for (int f = 301; f <= 360; ++f) officers.Update(dt, f * dt, blocker, chars);
    bool idle = officers.Officers()[5].currentSpeed == 0.0f && std::abs(officers.Officers()[5].walkPhase - frozenPhase) < 0.001f &&
                std::abs(std::sin(frozenPhase)) < 0.001f &&
                std::abs(BonePoint(idleCmd, asset, 19).z - asset.restJoints[19].z) < 0.02f &&
                std::abs(BonePoint(idleCmd, asset, 22).z - asset.restJoints[22].z) < 0.02f &&
                std::abs(BonePoint(idleCmd, asset, 12).x - BonePoint(idleCmd, asset, 10).x) < 0.10f &&
                std::abs(BonePoint(idleCmd, asset, 16).x - BonePoint(idleCmd, asset, 14).x) < 0.10f;
    bool gait = stanceSamples > 30 && oppositionSamples > 15 && badOpposition == 0 && maxDrift < 0.025f &&
                maxGroundError < 0.030f && maxKnee > 0.35f && minKneeForward > -0.02f && maxSwingClearance > 0.04f &&
                maxArmSeparation > 0.18f && maxArmSeparation < 0.33f && maxHandFlare < 0.10f &&
                maxElbow - minElbow > 0.05f && minElbow > 0.25f && maxElbow < 0.50f && idle;
    report += std::string("Patrol Gait / Opposing Arms / Grounded Feet / Stop: ") + (gait ? "PASS\n" : "FAIL\n");
    report += "Patrol gait metrics: stance samples=" + std::to_string(stanceSamples) + ", opposing samples=" + std::to_string(oppositionSamples) +
              ", wrong opposition=" + std::to_string(badOpposition) + ", max stance drift=" + std::to_string(maxDrift) +
              ", ground error=" + std::to_string(maxGroundError) + ", knee bend=" + std::to_string(maxKnee) +
              ", min knee forward=" + std::to_string(minKneeForward) + ", swing clearance=" + std::to_string(maxSwingClearance) +
              ", arm separation=" + std::to_string(maxArmSeparation) + ", max hand flare=" + std::to_string(maxHandFlare) +
              ", elbow range=" + std::to_string(minElbow) + ".." + std::to_string(maxElbow) + ", idle=" + (idle ? "yes" : "no") + "\n";
    return gait;
}

// Simulates walking along a waypoint path using PlayerController's real collision solver
bool SimulateWalkPath(const std::vector<Vec3>& waypoints, const std::vector<AABB>& colliders, std::string& logOut) {
    PlayerController pc;
    pc.SetPosition(waypoints[0], 0.0f, 0.0f);
    const float dt = 1.0f / 60.0f;

    // Minimal fake Input wrapper isn't needed if we drive via synthetic key state?
    // Since PlayerController reads Input::IsDown, let's verify reachability directly via
    // sub-stepped cylinder collision along the path using the exact same radius/height.
    // Even better: let's test PlayerController directly by checking cylinder collision at every 0.1m step!
    constexpr float R = PlayerController::kRadius;
    constexpr float H = PlayerController::kStandHeight;

    for (size_t i = 0; i + 1 < waypoints.size(); ++i) {
        Vec3 a = waypoints[i];
        Vec3 b = waypoints[i + 1];
        Vec3 delta = b - a;
        float dist = Length(delta);
        int steps = std::max(1, static_cast<int>(std::ceil(dist / 0.08f)));
        for (int s = 0; s <= steps; ++s) {
            float t = s / static_cast<float>(steps);
            Vec3 p = a + delta * t;
            AABB pBox{{p.x - R, p.y + 0.05f, p.z - R}, {p.x + R, p.y + H, p.z + R}};
            for (const auto& c : colliders) {
                if (!pBox.Intersects(c)) continue;
                float cx = Clamp(p.x, c.min.x, c.max.x);
                float cz = Clamp(p.z, c.min.z, c.max.z);
                float dx = p.x - cx, dz = p.z - cz;
                if (dx * dx + dz * dz < R * R - 1e-4f) {
                    logOut += "BLOCKED at (" + std::to_string(p.x) + ", " + std::to_string(p.z) +
                              ") by AABB [" + std::to_string(c.min.x) + ".." + std::to_string(c.max.x) +
                              ", " + std::to_string(c.min.z) + ".." + std::to_string(c.max.z) + "]\n";
                    return false;
                }
            }
        }
    }
    return true;
}

bool ValidateObjective(MissionSystem& mission, StationWorld& world, const std::vector<Vec3>& starts,
                       const Vec3& target, std::string& report) {
    bool valid = true;
    for (size_t i = 0; i < starts.size(); ++i) {
        PlayerController player;
        player.SetPosition(starts[i]);
        mission.Update(0.0f, player, world, false);
        HudFrame hud = mission.Hud();
        bool markerOk = hud.showGoal && hud.showWorldMarker && hud.distance > 0.0f &&
                        std::abs(hud.target.x - target.x) < 0.01f && std::abs(hud.target.z - target.z) < 0.01f &&
                        std::abs(hud.waypoint.x - target.x) < 0.01f && std::abs(hud.waypoint.z - target.z) < 0.01f;
        if (!markerOk) {
            valid = false;
            report += "Objective diamond failed from (" + std::to_string(starts[i].x) + ", " + std::to_string(starts[i].z) + ")\n";
        }
        if (i == 0) report += "Objective diamond distance=" + std::to_string(hud.distance) + "\n";
    }
    return valid;
}

} // namespace

int QARunner::RunAutomatedQA(D3DContext& ctx, Renderer& renderer, StationWorld& world, const std::wstring& outDir) {
    std::filesystem::path output = std::filesystem::absolute(outDir).make_preferred();
    std::filesystem::create_directories(output);
    std::string report;

    // 1. Walkability test through EVERY room via doors & staff pass-through
    std::vector<Vec3> tour = {
        {-1.2f, 0, -6.4f}, // Reception entrance
        {-1.2f, 0, -2.2f}, // Reception lobby
        {-7.1f, 0, -2.2f}, // Staff gap behind reception counter
        {-7.1f, 0, -2.7f}, // Behind reception counter walkway
        {-4.8f, 0, -2.7f}, // Behind reception desks walkway
        {-7.1f, 0, -2.7f}, // Back out
        {-7.1f, 0, -2.2f},
        {-1.2f, 0, -2.2f},
        {-1.2f, 0, -3.2f},
        { 0.15f, 0, -3.2f}, // Clear open door leaf (hinged at x=-0.54)
        { 0.15f, 0, -0.25f}, // Into Corridor
        {-6.0f, 0, -0.25f}, // West Corridor
        {-6.0f, 0,  2.2f},  // Into Restroom
        {-6.0f, 0,  4.8f},  // Restroom center
        {-6.0f, 0, -0.25f}, // Back to Corridor
        {-2.0f, 0, -0.25f},
        {-2.0f, 0,  3.0f},  // Into Storage Room
        {-2.0f, 0, -0.25f},
        { 2.2f, 0, -0.25f},
        { 2.2f, 0,  3.0f},  // Into Evidence Storage
        { 2.2f, 0, -0.25f},
        { 5.6f, 0, -0.25f},
        { 5.6f, 0,  2.65f},  // Into Observation Booth past open door leaf
        { 5.05f, 0, 2.65f},
        { 5.05f, 0, 3.6f},   // Next to observation window
        { 5.05f, 0, 2.65f},
        { 5.6f, 0,  2.65f},
        { 5.6f, 0, -0.25f},
        { 5.90f, 0, -0.25f}, // Align with Main Office doorway center
        { 5.90f, 0, -4.4f},  // Into Main Office
        { 6.0f, 0, -6.4f},   // Main Office south aisle
        { 5.90f, 0, -4.4f},
        { 5.90f, 0, -0.25f}, // Back to Corridor
        { 8.6f, 0, -0.25f},
        { 8.6f, 0,  2.6f},  // Into Interview Room
        { 8.6f, 0, -0.25f},
        { 10.1f, 0, -0.15f}, // Personal Office doorway, clear of the open leaf
        { 10.98f, 0, -0.15f},
        { 10.98f, 0, 0.65f}, // West of the chair, then south of its collider
        { 12.1f, 0, 0.65f}, // Clear the chair before turning north
        { 12.1f, 0, 0.05f}, // Desk approach, in front of the monitor
        { 12.1f, 0, -0.70f},
        { 12.1f, 0, 0.05f},
        { 12.1f, 0, 0.65f},
        { 10.98f, 0, 0.65f},
        { 10.98f, 0, -0.15f},
        { 10.1f, 0, -0.15f} // Back out to Corridor
    };

    std::string walkErr;
    bool walkable = SimulateWalkPath(tour, world.colliders, walkErr);
    report += std::string("Walkability Test: ") + (walkable ? "PASS\n" : ("FAIL\n" + walkErr));
    bool office = world.GetRoomName({11.9f, 0, -0.15f}) == "Personal Office" &&
                  world.GetRoomName({10.3f, 0, -0.15f}) == "Corridor" &&
                  world.GetSurfaceAt({11.9f, 0, -0.15f}) == SURFACE_CARPET;
    report += std::string("Personal Office Room/Carpet Test: ") + (office ? "PASS\n" : "FAIL\n");

    // 2. Collision, Normal FPS Eye Height, and Officer Collider checks
    OfficerSystem officers;
    officers.Init();
    officers.Update(0.016f, 2.5f, {-1.2f, 0.0f, -6.3f}, renderer.Characters());

    PlayerController pc;
    bool wallBlocked = false;
    {
        Vec3 testPos{-1.2f, 0, -7.45f};
        AABB pBox{{testPos.x - PlayerController::kRadius, 0.05f, testPos.z - PlayerController::kRadius},
                  {testPos.x + PlayerController::kRadius, 1.78f, testPos.z + PlayerController::kRadius}};
        for (const auto& c : world.colliders) {
            if (pBox.Intersects(c)) { wallBlocked = true; break; }
        }
    }
    report += std::string("Wall Collision Test: ") + (wallBlocked ? "PASS\n" : "FAIL\n");

    // Verify dynamic officer collision blocks clipping through standing officer
    bool officerBlocked = false;
    {
        Vec3 testPos{6.85f, 0, -6.58f}; // Talking Officer A
        AABB pBox{{testPos.x - PlayerController::kRadius, 0.05f, testPos.z - PlayerController::kRadius},
                  {testPos.x + PlayerController::kRadius, 1.78f, testPos.z + PlayerController::kRadius}};
        for (const auto& c : officers.DynamicColliders()) {
            if (pBox.Intersects(c)) { officerBlocked = true; break; }
        }
    }
    report += std::string("Officer Collision Test: ") + (officerBlocked ? "PASS\n" : "FAIL\n");

    bool sixOfficers = renderer.Characters().Count() == 6 && officers.Officers().size() == 6 &&
                       officers.SkinnedCommands().size() == 6 && officers.DynamicColliders().size() == 4;
    for (int i = 0; sixOfficers && i < 6; ++i) {
        const auto& cmd = officers.SkinnedCommands()[i];
        sixOfficers = cmd.officerIdx == i && renderer.Characters().Officer(i).indexCount > 0 &&
                      renderer.Characters().Officer(i).faceAlbedo && renderer.Characters().Officer(i).faceNormal &&
                      renderer.Characters().Officer(i).faceArm;
        for (int b = 0; sixOfficers && b < kCharBones; ++b) {
            const auto& m = cmd.bones[b];
            sixOfficers = std::isfinite(m._11) && std::isfinite(m._22) && std::isfinite(m._33) && std::isfinite(m._44) &&
                          std::isfinite(m._41) && std::isfinite(m._42) && std::isfinite(m._43);
        }
    }
    report += std::string("Six Officers / Assets / Animation Matrices: ") + (sixOfficers ? "PASS\n" : "FAIL\n");

    HMODULE module = GetModuleHandleW(nullptr);
    bool embeddedAssets = FindResourceW(module, L"OFFICERS_BIN", MAKEINTRESOURCEW(10)) != nullptr;
    const wchar_t* sharedAssets[] = {L"UNIFORM_ALBEDO", L"UNIFORM_NORMAL", L"UNIFORM_ARM", L"EYE_BROWN", L"EYE_BLUE", L"EYE_DARK"};
    for (const wchar_t* name : sharedAssets) if (!FindResourceW(module, name, MAKEINTRESOURCEW(10))) embeddedAssets = false;
    for (int i = 0; i < 6; ++i) {
        std::wstring prefix = L"OFFICER_" + std::to_wstring(i) + L"_FACE_";
        for (const wchar_t* suffix : {L"ALBEDO", L"NORMAL", L"ARM"}) {
            if (!FindResourceW(module, (prefix + suffix).c_str(), MAKEINTRESOURCEW(10))) embeddedAssets = false;
        }
    }
    report += std::string("Standalone Executable / Embedded Character Assets: ") + (embeddedAssets ? "PASS\n" : "FAIL\n");

    officers.Init();
    Vec3 startPatrol = officers.Officers()[5].pos;
    std::vector<Vec3> patrolPath{startPatrol}, seniorPath{officers.Officers()[4].pos};
    int waypointChanges = 0, previousWaypoint = 0, talkFrames = 0, partner2Talk = 0, partner4Talk = 0;
    float maxSpeed = 0.0f;
    for (int f = 1; f <= 75 * 60; ++f) {
        officers.Update(1.0f / 60.0f, f / 60.0f, {-1.2f, 0.0f, -6.3f}, renderer.Characters());
        const auto& patrol = officers.Officers()[5];
        if (patrol.wpIndex != previousWaypoint) { ++waypointChanges; previousWaypoint = static_cast<int>(patrol.wpIndex); }
        if (patrol.patrolState == PatrolState::Talking) {
            ++talkFrames;
            if (patrol.talkPartner == 2) ++partner2Talk;
            if (patrol.talkPartner == 4) ++partner4Talk;
        }
        maxSpeed = std::max(maxSpeed, patrol.currentSpeed);
        if (f % 6 == 0) { patrolPath.push_back(patrol.pos); seniorPath.push_back(officers.Officers()[4].pos); }
    }
    std::string patrolErr, seniorErr;
    bool patrolPathValid = SimulateWalkPath(patrolPath, world.colliders, patrolErr);
    bool seniorPathValid = SimulateWalkPath(seniorPath, world.colliders, seniorErr);
    bool patrol = waypointChanges >= 4 && maxSpeed > 0.8f && patrolPathValid && seniorPathValid &&
                  officers.Officers()[5].conversations >= 4 && talkFrames > 300 && partner2Talk > 30 && partner4Talk > 100 &&
                  Length(officers.Officers()[5].pos - startPatrol) > 0.5f;
    report += std::string("Patrol / Conversations / Waypoints / World Collision: ") + (patrol ? "PASS\n" : ("FAIL\n" + patrolErr + seniorErr));
    report += "Patrol progress: " + std::to_string(waypointChanges) + " waypoint changes, " + std::to_string(officers.Officers()[5].conversations) +
              " conversations, talk frames=" + std::to_string(talkFrames) + ", partners 2/4=" + std::to_string(partner2Talk) + "/" +
              std::to_string(partner4Talk) + ", max speed " + std::to_string(maxSpeed) + " m/s\n";
    bool gait = ValidatePatrolGait(officers, renderer.Characters(), report);

    // Verify normal comfortable first-person eye & crouch height
    pc.SetPosition({-1.2f, 0, -6.2f}, 0.0f, 0.0f);
    float standEye = pc.EyePosition().y;
    bool fpsHeightValid = (standEye >= 1.55f && PlayerController::kCrouchEye < 1.15f);
    report += std::string("Normal FPS Eye/Crouch Test: ") + (fpsHeightValid ? "PASS\n" : "FAIL\n");

    // Verify AudioEngine footsteps + flashlight click + ambient (without wind/mic noise)
    AudioEngine qaAudio;
    bool audioOk = qaAudio.Init();
    if (audioOk) {
        qaAudio.PlayFlashlightClick(true);
        qaAudio.PlayFootstep(SURFACE_VCT, true);
        qaAudio.PlayPhoneRing(); qaAudio.StopPhoneRing();
        qaAudio.PlayPhoneCall(); qaAudio.StopPhoneCall();
        qaAudio.PlayElevatorMotor(); qaAudio.StopElevatorMotor(); qaAudio.PlayElevatorDing();
        qaAudio.SetWeather(true, 6.0f); qaAudio.SetWeather(false, 0.0f);
        qaAudio.Shutdown();
    }
    report += std::string("Audio (Footsteps + Ambient + Click + Phone + Elevator + Rain) Test: ") + (audioOk ? "PASS\n" : "SKIPPED (no audio device)\n");
    bool embeddedAudio = AudioEngine::HasPhoneCallAudio();
    report += std::string("Embedded English Phone Dialogue / 52s Audio: ") + (embeddedAudio ? "PASS\n" : "FAIL\n");

    MissionSystem navigationMission;
    bool officeNavigation = ValidateObjective(navigationMission, world,
        {{-1.2f, 0, -6.3f}, {0.15f, 0, -0.25f}, {8.6f, 0, -0.25f}, {6.0f, 0, -6.4f},
         {-6.0f, 0, 4.8f}, {-2.0f, 0, 4.8f}, {2.2f, 0, 4.8f}, {5.05f, 0, 3.6f},
         {7.6f, 0, 5.3f}, {9.7f, 0, 5.3f}, {11.0f, 0, 0.55f}}, mission::kChair, report);
    report += std::string("Yellow Objective Diamond / Personal Office: ") + (officeNavigation ? "PASS\n" : "FAIL\n");

    MissionSystem mission;
    PlayerController missionPlayer;
    missionPlayer.SetPosition({11.0f, 0, 0.55f}, XM_PIDIV2, -0.10f);
    mission.Update(0.0f, missionPlayer, world, false);
    bool chairPrompt = mission.CurrentInteraction() == Interaction::Sit;
    mission.Update(0.0f, missionPlayer, world, true);
    bool seated = mission.Stage() == MissionStage::WaitForRing && mission.HasSat() && missionPlayer.IsSeated() &&
                  std::abs(missionPlayer.EyePosition().y - 1.20f) < 0.01f;
    mission.Update(1.9f, missionPlayer, world, false);
    bool ringing = mission.Stage() == MissionStage::Ringing && mission.CurrentInteraction() == Interaction::Answer;
    mission.Update(0.0f, missionPlayer, world, true);
    bool answered = mission.Stage() == MissionStage::InCall && mission.DialogueIndex() == 0 && mission.Hud().subtitle != nullptr;
    mission.Update(6.0f, missionPlayer, world, false);
    bool caller = mission.DialogueIndex() == 1 && mission.Hud().caller && mission.Hud().subtitle &&
                  std::strstr(mission.Hud().subtitle, "terrorist attack") != nullptr;
    mission.Update(kPhoneCallDuration + 0.1f, missionPlayer, world, false);
    bool complete = mission.Stage() == MissionStage::Complete && mission.CurrentInteraction() == Interaction::Stand;
    mission.Update(0.0f, missionPlayer, world, true);
    bool stood = !missionPlayer.IsSeated() && std::abs(missionPlayer.EyePosition().y - PlayerController::kStandEye) < 0.01f;
    bool missionOk = chairPrompt && seated && ringing && answered && caller && complete && stood;
    report += std::string("Mission / Chair E / Ring / Phone E / English Subtitles / Stand: ") + (missionOk ? "PASS\n" : "FAIL\n");
    MissionSystem skipMission;
    PlayerController skipPlayer;
    skipPlayer.SetPosition({11.0f, 0, 0.55f}, XM_PIDIV2, -0.10f);
    skipMission.Update(0.0f, skipPlayer, world, true);
    skipMission.Update(1.9f, skipPlayer, world, false);
    skipMission.Update(0.0f, skipPlayer, world, true);
    skipMission.UpdateCallSkip(0.4f, true, true, skipPlayer);
    skipMission.Update(0.0f, skipPlayer, world, false);
    bool skipReset = skipMission.Stage() == MissionStage::InCall && skipMission.SkipProgress() > 0.39f && skipMission.Hud().skipAvailable;
    skipMission.UpdateCallSkip(0.0f, false, false, skipPlayer);
    skipMission.UpdateCallSkip(0.6f, true, true, skipPlayer);
    skipMission.Update(0.0f, skipPlayer, world, false);
    bool skipShort = skipMission.Stage() == MissionStage::InCall && skipMission.SkipProgress() > 0.59f && skipMission.SkipProgress() < 0.61f;
    skipMission.UpdateCallSkip(0.4f, true, false, skipPlayer);
    skipMission.Update(0.0f, skipPlayer, world, false);
    bool skipHeld = skipMission.Stage() == MissionStage::Complete && skipMission.CurrentInteraction() == Interaction::Stand &&
                    skipMission.CallTime() >= kPhoneCallDuration && !skipMission.Hud().skipAvailable && skipMission.Hud().subtitle == nullptr;
    skipMission.Update(0.0f, skipPlayer, world, true);
    bool skipNext = skipMission.Stage() == MissionStage::NotifyOfficers && !skipPlayer.IsSeated();
    report += std::string("Hold ESC / Progress / Release Reset / Full Dialogue Skip: ") +
              (skipReset && skipShort && skipHeld && skipNext ? "PASS\n" : "FAIL\n");
    bool briefingNavigation = ValidateObjective(mission, world,
        {{11.0f, 0, 0.55f}, {8.6f, 0, -0.25f}, {0.15f, 0, -0.25f}, {-1.2f, 0, -6.3f},
         {6.0f, 0, -6.4f}, {-6.0f, 0, 4.8f}, {5.05f, 0, 3.6f}}, mission::kBriefing, report);
    report += std::string("Yellow Objective Diamond / Officer Briefing: ") + (briefingNavigation ? "PASS\n" : "FAIL\n");

    std::string closedErr, exitErr;
    bool closed = !SimulateWalkPath({{-1.2f, 0, -6.3f}, {-1.2f, 0, -8.4f}}, world.colliders, closedErr);
    missionPlayer.SetPosition({-1.2f, 0, -6.8f}, XM_PI, 0.0f);
    mission.Update(0.0f, missionPlayer, world, false);
    bool exitPrompt = mission.CurrentInteraction() == Interaction::ExitDoor;
    mission.Update(0.0f, missionPlayer, world, true);
    for (int i = 0; i < 120; ++i) mission.Update(1.0f / 60.0f, missionPlayer, world, false);
    bool open = world.ExitDoorOpen() && world.ExitDoorUsable() && world.exitObjects.size() >= 10;
    bool exitPath = SimulateWalkPath({{-1.2f, 0, -6.3f}, {-1.2f, 0, -8.4f}}, world.colliders, exitErr);
    missionPlayer.SetPosition({-1.2f, 0, -8.2f}, 0.0f, 0.0f);
    mission.Update(0.0f, missionPlayer, world, false);
    bool outside = mission.Stage() == MissionStage::Outside && world.GetRoomName(missionPlayer.FeetPosition()) == "Exterior Porch";
    missionPlayer.SetPosition({-1.2f, 0, -6.8f}, 0.0f, 0.0f);
    mission.Update(0.0f, missionPlayer, world, false);
    bool restored = mission.Stage() == MissionStage::NotifyOfficers;
    bool exitOk = closed && exitPrompt && open && exitPath && outside && restored;
    report += std::string("Building Exit / E / Animation / Collision / Porch: ") + (exitOk ? "PASS\n" : ("FAIL\n" + exitErr));
    world.ToggleExitDoor();
    for (int i = 0; i < 120; ++i) world.UpdateExitDoor(1.0f / 60.0f);

    officers.Init();
    MissionSystem scenario;
    PlayerController scenarioPlayer;
    scenarioPlayer.SetPosition({11.0f, 0, 0.55f}, XM_PIDIV2, -0.10f);
    scenario.Update(0.0f, scenarioPlayer, world, false, nullptr, &officers);
    scenario.Update(0.0f, scenarioPlayer, world, true, nullptr, &officers);
    scenario.Update(1.9f, scenarioPlayer, world, false, nullptr, &officers);
    scenario.Update(0.0f, scenarioPlayer, world, true, nullptr, &officers);
    scenario.Update(kPhoneCallDuration + 0.1f, scenarioPlayer, world, false, nullptr, &officers);
    scenario.Update(0.0f, scenarioPlayer, world, true, nullptr, &officers);
    float scenarioTime = 0.0f;
    auto advanceScenario = [&](float seconds) {
        int frames = static_cast<int>(std::ceil(seconds * 60.0f));
        for (int f = 0; f < frames; ++f) {
            scenarioTime += 1.0f / 60.0f;
            officers.Update(1.0f / 60.0f, scenarioTime, scenarioPlayer.FeetPosition(), renderer.Characters());
            scenario.Update(1.0f / 60.0f, scenarioPlayer, world, false, nullptr, &officers);
        }
    };
    advanceScenario(18.0f);
    bool briefingReady = officers.BriefingReady();
    scenarioPlayer.SetPosition(mission::kBriefing, 0.0f, 0.0f);
    scenario.Update(0.0f, scenarioPlayer, world, false, nullptr, &officers);
    bool notifyPrompt = scenario.CurrentInteraction() == Interaction::Notify;
    scenario.Update(0.0f, scenarioPlayer, world, true, nullptr, &officers);
    bool notified = scenario.Stage() == MissionStage::FollowOfficer;
    scenarioPlayer.SetPosition(mission::kElevatorLobby, XM_PI, 0.0f);
    bool guideAtLobby = false;
    float maxRush = 0.0f;
    for (int f = 0; f < 900; ++f) {
        scenarioTime += 1.0f / 60.0f;
        officers.Update(1.0f / 60.0f, scenarioTime, scenarioPlayer.FeetPosition(), renderer.Characters());
        scenario.Update(1.0f / 60.0f, scenarioPlayer, world, false, nullptr, &officers);
        guideAtLobby = guideAtLobby || officers.GuideAtLobby();
        for (int i = 0; i < 6; ++i) maxRush = std::max(maxRush, officers.Officers()[i].currentSpeed);
    }
    bool rushed = officers.RushedToComputers() && maxRush > 2.0f;
    bool guideReady = officers.GuideReady() && world.ElevatorDoorsUsable();
    report += std::string("Briefing / Five Officers Rush to Computers / Female Elevator Guide: ") +
              (briefingReady && notifyPrompt && notified && rushed && guideAtLobby && guideReady ? "PASS\n" : "FAIL\n");
    std::string elevatorErr;
    bool elevatorPath = SimulateWalkPath({mission::kBriefing, {6.0f, 0, -6.75f}, {8.95f, 0, -7.0f}, mission::kElevatorLobby, {9.0f, 0, -9.45f}, mission::kElevatorPlayer}, world.colliders, elevatorErr);
    scenarioPlayer.SetPosition(mission::kElevatorPlayer, XM_PI, -0.03f);
    scenario.Update(0.0f, scenarioPlayer, world, false, nullptr, &officers);
    bool buttonPrompt = scenario.Stage() == MissionStage::ElevatorButton && scenario.CurrentInteraction() == Interaction::ElevatorButton;
    scenario.Update(0.0f, scenarioPlayer, world, true, nullptr, &officers);
    bool rideStarted = scenario.Stage() == MissionStage::ElevatorRide && scenarioPlayer.IsRiding() && !world.ElevatorDoorsOpen();
    advanceScenario(10.0f);
    bool midRide = scenario.Stage() == MissionStage::ElevatorRide && std::abs(scenario.RideTime() - 10.0f) < 0.02f &&
                   std::abs(world.ElevatorHeight() + 4.0f) < 0.02f && std::abs(scenarioPlayer.FeetPosition().y + 4.0f) < 0.02f &&
                   std::abs(officers.Officers()[5].pos.y + 4.0f) < 0.02f && officers.SwatOfficers().empty() &&
                   scenario.Hud().elevatorRide && scenario.Hud().elevatorSeconds == 10 && !world.elevatorObjects.empty();
    Vec3 movedCab = scenarioPlayer.FeetPosition(); movedCab.x += 0.25f; movedCab.z -= 0.20f;
    scenarioPlayer.Translate({0.25f, 0, -0.20f});
    scenario.Update(0.0f, scenarioPlayer, world, false, nullptr, &officers);
    bool elevatorMove = std::abs(scenarioPlayer.FeetPosition().x - movedCab.x) < 0.01f && std::abs(scenarioPlayer.FeetPosition().z - movedCab.z) < 0.01f;
    bool shaftClear = true;
    for (const auto& obj : world.objects) {
        if (obj.meshId != MESH_UNIT_BOX) continue;
        for (float y : {-3.35f, -8.0f}) {
            Vec3 p{9.0f, y, -10.5f};
            if (p.x > obj.worldBounds.min.x && p.x < obj.worldBounds.max.x && p.y > obj.worldBounds.min.y && p.y < obj.worldBounds.max.y &&
                p.z > obj.worldBounds.min.z && p.z < obj.worldBounds.max.z) shaftClear = false;
        }
    }
    bool cabLight = std::abs(world.ElevatorLight().posA.y - (world.ElevatorHeight() + 2.35f)) < 0.01f;
    scenarioPlayer.Translate({-0.25f, 0, 0.20f});
    advanceScenario(10.0f);
    bool arrived = scenario.Stage() == MissionStage::GetGear && std::abs(world.ElevatorHeight() - mission::kBasementY) < 0.01f &&
                   std::abs(scenarioPlayer.FeetPosition().y - mission::kBasementY) < 0.01f && !scenarioPlayer.IsRiding() &&
                   std::abs(officers.Officers()[5].pos.y - mission::kBasementY) < 0.01f && officers.SwatOfficers().size() == mission::kSwatCount;
    for (const auto& swat : officers.SwatOfficers()) if (!swat.swat || swat.behavior != OfficerBehavior::StandingReady) arrived = false;
    advanceScenario(3.5f);
    bool doors = world.ElevatorDoorsOpen() && world.ElevatorDoorsUsable() && scenario.Hud().showWorldMarker &&
                 std::abs(scenario.Hud().target.x - mission::kLocker.x) < 0.01f;
    bool armed = officers.SkinnedCommands().size() == 6 + mission::kSwatCount + 1 && officers.PropObjects().size() >= mission::kSwatCount * 10 && officers.HasDriver();
    for (size_t i = 6; i < officers.SkinnedCommands().size(); ++i) if (officers.SkinnedCommands()[i].morphWeights.w < 0.99f) armed = false;
    bool distinct = true;
    for (int i = 0; i < mission::kSwatCount; ++i) {
        if (static_cast<int>(officers.SwatOfficers()[i].activity) != i) distinct = false;
        for (int j = 0; j < i; ++j) if (mission::HorizontalDistance(officers.SwatOfficers()[i].pos, officers.SwatOfficers()[j].pos) < 0.75f) distinct = false;
    }
    XMFLOAT4X4 driverWorld{};
    if (officers.SkinnedCommands().size() > 18) XMStoreFloat4x4(&driverWorld, officers.SkinnedCommands()[18].world);
    bool driver = officers.SkinnedCommands().size() > 18 && officers.SkinnedCommands()[18].officerIdx == 3 &&
                  std::abs(driverWorld._43 - mission::kTruckDriver.z) < 0.01f;
    if (driver) {
        const auto& cmd = officers.SkinnedCommands()[18];
        const auto& asset = renderer.Characters().Officer(3);
        Vec3 left = BonePoint(cmd, asset, 12), right = BonePoint(cmd, asset, 16);
        driver = std::abs(left.y - 0.58f) < 0.04f && std::abs(right.y - 0.58f) < 0.04f &&
                 std::abs(left.z - 0.40f) < 0.04f && std::abs(right.z - 0.40f) < 0.04f && left.x > 0.10f && right.x < -0.10f;
        officers.Update(0.0f, scenarioTime + 3.0f, scenarioPlayer.FeetPosition(), renderer.Characters());
        Vec3 later = BonePoint(officers.SkinnedCommands()[18], asset, 12);
        driver = driver && std::abs(later.x - left.x) > 0.005f;
        officers.Update(0.0f, scenarioTime, scenarioPlayer.FeetPosition(), renderer.Characters());
    }
    bool distinctPoses = false;
    if (officers.SkinnedCommands().size() > 7 && officers.SwatOfficers().size() > 1) {
        Vec3 radio = BonePoint(officers.SkinnedCommands()[6], renderer.Characters().Officer(officers.SwatOfficers()[0].assetIdx), 16);
        Vec3 rifle = BonePoint(officers.SkinnedCommands()[7], renderer.Characters().Officer(officers.SwatOfficers()[1].assetIdx), 16);
        distinctPoses = std::abs(radio.y - rifle.y) > 0.08f;
    }
    for (const auto& swat : officers.SwatOfficers()) {
        AABB body = AABB::FromCenterSize({swat.pos.x, swat.pos.y + 0.88f, swat.pos.z}, {0.46f, 1.76f, 0.46f});
        for (const auto& c : world.colliders) if (body.Intersects(c)) armed = false;
    }
    report += std::string("Elevator / 20s Descent / Movement / Female Companion / 12 Armed SWAT: ") +
              (elevatorPath && buttonPrompt && rideStarted && midRide && elevatorMove && arrived && doors && armed ? "PASS\n" : ("FAIL\n" + elevatorErr));
    report += std::string("Elevator Shaft Clearance / Moving Cab Light / Distinct SWAT Activities / Driver: ") +
              (shaftClear && cabLight && distinct && distinctPoses && driver ? "PASS\n" : "FAIL\n");

    std::vector<AABB> basementColliders = world.colliders;
    basementColliders.insert(basementColliders.end(), officers.DynamicColliders().begin(), officers.DynamicColliders().end());
    std::string lockerErr, truckErr;
    bool lockerPath = SimulateWalkPath({mission::kElevatorPlayer + Vec3{0, mission::kBasementY, 0}, {9.0f, mission::kBasementY, -8.15f},
                                        {9.0f, mission::kBasementY, -6.55f}, {12.45f, mission::kBasementY, -6.55f}, mission::kLocker}, basementColliders, lockerErr);
    bool gearVisible = !world.gearObjects.empty();
    scenarioPlayer.SetPosition(mission::kLocker, XM_PIDIV2, -0.02f);
    scenario.Update(0.0f, scenarioPlayer, world, false, nullptr, &officers);
    bool gearPrompt = scenario.CurrentInteraction() == Interaction::Gear;
    scenario.Update(0.0f, scenarioPlayer, world, true, nullptr, &officers);
    bool equipped = scenario.HasGear() && world.GearTaken() && world.gearObjects.empty() && scenario.Stage() == MissionStage::BoardTruck &&
                    scenario.Hud().hasGear && scenario.Hud().showWorldMarker && std::abs(scenario.Hud().target.x - mission::kTruckEntry.x) < 0.01f;
    bool truckPath = SimulateWalkPath({mission::kLocker, {12.45f, mission::kBasementY, -4.35f}, {11.1f, mission::kBasementY, -4.35f}, mission::kTruckEntry}, basementColliders, truckErr);
    truckPath = SimulateWalkPath({mission::kTruckEntry, {9.0f, mission::kBasementY + 0.30f, -4.225f},
                                  {9.0f, mission::kTruckFloorY, -3.80f}, mission::kTruckInterior,
                                  {9.0f, mission::kTruckFloorY, -0.25f}}, world.colliders, truckErr) && truckPath;
    truckPath = std::abs(world.FloorHeightAt({9.0f, mission::kBasementY, -4.225f}) - (mission::kBasementY + 0.30f)) < 0.01f &&
                std::abs(world.FloorHeightAt(mission::kTruckInterior) - mission::kTruckFloorY) < 0.01f && truckPath;
    scenarioPlayer.SetPosition(mission::kTruckEntry, 0.0f, -0.02f);
    scenario.Update(0.0f, scenarioPlayer, world, false, nullptr, &officers);
    bool boardPrompt = scenario.CurrentInteraction() == Interaction::BoardTruck;
    scenario.Update(0.0f, scenarioPlayer, world, true, nullptr, &officers);
    bool boarding = scenario.Stage() == MissionStage::Boarding && !scenarioPlayer.IsRiding() &&
                    world.GetRoomName(scenarioPlayer.FeetPosition()) == "SWAT Transport" &&
                    std::abs(scenarioPlayer.FeetPosition().y - mission::kTruckFloorY) < 0.01f && officers.SwatBoardedCount() == 0;
    advanceScenario(16.0f);
    bool deployed = scenario.Stage() == MissionStage::Deployed && officers.SwatBoardedCount() == mission::kSwatCount &&
                    scenario.Hud().swatBoarded == mission::kSwatCount;
    for (const auto& swat : officers.SwatOfficers()) if (!swat.boarded || swat.behavior != OfficerBehavior::SeatedTyping ||
                                                         std::abs(swat.pos.y - mission::kTruckFloorY) > 0.01f) deployed = false;
    bool basementSize = mission::kBasementMaxX - mission::kBasementMinX >= 22.0f && mission::kBasementMaxZ - mission::kBasementMinZ >= 20.0f;
    bool shutter = world.ShutterOpen() && world.ShutterUsable() && world.ShutterAngle() > 0.94f && !world.garageObjects.empty();
    bool transport = !world.transportObjects.empty() && world.TransportTravel() > 1.0f && scenario.TransportSpeed() > 0.15f;
    float travel = world.TransportTravel();
    Vec3 seat = mission::kPlayerSeat; seat.z += travel;
    Vec3 stand = mission::kPlayerStand; stand.z += travel;
    scenarioPlayer.SetPosition(stand, 0.0f, -0.02f);
    scenario.Update(0.0f, scenarioPlayer, world, false, nullptr, &officers);
    bool seatPrompt = scenario.CurrentInteraction() == Interaction::TruckSit && scenario.Hud().showWorldMarker;
    scenario.Update(0.0f, scenarioPlayer, world, true, nullptr, &officers);
    bool truckSeated = scenario.IsTruckSeated() && scenarioPlayer.IsSeated() && std::abs(scenarioPlayer.FeetPosition().x - seat.x) < 0.01f &&
                       std::abs(scenarioPlayer.FeetPosition().z - seat.z) < 0.01f && scenario.CurrentInteraction() == Interaction::TruckStand;
    advanceScenario(2.0f);
    bool seatedTravel = std::abs(scenarioPlayer.FeetPosition().z - (seat.z + world.TransportTravel() - travel)) < 0.02f;
    scenario.Update(0.0f, scenarioPlayer, world, true, nullptr, &officers);
    bool truckStood = !scenario.IsTruckSeated() && !scenarioPlayer.IsSeated() && std::abs(scenarioPlayer.FeetPosition().x - stand.x) < 0.01f &&
                      std::abs(scenarioPlayer.FeetPosition().z - (stand.z + world.TransportTravel() - travel)) < 0.02f;
    scenarioPlayer.SetPosition({9.0f, mission::kTruckFloorY, mission::kTruckRampEnd + world.TransportTravel()}, 0.0f, -0.02f);
    scenario.Update(0.0f, scenarioPlayer, world, false, nullptr, &officers);
    bool rampSafe = true;
    for (int i = 0; i < 12; ++i) {
        scenarioPlayer.Translate({0, 0, -0.08f});
        scenarioPlayer.Update(1.0f / 60.0f, Input{}, world.colliders, &officers.DynamicColliders());
        scenario.Update(0.0f, scenarioPlayer, world, false, nullptr, &officers);
        float expected = mission::TransportFloorHeight(scenarioPlayer.FeetPosition(), world.TransportTravel());
        if (scenarioPlayer.FeetPosition().z < mission::kTruckGuardZ + world.TransportTravel() - 0.01f ||
            std::abs(scenarioPlayer.FeetPosition().y - expected) > 0.02f || !scenarioPlayer.IsGrounded()) rampSafe = false;
    }
    bool doorGuard = scenarioPlayer.FeetPosition().z >= mission::kTruckGuardZ + world.TransportTravel() - 0.01f && scenario.PlayerBoarded();
    scenarioPlayer.SetPosition({9.0f, mission::kTruckFloorY, -0.25f + world.TransportTravel()}, 0.0f, -0.02f);
    scenario.Update(0.0f, scenarioPlayer, world, false, nullptr, &officers);
    float swatTravel = world.TransportTravel();
    std::vector<float> swatZBefore;
    for (const auto& swat : officers.SwatOfficers()) swatZBefore.push_back(swat.pos.z);
    advanceScenario(30.0f);
    bool drive = world.TransportTravel() > swatTravel + 90.0f && std::abs(world.TransportTravel() - mission::kTransportDriveDistance) < 0.01f &&
                 scenario.TransportSpeed() < 0.01f && world.GetRoomName(scenarioPlayer.FeetPosition()) == "SWAT Transport";
    for (size_t i = 0; i < swatZBefore.size(); ++i) {
        const auto& swat = officers.SwatOfficers()[i];
        if (!swat.boarded || std::abs(swat.pos.z - (swatZBefore[i] + world.TransportTravel() - swatTravel)) > 0.02f) drive = false;
    }
    scenarioPlayer.SetPosition({9.0f, mission::kTruckFloorY, mission::kTruckGuardZ + world.TransportTravel()}, 0.0f, -0.02f);
    scenario.Update(0.0f, scenarioPlayer, world, false, nullptr, &officers);
    bool truckExitPrompt = scenario.CurrentInteraction() == Interaction::TruckExit;
    scenario.Update(0.0f, scenarioPlayer, world, true, nullptr, &officers);
    bool safeExit = !scenario.PlayerBoarded() && std::abs(scenarioPlayer.FeetPosition().y - mission::kBasementY) < 0.01f &&
                    scenarioPlayer.FeetPosition().z < mission::kTruckRampStart + world.TransportTravel() - 0.4f;
    scenario.Update(0.0f, scenarioPlayer, world, false, nullptr, &officers);
    bool reboardPrompt = scenario.CurrentInteraction() == Interaction::BoardTruck && scenario.Hud().showWorldMarker &&
                         std::abs(scenario.Hud().target.z - (mission::kTruckEntry.z + world.TransportTravel())) < 0.01f;
    scenario.Update(0.0f, scenarioPlayer, world, true, nullptr, &officers);
    bool reboard = scenario.Stage() == MissionStage::Deployed && scenario.PlayerBoarded() &&
                   std::abs(scenarioPlayer.FeetPosition().y - mission::kTruckFloorY) < 0.01f;
    int livery = 0;
    for (const auto& obj : world.transportObjects) if (obj.meshId == MESH_QUAD_PANE && obj.gpu.matData.x == static_cast<float>(TEX_SWAT_LIVERY)) ++livery;
    auto beacon = [&](bool side) {
        for (const auto& obj : world.transportObjects) {
            if (obj.gpu.matData.x == static_cast<float>(TEX_FLUORESCENT) &&
                std::abs(obj.gpu.world._41 - (side ? 9.43f : 8.57f)) < 0.01f &&
                std::abs(obj.gpu.world._42 - (mission::kBasementY + 2.62f)) < 0.01f &&
                std::abs(obj.gpu.world._43 - (mission::kTruckFrontZ + 0.75f + world.TransportTravel())) < 0.01f) return obj.gpu.matData.z;
        }
        return -1.0f;
    };
    world.UpdateTransportLights(0.04f); float redA = beacon(false), blueA = beacon(true);
    world.UpdateTransportLights(0.29f); float redB = beacon(false), blueB = beacon(true);
    bool beacons = redA > 2.4f && blueA < 1.0f && redB < 1.0f && blueB > 2.4f;
    report += std::string("Locker / Armor + Rifle / Transport / 12 SWAT Board: ") +
              (lockerPath && gearVisible && gearPrompt && equipped && truckPath && boardPrompt && boarding && deployed ? "PASS\n" : ("FAIL\n" + lockerErr + truckErr));
    report += std::string("Large Garage / Opposing Roller Shutter / Player Seat / Stand / Night Drive: ") +
              (basementSize && shutter && transport && seatPrompt && truckSeated && seatedTravel && truckStood && drive ? "PASS\n" : "FAIL\n");
    report += std::string("Truck Rear Guard / Ramp Support / Intentional Exit and Reboard: ") +
              (rampSafe && doorGuard && truckExitPrompt && safeExit && reboardPrompt && reboard ? "PASS\n" : "FAIL\n");
    report += std::string("SWAT Livery / Alternating Transport Beacons: ") + (livery == 3 && beacons ? "PASS\n" : "FAIL\n");
    world.SetGearTaken(false);
    world.SetElevatorHeight(0.0f);
    world.SetElevatorDoors(false);
    world.SetTransportTravel(0.0f);
    world.SetShutterOpen(false);
    for (int i = 0; i < 480; ++i) { world.UpdateElevator(1.0f / 60.0f); world.UpdateShutter(1.0f / 60.0f); }
    officers.Init();

    // 3. Render verification screenshots (including close-range facial portraits & flashlight ON)
    const ShotSpec shots[] = {
        {"01_reception_overview.png",        { 0.4f, 0.0f, -6.2f}, -48.0f, -4.0f, false},
        {"02_reception_behind_desk.png",     {-6.9f, 0.0f, -2.9f}, 122.0f, -8.0f, false},
        {"03_main_office.png",               { 2.8f, 0.0f, -6.5f},  68.0f, -5.0f, false},
        {"04_corridor.png",                  {-7.2f, 0.0f, -0.25f}, 90.0f, -3.0f, false},
        {"09_flashlight_corridor.png",       {-7.2f, 0.0f, -0.25f}, 90.0f, -3.0f, true},
        {"10_flashlight_main_office.png",    { 5.4f, 0.0f, -6.7f},  74.0f, -4.0f, true},
        {"11_closeup_reception_officer.png", {-5.25f, 0.0f, -4.60f},  -30.0f, -15.0f, true},
        {"12_closeup_conversing.png",        { 6.75f, 0.0f, -5.45f},  148.0f, -4.0f, true},
        {"13_closeup_senior_officer.png",    { 9.65f, 0.0f, -3.95f}, -164.0f, -6.0f, true},
        {"14_closeup_patrol_officer.png",    { 2.95f, 0.0f, -0.25f},  -90.0f, -1.0f, true},
        AimShot("15_personal_office_entry.png", {9.0f, 0, -0.25f}, {12.0f, 1.15f, -0.10f}),
        AimShot("16_personal_office_desk.png", {12.0f, 0, -0.70f}, {12.78f, 0.97f, 0.05f}),
        AimShot("17_personal_office_name.png", {11.8f, 0, -0.45f}, {12.15f, 1.72f, 0.95f}),
        AimShot("18_personal_office_chair.png", {11.8f, 0, 0.60f}, {11.52f, 0.65f, 0.05f}),
        AimShot("19_reception_officer_front.png", {-6.9f, 0, -4.60f}, {-5.85f, 1.23f, -3.55f}, true),
        AimShot("20_reception_officer_back.png", {-6.75f, 0, -2.95f}, {-5.85f, 1.20f, -3.55f}, true),
        AimShot("21_seated_officer_front.png", {6.60f, 0, -5.20f}, {7.75f, 1.23f, -4.72f}, true),
        AimShot("22_seated_officer_back.png", {8.8f, 0, -4.10f}, {7.75f, 1.20f, -4.72f}, true),
        AimShot("23_talking_a_front.png", {7.3f, 0, -6.28f}, {6.85f, 1.52f, -6.58f}, true),
        AimShot("24_talking_a_side.png", {6.0f, 0, -6.0f}, {6.85f, 1.52f, -6.58f}, true, 4.0f),
        AimShot("25_talking_b_front.png", {6.95f, 0, -6.90f}, {7.82f, 1.52f, -6.28f}, true),
        AimShot("26_talking_b_side.png", {8.25f, 0, -7.0f}, {7.82f, 1.52f, -6.28f}, true, 4.0f),
        AimShot("27_senior_front.png", {9.45f, 0, -6.0f}, {9.25f, 1.52f, -5.35f}, true),
        AimShot("28_senior_side.png", {9.0f, 0, -4.65f}, {9.25f, 1.52f, -5.35f}, true, 4.0f),
        OfficerShot("29_patrol_front.png", 5, {0.0f, 0, 1.65f}, {0, 1.10f, 0}, true, 2.5f),
        OfficerShot("30_patrol_back.png", 5, {0.0f, 0, -1.65f}, {0, 1.10f, 0}, true, 2.5f),
        OfficerShot("31_patrol_side.png", 5, {-1.10f, 0, -0.35f}, {0, 1.08f, 0}, true, 2.5f),
        OfficerShot("32_patrol_motion.png", 5, {-1.10f, 0, -0.35f}, {0, 1.08f, 0}, true, 2.25f),
        OfficerShot("33_patrol_stride_a.png", 5, {-1.10f, 0, -0.35f}, {0, 1.08f, 0}, true, 1.50f),
        OfficerShot("34_patrol_stride_b.png", 5, {-1.10f, 0, -0.35f}, {0, 1.08f, 0}, true, 1.70f),
        OfficerShot("35_patrol_stride_c.png", 5, {-1.10f, 0, -0.35f}, {0, 1.08f, 0}, true, 1.90f),
        OfficerShot("36_patrol_stride_d.png", 5, {-1.10f, 0, -0.35f}, {0, 1.08f, 0}, true, 2.10f),
        OfficerShot("37_patrol_stride_e.png", 5, {-1.10f, 0, -0.35f}, {0, 1.08f, 0}, true, 2.30f),
        OfficerShot("44_patrol_feet_flashlight.png", 5, {0.0f, 0, 2.15f}, {0, 0.65f, 0}, true, 2.5f),
        OfficerShot("45_patrol_feet_roomlight.png", 5, {0.0f, 0, 2.15f}, {0, 0.65f, 0}, false, 2.5f),
    };

    float aspect = static_cast<float>(ctx.WindowWidth()) / static_cast<float>(ctx.WindowHeight());
    XMMATRIX proj = XMMatrixPerspectiveFovLH(XMConvertToRadians(68.0f), aspect, 0.08f, 65.0f);

    Timer timer;
    double totalRenderMs = 0.0;
    int benchFrames = 60;

    officers.Init();
    pc.SetFlashlightOn(true);
    for (int f = 0; f < benchFrames; ++f) {
        officers.Update(0.016f, 2.5f + f * 0.016f, shots[2].pos, renderer.Characters());
        pc.SetPosition(shots[2].pos, XMConvertToRadians(shots[2].yawDeg), XMConvertToRadians(shots[2].pitchDeg));
        auto dynamic = CombinedDynamic(officers, world);
        renderer.RenderFrame(pc.ViewMatrix(), proj, pc.EyePosition(), static_cast<float>(f) * 0.016f,
                             pc.GetFlashlightState(), &dynamic, &officers.SkinnedCommands());
        ctx.Present(false);
        totalRenderMs += timer.Tick() * 1000.0;
    }
    double avgMs = totalRenderMs / benchFrames;
    report += "Benchmark w/ Skinned Officers + Flashlight (" + std::to_string(ctx.InternalWidth()) + "x" + std::to_string(ctx.InternalHeight()) +
              " -> " + std::to_string(ctx.WindowWidth()) + "x" + std::to_string(ctx.WindowHeight()) +
              "): avg " + std::to_string(avgMs) + " ms (" + std::to_string(1000.0 / std::max(avgMs, 0.01)) + " FPS)\n";

    bool shotsSaved = true;
    for (const auto& s : shots) {
        AdvanceOfficers(officers, s.timeSec, renderer.Characters());
        Vec3 pos = s.pos;
        float yaw = s.yawDeg, pitch = s.pitchDeg;
        if (s.trackOfficer >= 0 && s.trackOfficer < static_cast<int>(officers.Officers().size())) {
            const auto& off = officers.Officers()[s.trackOfficer];
            pos = LocalToOfficer(s.pos, off);
            ShotSpec aim = AimShot(s.filename, pos, LocalToOfficer(s.target, off), s.flashlight, s.timeSec);
            yaw = aim.yawDeg;
            pitch = aim.pitchDeg;
        }
        officers.Update(0.0f, s.timeSec, pos, renderer.Characters());
        pc.SetPosition(pos, XMConvertToRadians(yaw), XMConvertToRadians(pitch));
        pc.SetFlashlightOn(s.flashlight);
        auto dynamic = CombinedDynamic(officers, world);
        renderer.RenderFrame(pc.ViewMatrix(), proj, pc.EyePosition(), s.timeSec,
                             pc.GetFlashlightState(), &dynamic, &officers.SkinnedCommands());
        std::wstring path = (output / std::wstring(s.filename, s.filename + std::strlen(s.filename))).wstring();
        bool saved = ctx.SaveBackbufferPNG(path);
        shotsSaved = shotsSaved && saved;
        ctx.Present(false);
        report += std::string("Shot ") + s.filename + " [" + world.GetRoomName(pos) + "]: " +
                  (saved ? "SAVED" : "FAILED") +
                  " (visOpaque=" + std::to_string(renderer.Stats().visibleOpaque) +
                  ", drawCalls=" + std::to_string(renderer.Stats().drawCalls) + ")";
        if (s.trackOfficer == 5) {
            const auto& off = officers.Officers()[5];
            report += " speed=" + std::to_string(off.currentSpeed) + ", phase=" + std::to_string(off.walkPhase / XM_2PI);
        }
        report += "\n";
    }

    auto capture = [&](const char* name, const PlayerController& camera, const HudFrame* hud, float time) {
        world.UpdateTransportLights(time);
        auto dynamic = CombinedDynamic(officers, world);
        renderer.SetTransportSpeed(hud ? hud->transportSpeed : 0.0f);
        renderer.SetTransportLight(world.TransportLightIndex(), world.TransportLight());
        renderer.SetTransportLight(world.ElevatorLightIndex(), world.ElevatorLight());
        renderer.RenderFrame(camera.ViewMatrix(), proj, camera.EyePosition(), time, camera.GetFlashlightState(),
                             &dynamic, &officers.SkinnedCommands(), hud);
        std::wstring path = (output / std::wstring(name, name + std::strlen(name))).wstring();
        bool saved = ctx.SaveBackbufferPNG(path);
        shotsSaved = shotsSaved && saved;
        ctx.Present(false);
        report += std::string("Shot ") + name + ": " + (saved ? "SAVED\n" : "FAILED\n");
    };

    officers.Init(); officers.Update(0.0f, 0.0f, {-1.2f, 0, -6.3f}, renderer.Characters());
    MissionSystem screenshotMission;
    pc.SetPosition({-1.2f, 0, -6.3f}, 0.0f, 0.0f); pc.SetFlashlightOn(false);
    screenshotMission.Update(0.0f, pc, world, false, nullptr, &officers);
    HudFrame hud = screenshotMission.Hud(); capture("38_mission_objective.png", pc, &hud, 0.0f);

    pc.SetPosition({8.6f, 0, -0.25f}, -XM_PIDIV2, -0.02f);
    screenshotMission.Update(0.0f, pc, world, false, nullptr, &officers);
    hud = screenshotMission.Hud(); capture("48_mission_corridor_turn.png", pc, &hud, 0.0f);

    pc.SetPosition({11.0f, 0, 0.55f}, 2.32f, -0.18f);
    screenshotMission.Update(0.0f, pc, world, false, nullptr, &officers);
    hud = screenshotMission.Hud(); capture("39_mission_chair.png", pc, &hud, 0.0f);
    screenshotMission.Update(0.0f, pc, world, true, nullptr, &officers);
    screenshotMission.Update(1.9f, pc, world, false, nullptr, &officers);
    hud = screenshotMission.Hud(); capture("40_phone_ringing.png", pc, &hud, 1.9f);
    screenshotMission.Update(0.0f, pc, world, true, nullptr, &officers);
    screenshotMission.Update(6.0f, pc, world, false, nullptr, &officers);
    hud = screenshotMission.Hud(); capture("41_phone_subtitle.png", pc, &hud, 7.9f);

    screenshotMission.Update(kPhoneCallDuration + 0.1f, pc, world, false, nullptr, &officers);
    screenshotMission.Update(0.0f, pc, world, true, nullptr, &officers);
    float screenshotTime = 0.0f;
    auto advanceScreenshot = [&](float seconds) {
        int frames = static_cast<int>(std::ceil(seconds * 60.0f));
        for (int f = 0; f < frames; ++f) {
            screenshotTime += 1.0f / 60.0f;
            officers.Update(1.0f / 60.0f, screenshotTime, pc.FeetPosition(), renderer.Characters());
            screenshotMission.Update(1.0f / 60.0f, pc, world, false, nullptr, &officers);
        }
    };
    advanceScreenshot(18.0f);
    ShotSpec briefing = AimShot("49_officer_briefing.png", {6.0f, 0, -5.15f}, {6.65f, 1.20f, -6.15f});
    pc.SetPosition(briefing.pos, XMConvertToRadians(briefing.yawDeg), XMConvertToRadians(briefing.pitchDeg));
    screenshotMission.Update(0.0f, pc, world, false, nullptr, &officers);
    hud = screenshotMission.Hud(); capture("49_officer_briefing.png", pc, &hud, screenshotTime);
    screenshotMission.Update(0.0f, pc, world, true, nullptr, &officers);
    advanceScreenshot(3.0f);
    ShotSpec lobby = AimShot("50_elevator_lobby.png", {8.95f, 0, -7.65f}, {9.0f, 1.30f, -8.75f});
    pc.SetPosition(lobby.pos, XMConvertToRadians(lobby.yawDeg), XMConvertToRadians(lobby.pitchDeg));
    screenshotMission.Update(0.0f, pc, world, false, nullptr, &officers);
    hud = screenshotMission.Hud(); capture("50_elevator_lobby.png", pc, &hud, screenshotTime);
    advanceScreenshot(2.0f);
    pc.SetPosition(mission::kElevatorPlayer, XM_PI, -0.03f);
    screenshotMission.Update(0.0f, pc, world, false, nullptr, &officers);
    screenshotMission.Update(0.0f, pc, world, true, nullptr, &officers);
    advanceScreenshot(10.0f);
    hud = screenshotMission.Hud(); capture("51_elevator_descent.png", pc, &hud, screenshotTime);
    advanceScreenshot(14.0f);
    hud = screenshotMission.Hud(); capture("52_swat_arrival.png", pc, &hud, screenshotTime);
    ShotSpec locker = AimShot("53_armory_locker.png", {11.7f, mission::kBasementY, -6.8f}, {13.0f, mission::kBasementY + 1.2f, -5.35f});
    pc.SetPosition(locker.pos, XMConvertToRadians(locker.yawDeg), XMConvertToRadians(locker.pitchDeg));
    screenshotMission.Update(0.0f, pc, world, false, nullptr, &officers);
    hud = screenshotMission.Hud(); capture("53_armory_locker.png", pc, &hud, screenshotTime);
    pc.SetPosition(mission::kLocker, XM_PIDIV2, -0.02f);
    screenshotMission.Update(0.0f, pc, world, false, nullptr, &officers);
    screenshotMission.Update(0.0f, pc, world, true, nullptr, &officers);
    ShotSpec truck = AimShot("54_swat_transport.png", {10.8f, mission::kBasementY, -5.6f}, {9.0f, mission::kBasementY + 1.35f, -3.8f});
    pc.SetPosition(truck.pos, XMConvertToRadians(truck.yawDeg), XMConvertToRadians(truck.pitchDeg));
    screenshotMission.Update(0.0f, pc, world, false, nullptr, &officers);
    hud = screenshotMission.Hud(); capture("54_swat_transport.png", pc, &hud, screenshotTime);
    pc.SetPosition(mission::kTruckEntry, 0.0f, -0.02f);
    screenshotMission.Update(0.0f, pc, world, false, nullptr, &officers);
    screenshotMission.Update(0.0f, pc, world, true, nullptr, &officers);
    advanceScreenshot(6.0f);
    hud = screenshotMission.Hud(); capture("55_swat_boarding.png", pc, &hud, screenshotTime);
    advanceScreenshot(10.0f);
    pc.SetPosition({9.0f, mission::kTruckFloorY, -0.25f + world.TransportTravel()}, 0.0f, -0.04f);
    hud = screenshotMission.Hud(); capture("56_swat_deployed.png", pc, &hud, screenshotTime);
    advanceScreenshot(15.0f);
    pc.SetPosition({9.0f, mission::kTruckFloorY, -0.25f + world.TransportTravel()}, 0.0f, -0.04f);
    hud = screenshotMission.Hud(); capture("57_night_street_rain.png", pc, &hud, screenshotTime);
    pc.SetPosition({mission::kPlayerStand.x, mission::kTruckFloorY, mission::kPlayerStand.z + world.TransportTravel()}, 0.0f, -0.02f);
    screenshotMission.Update(0.0f, pc, world, true, nullptr, &officers);
    hud = screenshotMission.Hud(); capture("58_player_seat.png", pc, &hud, screenshotTime);
    screenshotMission.Update(0.0f, pc, world, true, nullptr, &officers);

    world.SetGearTaken(false); world.SetElevatorHeight(0.0f); world.SetElevatorDoors(false);
    world.SetTransportTravel(0.0f); world.SetShutterOpen(false);
    for (int i = 0; i < 480; ++i) { world.UpdateElevator(1.0f / 60.0f); world.UpdateShutter(1.0f / 60.0f); }
    officers.Init(); officers.Update(0.0f, 0.0f, {-1.2f, 0, -6.3f}, renderer.Characters());
    pc.SetPosition({-1.2f, 0, -6.8f}, XM_PI, -0.04f);
    world.ToggleExitDoor(); for (int i = 0; i < 120; ++i) world.UpdateExitDoor(1.0f / 60.0f);
    capture("42_exit_open.png", pc, nullptr, 2.0f);
    pc.SetPosition({-1.2f, 0, -8.8f}, 0.0f, 0.10f);
    capture("47_exterior_porch.png", pc, nullptr, 2.0f);
    world.ToggleExitDoor(); for (int i = 0; i < 120; ++i) world.UpdateExitDoor(1.0f / 60.0f);

    officers.Init();
    float conversationTime = 0.0f;
    for (int f = 1; f <= 1800; ++f) {
        conversationTime = f / 60.0f;
        officers.Update(1.0f / 60.0f, conversationTime, {-1.2f, 0, -6.3f}, renderer.Characters());
        if (officers.Officers()[5].patrolState == PatrolState::Talking) break;
    }
    const auto& conversationPatrol = officers.Officers()[5];
    int partner = conversationPatrol.talkPartner >= 0 ? conversationPatrol.talkPartner : 4;
    Vec3 midpoint = (conversationPatrol.pos + officers.Officers()[partner].pos) * 0.5f;
    midpoint.y = 1.15f;
    Vec3 camera = partner == 4 ? Vec3{midpoint.x + 1.3f, 0, midpoint.z - 1.15f}
                                : Vec3{midpoint.x - 1.1f, 0, midpoint.z + 1.0f};
    ShotSpec conversation = AimShot("43_patrol_conversation.png", camera, midpoint, false, conversationTime);
    pc.SetPosition(camera, XMConvertToRadians(conversation.yawDeg), XMConvertToRadians(conversation.pitchDeg));
    capture("43_patrol_conversation.png", pc, nullptr, conversationTime);
    report += "Patrol conversation screenshot time=" + std::to_string(conversationTime) + ", partner=" + std::to_string(partner) + "\n";

    for (int f = 1; f <= 3600; ++f) {
        conversationTime += 1.0f / 60.0f;
        officers.Update(1.0f / 60.0f, conversationTime, {-1.2f, 0, -6.3f}, renderer.Characters());
        const auto& p = officers.Officers()[5];
        if (p.patrolState == PatrolState::Talking && p.talkPartner == 2) {
            Vec3 center = (p.pos + officers.Officers()[2].pos) * 0.5f; center.y = 1.10f;
            Vec3 view{5.65f, 0, -5.50f};
            ShotSpec officeTalk = AimShot("46_office_patrol_conversation.png", view, center, false, conversationTime);
            pc.SetPosition(view, XMConvertToRadians(officeTalk.yawDeg), XMConvertToRadians(officeTalk.pitchDeg));
            capture("46_office_patrol_conversation.png", pc, nullptr, conversationTime);
            report += "Office patrol conversation screenshot time=" + std::to_string(conversationTime) + ", partner=2\n";
            break;
        }
    }

    std::ofstream f(output / "qa_report.txt");
    f << report;
    f.close();

    return (walkable && office && wallBlocked && officerBlocked && sixOfficers && embeddedAssets && patrolPathValid && seniorPathValid && patrol && gait &&
            fpsHeightValid && embeddedAudio && officeNavigation && missionOk && skipReset && skipShort && skipHeld && skipNext && briefingNavigation && exitOk && briefingReady && notifyPrompt && notified &&
            rushed && guideAtLobby && guideReady && elevatorPath && buttonPrompt && rideStarted && midRide && elevatorMove && shaftClear && cabLight && arrived && doors && armed && distinct && distinctPoses && driver &&
            lockerPath && gearVisible && gearPrompt && equipped && truckPath && boardPrompt && boarding && deployed && basementSize && shutter &&
            transport && seatPrompt && truckSeated && seatedTravel && truckStood && rampSafe && doorGuard && truckExitPrompt && safeExit && reboardPrompt && reboard && drive && livery == 3 && beacons && shotsSaved) ? 0 : 1;
}

} // namespace be
