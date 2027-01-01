#pragma once

#include <atomic>
#include <cstdint>

namespace fk {

enum class AudioEventType {
    None = 0,
    Thunder,
    CoilZap,
    DialClick,
    Pickup,
    DoorUnlock,
    PuzzleSolved,

    // Nowe SFX
    ShovelDig,
    PickaxeBreak,
    KeyUnlock,
    EnemyHit,
    EnemyKill,
    PlayerHurt,
    PlayerDeath,
    CalmPotion,

    Count // zawsze na koñcu
};

enum class MusicTrack {
    None = 0,
    Intro,
    Ending
};

struct AudioEvent {
    AudioEventType type = AudioEventType::None;
    float intensity     = 1.0f;
    float delay         = 0.0f;
};

struct AudioFrameInput {
    float targetBpm     = 65.0f;
    float coilHum       = 0.0f;
    float ghostThreat   = 0.0f;
    float sanctuaryCalm = 0.0f; // 0.0..1.0 — wycisza/uspokaja ambient i SFX
    float heartbeatMix  = 0.0f; // 0.0..1.0 — opcjonalna pêtla WAV bicia serca
    bool  muted         = false;
};

class AudioSystem {
public:
    bool init();
    void shutdown();

    void submitFrame(const AudioFrameInput& input,
                     const AudioEvent* events,
                     int eventCount);

    // Sterowanie muzyk¹ (bezpieczne z w¹tku gry)
    void playMusic(MusicTrack track, bool loop = true, float fadeSec = 1.5f);
    void stopMusic(float fadeSec = 1.0f);

private:
    struct Impl;
    Impl* impl = nullptr;
    std::atomic<bool> ready{false};
};

} // namespace fk
