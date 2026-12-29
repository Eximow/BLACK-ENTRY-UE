#include "game/Mission.h"
#include "audio/PhoneCall.h"
#include "npc/PoliceOfficers.h"
#include <algorithm>
#include <cmath>

namespace be {
namespace {

bool NearAndFacing(const PlayerController& player, const Vec3& target, float range) {
    Vec3 p = player.FeetPosition();
    Vec3 d = target - p; d.y = 0.0f;
    float dist = Length(d);
    if (dist > range) return false;
    if (dist < 0.95f) return true;
    Vec3 fwd{std::sin(player.Yaw()), 0.0f, std::cos(player.Yaw())};
    return Dot(Normalize(d), fwd) > 0.15f;
}

bool NearChair(const PlayerController& player, const StationWorld& world) {
    return world.GetRoomName(player.FeetPosition()) == "Personal Office" && NearAndFacing(player, mission::kChair, 1.55f);
}

bool NearPhone(const PlayerController& player, const StationWorld& world) {
    return player.IsSeated() || (world.GetRoomName(player.FeetPosition()) == "Personal Office" && NearAndFacing(player, mission::kPhone, 1.45f));
}

bool NearExit(const PlayerController& player) {
    Vec3 p = player.FeetPosition();
    return p.y > -1.0f && std::abs(p.x - mission::kExit.x) < 1.10f && NearAndFacing(player, mission::kExit, 1.65f);
}

float RideHeight(float time) {
    float t = Clamp((time - 1.0f) / (mission::kElevatorRideDuration - 2.0f), 0.0f, 1.0f);
    float eased = t * t * (3.0f - 2.0f * t);
    return mission::kBasementY * eased;
}

} // namespace

void MissionSystem::SetTarget(HudFrame& hud, const Vec3& target, bool visible) {
    hud.showGoal = true;
    hud.target = target;
    hud.waypoint = target;
    if (target.y > -1.0f && target.y < 0.5f) hud.waypoint.y = 1.10f;
    if (target.y < -1.0f && target.y < mission::kBasementY + 0.5f) hud.waypoint.y = mission::kBasementY + 1.10f;
    hud.distance = mission::HorizontalDistance(hud.playerPos, target);
    hud.showWorldMarker = visible;
}

void MissionSystem::FinishCall(PlayerController& player, AudioEngine* audio, OfficerSystem* officers) {
    if (m_stage != MissionStage::InCall) return;
    m_callTime = kPhoneCallDuration;
    m_dialogueIndex = static_cast<int>(kPhoneDialogueCount) - 1;
    m_skipHold = 0.0f;
    m_stage = player.IsSeated() ? MissionStage::Complete : MissionStage::NotifyOfficers;
    if (audio) audio->StopPhoneCall();
    if (officers) officers->PrepareBriefing();
    if (player.IsSeated()) m_interaction = Interaction::Stand;
}

void MissionSystem::UpdateCallSkip(float dt, bool held, bool pressed, PlayerController& player, AudioEngine* audio,
                                   OfficerSystem* officers) {
    if (m_stage != MissionStage::InCall) { m_skipHold = 0.0f; m_navigation.skipAvailable = false; m_navigation.skipProgress = 0.0f; return; }
    m_navigation.skipAvailable = true;
    if (!held) { m_skipHold = 0.0f; m_navigation.skipProgress = 0.0f; return; }
    if (pressed) m_skipHold = 0.0f;
    m_skipHold = std::min(kSkipHoldDuration, m_skipHold + std::max(0.0f, dt));
    m_navigation.skipProgress = m_skipHold / kSkipHoldDuration;
    if (m_skipHold >= kSkipHoldDuration - 0.0001f) { FinishCall(player, audio, officers); m_navigation.skipAvailable = false; m_navigation.skipProgress = 0.0f; }
}

void MissionSystem::Update(float dt, PlayerController& player, StationWorld& world, bool interact, AudioEngine* audio,
                            OfficerSystem* officers) {
    world.UpdateExitDoor(dt);
    world.UpdateElevator(dt);
    world.UpdateShutter(dt);
    m_exitOpen = world.ExitDoorOpen();
    m_interaction = Interaction::None;
    if (m_stage != MissionStage::ElevatorRide) player.SetFloorHeight(world.FloorHeightAt(player.FeetPosition()));
    bool inTransport = (m_stage == MissionStage::Boarding || m_stage == MissionStage::Deployed) && m_playerBoarded;
    if (m_stage == MissionStage::Deployed && m_playerBoarded && !mission::OnTransport(player.FeetPosition(), world.TransportTravel())) {
        Vec3 safe = mission::kPlayerStand; safe.z += world.TransportTravel();
        player.SetPosition(safe, player.Yaw(), player.Pitch());
        m_truckSeated = false;
    }
    player.SetTransportGuard(inTransport, world.TransportTravel());
    if (m_stage == MissionStage::BoardTruck && mission::InsideTransport(player.FeetPosition(), world.TransportTravel())) {
        m_stage = MissionStage::Boarding;
        m_boardTime = 0.0f;
        m_playerBoarded = true;
        if (officers) officers->BoardSwat();
    }
    if (m_stage == MissionStage::Boarding && mission::InsideTransport(player.FeetPosition(), world.TransportTravel())) m_playerBoarded = true;

    if (m_stage == MissionStage::GoToOffice && NearChair(player, world)) m_interaction = Interaction::Sit;
    if (m_stage == MissionStage::Ringing && NearPhone(player, world)) m_interaction = Interaction::Answer;
    if (m_stage == MissionStage::Complete && player.IsSeated()) m_interaction = Interaction::Stand;
    if (m_stage == MissionStage::NotifyOfficers && world.GetRoomName(player.FeetPosition()) == "Main Office" &&
        mission::HorizontalDistance(player.FeetPosition(), mission::kBriefing) < 2.45f &&
        (!officers || officers->BriefingReady())) m_interaction = Interaction::Notify;
    if (m_stage == MissionStage::FollowOfficer && mission::HorizontalDistance(player.FeetPosition(), mission::kElevatorLobby) < 2.0f &&
        !world.ElevatorDoorsOpen()) m_interaction = Interaction::ElevatorCall;
    if (m_stage == MissionStage::ElevatorButton && mission::InsideElevator(player.FeetPosition()) &&
        mission::HorizontalDistance(player.FeetPosition(), mission::kElevatorButton) < 2.15f &&
        (!officers || officers->GuideReady())) m_interaction = Interaction::ElevatorButton;
    if (m_stage == MissionStage::GetGear && mission::InBasement(player.FeetPosition()) &&
        mission::HorizontalDistance(player.FeetPosition(), mission::kLocker) < 1.75f) m_interaction = Interaction::Gear;
    Vec3 truckEntry = mission::kTruckEntry; truckEntry.z += world.TransportTravel();
    if ((m_stage == MissionStage::BoardTruck || (m_stage == MissionStage::Boarding && !m_playerBoarded) ||
         (m_stage == MissionStage::Deployed && !m_playerBoarded && world.TransportTravel() >= mission::kTransportDriveDistance - 0.05f)) &&
        (mission::InBasement(player.FeetPosition()) || (m_stage == MissionStage::Deployed && player.FeetPosition().y < -1.0f)) &&
        mission::HorizontalDistance(player.FeetPosition(), truckEntry) < 1.75f) m_interaction = Interaction::BoardTruck;
    if ((m_stage == MissionStage::Boarding || m_stage == MissionStage::Deployed) && m_playerBoarded) {
        if (m_truckSeated && player.IsSeated()) m_interaction = Interaction::TruckStand;
        else if (!player.IsSeated() && mission::NearTransportSeat(player.FeetPosition(), world.TransportTravel())) m_interaction = Interaction::TruckSit;
        else if (!player.IsSeated() && mission::AtTransportDoor(player.FeetPosition(), world.TransportTravel()) &&
                 (m_stage == MissionStage::Boarding || world.TransportTravel() >= mission::kTransportDriveDistance - 0.05f))
            m_interaction = Interaction::TruckExit;
    }
    if (m_interaction == Interaction::None && NearExit(player)) m_interaction = Interaction::ExitDoor;

    if (interact) {
        switch (m_interaction) {
        case Interaction::Sit:
            player.Sit(mission::kChair, XM_PIDIV2, -0.13f);
            m_hasSat = true;
            m_stage = MissionStage::WaitForRing;
            m_wait = 0.0f;
            m_interaction = Interaction::None;
            break;
        case Interaction::Answer:
            if (audio) { audio->StopPhoneRing(); audio->PlayFlashlightClick(true); audio->PlayPhoneCall(); }
            m_stage = MissionStage::InCall;
            m_callTime = 0.0f;
            m_skipHold = 0.0f;
            m_dialogueIndex = 0;
            m_interaction = Interaction::None;
            break;
        case Interaction::Stand:
            player.Stand(mission::kStand);
            m_stage = MissionStage::NotifyOfficers;
            if (officers) officers->PrepareBriefing();
            m_interaction = Interaction::None;
            break;
        case Interaction::Notify:
            m_notified = true;
            m_stage = MissionStage::FollowOfficer;
            if (officers) officers->Notify();
            if (audio) audio->PlayFlashlightClick(true);
            m_interaction = Interaction::None;
            break;
        case Interaction::ElevatorCall:
            world.SetElevatorDoors(true);
            if (officers) officers->GuideEnterElevator();
            m_interaction = Interaction::None;
            break;
        case Interaction::ElevatorButton:
            m_stage = MissionStage::ElevatorRide;
            m_rideTime = 0.0f;
            world.SetElevatorDoors(false);
            player.SetRide(true, 0.0f);
            if (officers) officers->SetElevatorHeight(0.0f);
            if (audio) { audio->PlayFlashlightClick(true); audio->PlayElevatorMotor(); }
            m_interaction = Interaction::None;
            break;
        case Interaction::Gear:
            m_hasGear = true;
            world.SetGearTaken(true);
            m_stage = MissionStage::BoardTruck;
            if (audio) audio->PlayFlashlightClick(true);
            m_interaction = Interaction::None;
            break;
        case Interaction::BoardTruck: {
            if (m_stage != MissionStage::Deployed) { m_stage = MissionStage::Boarding; m_boardTime = 0.0f; }
            m_playerBoarded = true;
            if (officers) officers->BoardSwat();
            Vec3 interior = mission::kTruckInterior; interior.z += world.TransportTravel();
            player.SetPosition(interior, XM_PI, -0.02f);
            player.SetFloorHeight(mission::kTruckFloorY);
            player.SetTransportGuard(true, world.TransportTravel());
            if (audio) audio->PlayFlashlightClick(true);
            m_interaction = Interaction::None;
            break;
        }
        case Interaction::TruckSit: {
            Vec3 seat = mission::kPlayerSeat; seat.z += world.TransportTravel();
            player.Sit(seat, -XM_PIDIV2, -0.03f);
            m_truckSeated = true;
            if (audio) audio->PlayFlashlightClick(true);
            m_interaction = Interaction::TruckStand;
            break;
        }
        case Interaction::TruckStand: {
            Vec3 stand = mission::kPlayerStand; stand.z += world.TransportTravel();
            player.Stand(stand);
            player.SetFloorHeight(mission::kTruckFloorY);
            m_truckSeated = false;
            if (audio) audio->PlayFlashlightClick(true);
            m_interaction = Interaction::TruckSit;
            break;
        }
        case Interaction::TruckExit: {
            Vec3 ground{9.0f, mission::kBasementY, mission::kTruckRampStart + world.TransportTravel() - 0.60f};
            player.SetPosition(ground, XM_PI, -0.02f);
            player.SetFloorHeight(mission::kBasementY);
            player.SetTransportGuard(false, world.TransportTravel());
            m_playerBoarded = false;
            m_truckSeated = false;
            if (audio) audio->PlayFlashlightClick(true);
            m_interaction = Interaction::None;
            break;
        }
        case Interaction::ExitDoor:
            world.ToggleExitDoor();
            m_exitOpen = world.ExitDoorOpen();
            break;
        default: break;
        }
    }

    if (m_stage == MissionStage::WaitForRing) {
        m_wait += dt;
        if (m_wait >= 1.8f) {
            m_stage = MissionStage::Ringing;
            if (audio) audio->PlayPhoneRing();
        }
    } else if (m_stage == MissionStage::InCall) {
        m_callTime += dt;
        m_dialogueIndex = 0;
        for (unsigned i = 0; i < kPhoneDialogueCount; ++i) {
            if (m_callTime >= kPhoneDialogue[i].start && m_callTime < kPhoneDialogue[i].end) { m_dialogueIndex = static_cast<int>(i); break; }
            if (m_callTime >= kPhoneDialogue[i].end) m_dialogueIndex = static_cast<int>(i);
        }
        if (m_callTime >= kPhoneCallDuration) FinishCall(player, audio, officers);
    } else if (m_stage == MissionStage::FollowOfficer) {
        if (officers && officers->GuideAtLobby()) world.SetElevatorDoors(true);
        if (mission::HorizontalDistance(player.FeetPosition(), mission::kElevatorLobby) < 2.0f && world.ElevatorDoorsUsable() && officers) officers->GuideEnterElevator();
        if (mission::InsideElevator(player.FeetPosition()) && player.FeetPosition().y > -0.5f) m_stage = MissionStage::ElevatorButton;
    } else if (m_stage == MissionStage::ElevatorRide) {
        m_rideTime += dt;
        float height = RideHeight(m_rideTime);
        float velocity = 0.0f;
        if (m_rideTime > 1.0f && m_rideTime < mission::kElevatorRideDuration - 1.0f) {
            float t = (m_rideTime - 1.0f) / (mission::kElevatorRideDuration - 2.0f);
            velocity = std::sin(t * XM_PI);
        }
        world.SetElevatorHeight(height);
        player.SetRide(true, height, velocity * std::sin(m_rideTime * 22.0f) * 0.012f);
        if (officers) officers->SetElevatorHeight(height);
        if (m_rideTime >= mission::kElevatorRideDuration - 0.0005f) {
            m_rideTime = mission::kElevatorRideDuration;
            m_stage = MissionStage::GetGear;
            m_arrivalTime = 0.0f;
            world.SetElevatorHeight(mission::kBasementY);
            world.SetElevatorDoors(true);
            Vec3 position = player.FeetPosition(); position.y = mission::kBasementY;
            player.SetPosition(position, player.Yaw(), player.Pitch());
            player.SetFloorHeight(mission::kBasementY);
            if (officers) { officers->SetElevatorHeight(mission::kBasementY); officers->SpawnSwat(); }
            if (audio) { audio->StopElevatorMotor(); audio->PlayElevatorDing(); }
        }
    } else if (m_stage == MissionStage::GetGear || m_stage == MissionStage::BoardTruck || m_stage == MissionStage::Boarding) {
        m_arrivalTime += dt;
        if (m_arrivalTime > 0.85f && !m_guideReleased && officers) { officers->GuideExitElevator(); m_guideReleased = true; }
        if (m_stage == MissionStage::Boarding) {
            m_boardTime += dt;
            if (officers) m_swatBoarded = officers->SwatBoardedCount();
            if (m_playerBoarded && !mission::OnTransport(player.FeetPosition(), world.TransportTravel()) &&
                player.FeetPosition().z < mission::kTruckRampStart + world.TransportTravel() - 0.20f) m_playerBoarded = false;
            if (m_swatBoarded >= mission::kSwatCount && m_playerBoarded && mission::InsideTransport(player.FeetPosition(), world.TransportTravel())) {
                m_stage = MissionStage::Deployed;
                m_departTime = 0.0f;
                world.SetShutterOpen(true);
            }
        }
    } else if (m_stage == MissionStage::Deployed) {
        m_departTime += dt;
        if (m_departTime > 2.8f && world.ShutterUsable() && world.TransportTravel() < mission::kTransportDriveDistance) {
            float remaining = mission::kTransportDriveDistance - world.TransportTravel();
            float target = mission::kTransportCruiseSpeed * Clamp(remaining / 12.0f, 0.0f, 1.0f);
            m_transportSpeed = Lerp(m_transportSpeed, target, Clamp(dt * 0.75f, 0.0f, 1.0f));
            float delta = remaining < 0.08f ? remaining : std::min(remaining, m_transportSpeed * dt);
            if (remaining < 0.08f) m_transportSpeed = 0.0f;
            if (delta > 0.0f) {
                if (m_playerBoarded && mission::OnTransport(player.FeetPosition(), world.TransportTravel())) {
                    Vec3 pos = player.FeetPosition();
                    float minZ = mission::kTruckRampStart + world.TransportTravel() + 0.15f;
                    player.Translate({0, 0, delta + std::max(0.0f, minZ - pos.z)});
                }
                if (officers) officers->TranslateSwat(delta);
                world.SetTransportTravel(world.TransportTravel() + delta);
            }
        } else if (world.TransportTravel() >= mission::kTransportDriveDistance) m_transportSpeed = 0.0f;
    }

    if (m_stage == MissionStage::Ringing && NearPhone(player, world)) m_interaction = Interaction::Answer;
    if (m_stage == MissionStage::Complete && player.IsSeated()) m_interaction = Interaction::Stand;
    if (m_stage == MissionStage::Deployed && !m_playerBoarded && mission::InsideTransport(player.FeetPosition(), world.TransportTravel())) m_playerBoarded = true;
    if (m_stage != MissionStage::ElevatorRide) player.SetFloorHeight(world.FloorHeightAt(player.FeetPosition()));
    if (m_stage == MissionStage::NotifyOfficers && world.GetRoomName(player.FeetPosition()) == "Main Office" &&
        mission::HorizontalDistance(player.FeetPosition(), mission::kBriefing) < 2.45f &&
        (!officers || officers->BriefingReady())) m_interaction = Interaction::Notify;
    if (m_stage == MissionStage::ElevatorButton && mission::InsideElevator(player.FeetPosition()) &&
        mission::HorizontalDistance(player.FeetPosition(), mission::kElevatorButton) < 2.15f &&
        (!officers || officers->GuideReady())) m_interaction = Interaction::ElevatorButton;

    if (m_stage != MissionStage::Outside && m_stage != MissionStage::ElevatorRide && m_stage != MissionStage::Boarding &&
        m_stage != MissionStage::Deployed && player.FeetPosition().z < -8.0f && std::abs(player.FeetPosition().x + 1.2f) < 2.0f && world.ExitDoorUsable()) {
        m_beforeOutside = m_stage;
        m_stage = MissionStage::Outside;
    } else if (m_stage == MissionStage::Outside && player.FeetPosition().z > -7.65f) {
        m_stage = m_beforeOutside;
    }

    if (officers) officers->SetTransportTravel(world.TransportTravel(), m_transportSpeed);
    m_navigation = {};
    m_navigation.playerPos = player.FeetPosition();
    m_navigation.playerEye = player.EyePosition();
    m_navigation.playerYaw = player.Yaw();
    m_navigation.playerPitch = player.Pitch();
    m_navigation.hasGear = m_hasGear;
    m_navigation.swatBoarded = m_swatBoarded;
    m_navigation.elevatorRide = m_stage == MissionStage::ElevatorRide;
    m_navigation.elevatorProgress = Clamp(m_rideTime / mission::kElevatorRideDuration, 0.0f, 1.0f);
    m_navigation.elevatorSeconds = std::max(0, static_cast<int>(std::ceil(mission::kElevatorRideDuration - m_rideTime - 0.0005f)));
    m_navigation.shutterOpen = world.ShutterOpen();
    m_navigation.transportMoving = m_stage == MissionStage::Deployed && m_transportSpeed > 0.15f;
    m_navigation.transportSpeed = m_transportSpeed;
    m_navigation.truckSeated = m_truckSeated;
    m_navigation.skipAvailable = m_stage == MissionStage::InCall;
    m_navigation.skipProgress = m_stage == MissionStage::InCall ? m_skipHold / kSkipHoldDuration : 0.0f;
    m_navigation.title = m_notified ? "MISSION 01  /  SWAT RESPONSE" : "MISSION 01  /  THE CALL";

    switch (m_stage) {
    case MissionStage::GoToOffice: SetTarget(m_navigation, mission::kChair); break;
    case MissionStage::WaitForRing:
    case MissionStage::Ringing: SetTarget(m_navigation, mission::kPhone); break;
    case MissionStage::Complete: SetTarget(m_navigation, mission::kStand); break;
    case MissionStage::Outside: SetTarget(m_navigation, mission::kExit); break;
    case MissionStage::NotifyOfficers: SetTarget(m_navigation, mission::kBriefing); break;
    case MissionStage::FollowOfficer: SetTarget(m_navigation, mission::kElevatorLobby); break;
    case MissionStage::ElevatorButton: SetTarget(m_navigation, mission::kElevatorButton); break;
    case MissionStage::GetGear: SetTarget(m_navigation, mission::kLocker); break;
    case MissionStage::BoardTruck: SetTarget(m_navigation, truckEntry); break;
    case MissionStage::Boarding:
        if (!m_playerBoarded) SetTarget(m_navigation, truckEntry);
        else if (!m_truckSeated) { Vec3 seat = mission::kPlayerSeat; seat.z += world.TransportTravel(); seat.y += 0.65f; SetTarget(m_navigation, seat); }
        break;
    case MissionStage::Deployed:
        if (!m_playerBoarded) SetTarget(m_navigation, truckEntry);
        else if (!m_truckSeated) { Vec3 seat = mission::kPlayerSeat; seat.z += world.TransportTravel(); seat.y += 0.65f; SetTarget(m_navigation, seat); }
        break;
    default: break;
    }
}

HudFrame MissionSystem::Hud() const {
    HudFrame hud = m_navigation;
    switch (m_stage) {
    case MissionStage::GoToOffice:
        hud.status = "OBJECTIVE 01";
        hud.objective = "Go to your personal office";
        hud.detail = "East corridor: sit in your desk chair.";
        break;
    case MissionStage::WaitForRing:
        hud.status = "OBJECTIVE 01 / SEATED";
        hud.objective = "Wait for the phone to ring";
        hud.detail = "Stay seated at your desk.";
        break;
    case MissionStage::Ringing:
        hud.status = "PHONE RINGING";
        hud.objective = "Answer the ringing phone";
        hud.detail = "Press E to pick up the phone.";
        hud.ringing = true;
        break;
    case MissionStage::InCall:
        hud.status = "CALL IN PROGRESS";
        hud.objective = "Listen to the caller";
        hud.detail = "A terrorist attack was reported. Hold ESC to skip.";
        if (m_dialogueIndex >= 0 && m_dialogueIndex < static_cast<int>(kPhoneDialogueCount)) {
            const auto& line = kPhoneDialogue[m_dialogueIndex];
            hud.speaker = line.speaker; hud.subtitle = line.text; hud.caller = line.caller;
        }
        break;
    case MissionStage::Complete:
        hud.status = "OBJECTIVE 02";
        hud.objective = "Stand up and alert the officers";
        hud.detail = "The main office is across the corridor.";
        break;
    case MissionStage::NotifyOfficers:
        hud.status = "OBJECTIVE 02";
        hud.objective = "Alert the main-office officers";
        hud.detail = "Tell them there is a terrorist attack.";
        break;
    case MissionStage::FollowOfficer:
        hud.status = "OBJECTIVE 03";
        hud.objective = "Follow the female officer";
        hud.detail = "The elevator is behind the main office.";
        break;
    case MissionStage::ElevatorButton:
        hud.status = "OBJECTIVE 03 / ELEVATOR";
        hud.objective = "Press B1 to descend";
        hud.detail = "Wait for the female officer, then press E.";
        break;
    case MissionStage::ElevatorRide:
        hud.status = "ELEVATOR / DESCENDING";
        hud.objective = "Descend to the SWAT basement";
        hud.detail = "You can move inside the cab.";
        break;
    case MissionStage::GetGear:
        hud.status = "OBJECTIVE 04 / ARMORY";
        hud.objective = "Collect body armor and a rifle";
        hud.detail = "Use the marked locker on the east wall.";
        break;
    case MissionStage::BoardTruck:
        hud.status = "OBJECTIVE 05";
        hud.objective = "Board the SWAT transport";
        hud.detail = "Enter through the rear ramp.";
        break;
    case MissionStage::Boarding:
        hud.status = "OBJECTIVE 05 / BOARDING";
        hud.objective = "The SWAT team is boarding";
        hud.detail = m_truckSeated ? "Press E to stand and move around." : "The marked seat is free; press E to sit.";
        break;
    case MissionStage::Deployed:
        hud.status = m_transportSpeed > 0.15f ? "SWAT TRANSPORT / NIGHT DRIVE" : "MISSION 01 COMPLETE";
        hud.objective = m_transportSpeed > 0.15f ? "Rainy streets ahead" : "SWAT transport ready";
        hud.detail = !m_playerBoarded ? "Approach the rear ramp to reboard." :
                     (m_truckSeated ? "Press E to stand and move around." : "The marked seat is free; press E to sit.");
        break;
    case MissionStage::Outside:
        hud.status = "RECEPTION EXIT";
        hud.objective = "Return to the station";
        hud.detail = "The mission continues inside.";
        break;
    }
    switch (m_interaction) {
    case Interaction::Sit: hud.prompt = "SIT IN CHAIR"; break;
    case Interaction::Answer: hud.prompt = "ANSWER PHONE"; break;
    case Interaction::Stand: hud.prompt = "STAND UP"; break;
    case Interaction::Notify: hud.prompt = "ALERT THE OFFICERS"; break;
    case Interaction::ElevatorCall: hud.prompt = "CALL ELEVATOR"; break;
    case Interaction::ElevatorButton: hud.prompt = "PRESS B1"; break;
    case Interaction::Gear: hud.prompt = "TAKE ARMOR AND RIFLE"; break;
    case Interaction::BoardTruck: hud.prompt = "BOARD SWAT TRANSPORT"; break;
    case Interaction::TruckSit: hud.prompt = "SIT IN EMPTY SEAT"; break;
    case Interaction::TruckStand: hud.prompt = "STAND UP"; break;
    case Interaction::TruckExit: hud.prompt = "EXIT SWAT TRANSPORT"; break;
    case Interaction::ExitDoor: hud.prompt = m_exitOpen ? "CLOSE EXIT DOOR" : "OPEN EXIT DOOR"; break;
    default: break;
    }
    return hud;
}

} // namespace be
