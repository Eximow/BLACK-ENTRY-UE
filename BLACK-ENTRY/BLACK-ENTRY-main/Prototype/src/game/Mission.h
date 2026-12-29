#pragma once
#include "audio/AudioEngine.h"
#include "game/MissionLocations.h"
#include "graphics/HudRenderer.h"
#include "player/PlayerController.h"
#include "world/PoliceStation.h"

namespace be {

class OfficerSystem;

enum class MissionStage {
    GoToOffice, WaitForRing, Ringing, InCall, Complete, NotifyOfficers, FollowOfficer,
    ElevatorButton, ElevatorRide, GetGear, BoardTruck, Boarding, Deployed, Outside
};

enum class Interaction { None, Sit, Answer, Stand, Notify, ElevatorCall, ElevatorButton, Gear, BoardTruck, TruckSit, TruckStand, TruckExit, ExitDoor };

class MissionSystem {
public:
    void Update(float dt, PlayerController& player, StationWorld& world, bool interact, AudioEngine* audio = nullptr,
                OfficerSystem* officers = nullptr);
    HudFrame Hud() const;
    MissionStage Stage() const { return m_stage; }
    Interaction CurrentInteraction() const { return m_interaction; }
    int DialogueIndex() const { return m_dialogueIndex; }
    float CallTime() const { return m_callTime; }
    float RideTime() const { return m_rideTime; }
    float RideProgress() const { return m_rideTime / mission::kElevatorRideDuration; }
    bool HasSat() const { return m_hasSat; }
    bool HasGear() const { return m_hasGear; }
    bool IsRiding() const { return m_stage == MissionStage::ElevatorRide; }
    bool PlayerBoarded() const { return m_playerBoarded; }
    bool IsTruckSeated() const { return m_truckSeated; }
    bool IsDeploying() const { return m_stage == MissionStage::Deployed; }
    float TransportSpeed() const { return m_transportSpeed; }
    void UpdateCallSkip(float dt, bool held, bool pressed, PlayerController& player, AudioEngine* audio = nullptr,
                        OfficerSystem* officers = nullptr);
    float SkipProgress() const { return m_skipHold; }
    static constexpr float kSkipHoldDuration = 1.0f;

private:
    void SetTarget(HudFrame& hud, const Vec3& target, bool visible = true);
    void FinishCall(PlayerController& player, AudioEngine* audio, OfficerSystem* officers);

    MissionStage m_stage = MissionStage::GoToOffice;
    Interaction m_interaction = Interaction::None;
    float m_wait = 0.0f;
    float m_callTime = 0.0f;
    float m_skipHold = 0.0f;
    float m_rideTime = 0.0f;
    float m_arrivalTime = 0.0f;
    float m_boardTime = 0.0f;
    float m_departTime = 0.0f;
    float m_transportSpeed = 0.0f;
    int m_dialogueIndex = 0;
    int m_swatBoarded = 0;
    bool m_hasSat = false;
    bool m_hasGear = false;
    bool m_notified = false;
    bool m_exitOpen = false;
    bool m_guideReleased = false;
    bool m_playerBoarded = false;
    bool m_truckSeated = false;
    MissionStage m_beforeOutside = MissionStage::NotifyOfficers;
    HudFrame m_navigation;
};

} // namespace be
