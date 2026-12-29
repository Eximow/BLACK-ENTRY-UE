#pragma once
#include "core/Math.h"
#include "graphics/Renderer.h"
#include "npc/SkinnedCharacter.h"
#include <vector>

namespace be {

enum class OfficerBehavior {
    SeatedTyping = 0,
    StandingTalking,
    StandingReviewing,
    PatrollingWalk,
    Rushing,
    StandingReady
};

enum class SwatActivity { Radio, RifleCheck, VestAdjust, MagazineCheck, Scan, Ready, Tablet, Gloves, Equipment, Partner, Guard, Stance };

enum class PatrolState { Walking, WaitingForOfficer, Talking };

struct Officer {
    int assetIdx = 0;
    OfficerBehavior behavior = OfficerBehavior::StandingTalking;
    Vec3 pos{0, 0, 0};
    float yaw = 0.0f;
    float seed = 0.0f;
    bool hasClipboard = false;

    // Patrolling state
    std::vector<Vec3> waypoints;
    size_t wpIndex = 0;
    float walkPhase = 0.0f;
    float pauseTimer = 0.0f;
    float currentSpeed = 0.0f;
    PatrolState patrolState = PatrolState::Walking;
    float conversationTimer = 0.0f;
    int conversations = 0;

    int talkPartner = -1;
    bool contactMoving = false;
    bool contactTalking = false;
    Vec3 contactTarget{0, 0, 0};
    std::vector<Vec3> contactRoute;
    size_t contactRouteIndex = 0;

    std::vector<Vec3> missionRoute;
    size_t missionRouteIndex = 0;
    float missionDelay = 0.0f;
    bool swat = false;
    bool boarded = false;
    int swatIndex = -1;
    SwatActivity activity = SwatActivity::Ready;
    bool driver = false;
};

class OfficerSystem {
public:
    void Init();
    void Update(float dt, float timeSec, const Vec3& playerPos, const SkinnedCharacterLibrary& chars);

    const std::vector<SkinnedDrawCmd>& SkinnedCommands() const { return m_skinnedCmds; }
    const std::vector<SceneObject>& PropObjects() const { return m_propObjects; }
    const std::vector<AABB>& DynamicColliders() const { return m_colliders; }
    const std::vector<Officer>& Officers() const { return m_officers; }
    const std::vector<Officer>& SwatOfficers() const { return m_swat; }
    void PrepareBriefing();
    bool BriefingReady() const;
    void Notify();
    bool RushedToComputers() const;
    bool GuideAtLobby() const;
    void GuideEnterElevator();
    bool GuideReady() const;
    void SetElevatorHeight(float y);
    void GuideExitElevator();
    void SpawnSwat();
    void BoardSwat();
    int SwatBoardedCount() const;
    void TranslateSwat(float delta);
    void SetTransportTravel(float travel, float speed);
    bool HasDriver() const { return m_driver.driver; }

private:
    enum class GuideState { Patrol, Briefing, Lobby, Entering, Inside, Exiting, Released };
    void UpdateMissionOfficers(float dt, const Vec3& playerPos);
    void EvaluateOfficer(const Officer& off, float timeSec, const Vec3& playerPos, const SkinnedCharacterLibrary& chars);

    std::vector<Officer> m_officers;
    std::vector<Officer> m_swat;
    Officer m_driver;
    GuideState m_guideState = GuideState::Patrol;
    bool m_briefing = false;
    bool m_notified = false;
    bool m_guideEnterRequested = false;
    bool m_boarding = false;
    float m_boardTime = 0.0f;
    std::vector<SkinnedDrawCmd> m_skinnedCmds;
    std::vector<SceneObject> m_propObjects;
    std::vector<AABB> m_colliders;
};

} // namespace be
