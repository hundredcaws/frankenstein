#pragma once

#include "GameTypes.h"
#include "WorldData.h"
#include <array>
#include <vector>
#include <string>
#include "AudioSystem.h"

namespace fk {

struct InputState {
    bool up = false; bool down = false; bool left = false; bool right = false;
    bool interactPressed = false; bool jumpPressed = false; bool cyclePressed = false;
    bool startPressed = false; bool pausePressed = false; bool restartPressed = false;
    bool debugWarpPressed = false;
    bool mapTogglePressed = false;
    bool clickMoveActive = false;
    glm::vec3 clickWorldPos{0.0f};
};

struct Particle {
    glm::vec3 pos{0.0f}; glm::vec3 vel{0.0f}; glm::vec4 color{1.0f};
    float size = 0.08f; float life = 0.0f; float maxLife = 1.0f; uint32_t kind = 0;
};

struct GameState {
    static constexpr int MAX_AUDIO_EVENTS = 16;
    AudioEvent audioEvents[MAX_AUDIO_EVENTS]{};
    int audioEventCount = 0;
    float coilHumLevel = 0.0f;
    float ghostThreatLevel = 0.0f;

    void emitAudio(AudioEventType type, float intensity = 1.0f, float delay = 0.0f) {
        if (audioEventCount < MAX_AUDIO_EVENTS) {
            audioEvents[audioEventCount++] = { type, intensity, delay };
        }
    }

    WorldData world;
    GamePhase phase = GamePhase::Title;

    int currentZoneIdx = -1;
    std::string currentZoneName = "Forecastle & Gatehouse";
    ZoneType currentZoneType = ZoneType::Graveyard;
    bool currentOutdoor = true;
    bool currentDark = false;

    float roomBannerTimer = 0.0f;
    float roomTransitionFade = 0.0f;
    bool showAutomap = false;

    // Player, Spiral Stair Elevation & Platforming
    glm::vec3 playerPos{-8.5f, 0.0f, 24.5f};
    glm::vec3 safeCheckpoint{-8.5f, 0.0f, 24.5f};
    float playerBaseY = 0.0f;
    float playerYaw = 3.14f;
    float playerWalkPhase = 0.0f;
    bool playerMoving = false;
    glm::vec3 playerVel{0.0f};
    float targetYaw = 3.14f;
    float walkWeight = 0.0f;
    float moveLean = 0.0f;
    float turnRate = 0.0f;
    float breathPhase = 0.0f;
    glm::vec3 lampWorldPos{0.0f};
    float playerJumpY = 0.0f;
    float playerJumpVel = 0.0f;
    bool playerGrounded = true;
    float landSquashTimer = 0.0f;
    bool combatReady = false;
    float invulnTimer = 0.0f;
    PlayerAnim playerAnim = PlayerAnim::Idle;
    float playerAnimTimer = 0.0f;
    float playerAnimDuration = 0.50f;
    ItemType animItem = ItemType::None;
    bool swingImpactDone = false;
    int bashTargetIdx = -1;
    int digTargetPropIdx = -1;

    // Click-to-move destination
    bool hasMoveTarget = false;
    glm::vec3 moveTarget{0.0f};

    // Tower Lab Finale Puzzle & Cutscene
    bool organsPlaced = false;
    bool fusePlaced = false;
    std::array<int, 3> coilLevels = { 1, 1, 2 }; // Goal: { 2, 3, 1 }
    bool puzzleSolved = false;
    float cameraZoomMul = 1.0f;

    // Feedback juice
    float cameraShakeTimer = 0.0f;
    float cameraShakeAmp = 0.0f;
    glm::vec3 bonkWorldPos{0.0f};
    float bonkTimer = 0.0f;
    std::string bonkText;
    float slashTimer = 0.0f;
    glm::vec3 slashCenter{0.0f};

    // Heartbeat / Cardiac Arrest
    float bpm = BPM_BASE;
    float ecgPhase = 0.0f;
    float heartbeatPulse = 0.0f;
    std::array<float, 128> ecgHistory{};
    size_t ecgWriteIdx = 0;
    float ecgSampleAccum = 0.0f;
    bool inSanctuary = false;

    std::vector<ItemType> inventory;
    int selectedSlot = 0;
    std::array<bool, static_cast<size_t>(OrganType::Count)> organsCollected{};
    bool hasLamp = false; bool hasSpade = false; bool hasPickaxe = false; bool hasFuse = false;

    std::vector<EnemyEntity> enemies;
    std::string actionPrompt, objectiveText, toastText;
    float toastTimer = 0.0f;

    float totalTime = 0.0f;
    float stormTimer = 6.5f;
    float lightningFlash = 0.0f;
    float victoryTimer = 0.0f;
    float gameOverFade = 0.0f;
    int stepCount = 0;
    int prisonersFreed = 0;

    std::vector<Particle> particles;
    std::vector<ParticleVertex> particleGPUVerts;
    std::vector<LightningVertex> lightningVerts;
    uint32_t rngState = 0xC0FFEE17u;
};

class GameLogic {
public:
    void init(GameState& s);
    void restart(GameState& s);
    void update(GameState& s, const InputState& in, float dt);

    int organCount(const GameState& s) const;
    bool hasItem(const GameState& s, ItemType item) const;
    void addItem(GameState& s, ItemType item);
    bool consumeItem(GameState& s, ItemType item);
    ItemType activeHeldItem(const GameState& s) const;
    static constexpr std::array<int, 3> puzzleTarget() { return { 2, 3, 1 }; }

private:
    float randFloat(GameState& s);
    void startAnim(GameState& s, PlayerAnim anim, float duration, ItemType item);
    void spawnWorldEntities(GameState& s);
    void updateZoneTracking(GameState& s);
    void updateMovement(GameState& s, const InputState& in, float dt);
    void updateCrumblePillars(GameState& s, float dt);
    void updateAutoPickup(GameState& s);
    void updateActionAnim(GameState& s, float dt);
    void resolveCollisions(GameState& s, glm::vec3& pos, float radius, bool airborne);
    bool isOverAbyss(const GameState& s, const glm::vec3& pos, bool& onSafePillar);
    void updatePrompt(GameState& s);
    void updateObjective(GameState& s);
    void handleInteract(GameState& s);
    void updateEnemies(GameState& s, float dt);
    void updateHeartbeat(GameState& s, float dt);
    void updateStormAndVFX(GameState& s, float dt);
    void spawnBurst(GameState& s, glm::vec3 center, glm::vec4 color, int count, uint32_t kind, float speed);
    void addLightningBolt(GameState& s, glm::vec3 a, glm::vec3 b, glm::vec4 color, int segments, float jitter);
    void pushToast(GameState& s, const std::string& msg, float dur = 3.2f);
};

} // namespace fk
