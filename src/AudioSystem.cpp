#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#include "AudioSystem.h"

#include <cmath>
#include <algorithm>
#include <cstring>

namespace fk {
    constexpr int MAX_PENDING_EVENTS = 32;
    constexpr int MAX_VOICES         = 8;

    struct ActiveVoice {
        AudioEventType type = AudioEventType::None;
        float delayLeft  = 0.0f;
        float age        = 0.0f;
        float duration   = 0.0f;
        float intensity  = 1.0f;
        uint32_t rng     = 0x12345678u;
    };

    inline float nextNoise(uint32_t& state) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return (static_cast<float>(state & 0x00FFFFFFu) / 8388608.0f) - 1.0f;
    }


struct AudioSystem::Impl {
    ma_device device{};
    bool deviceInited = false;

    std::atomic<float> targetBpm{65.0f};
    std::atomic<float> coilHum{0.0f};
    std::atomic<float> ghostThreat{0.0f};
    std::atomic<bool>  muted{false};

    // Prosta kolejka wejœciowa z w¹tku gry do w¹tku audio
    std::atomic<uint32_t> writeIdx{0};
    std::atomic<uint32_t> readIdx{0};
    AudioEvent ring[MAX_PENDING_EVENTS]{};

    // Stan syntezy (tylko wewn¹trz callbacku audio)
    ActiveVoice voices[MAX_VOICES]{};
    double humPhase        = 0.0;
    double heartbeatTimer  = 0.0;
    double heartbeatPulse  = 0.0;
    float  lpState         = 0.0f;
    uint32_t synthRng      = 0x9E3779B9u;

    void pushEvent(const AudioEvent& ev) {
        uint32_t w = writeIdx.load(std::memory_order_relaxed);
        uint32_t next = (w + 1u) % MAX_PENDING_EVENTS;
        if (next == readIdx.load(std::memory_order_acquire)) {
            return; // kolejka pe³na — pomiñ zamiast blokowaæ
        }
        ring[w] = ev;
        writeIdx.store(next, std::memory_order_release);
    }

    void drainEventsToVoices() {
        while (readIdx.load(std::memory_order_relaxed) != writeIdx.load(std::memory_order_acquire)) {
            uint32_t r = readIdx.load(std::memory_order_relaxed);
            AudioEvent ev = ring[r];
            readIdx.store((r + 1u) % MAX_PENDING_EVENTS, std::memory_order_release);

            if (ev.type == AudioEventType::None) continue;

            for (auto& v : voices) {
                if (v.type == AudioEventType::None) {
                    v.type      = ev.type;
                    v.delayLeft = ev.delay < 0.0f ? 0.0f : ev.delay;
                    v.age       = 0.0f;
                    v.intensity = std::max(ev.intensity, 0.5f);
                    v.rng       = synthRng ^ (v.rng + 0x27D4EB2Du);
                    switch (ev.type) {
                        case AudioEventType::Thunder: {
                            // Szum różowy (Paul Kellet — dużo bardziej naturalny niż surowy LCG)
                            v.pinkB0 = 0.99765f * v.pinkB0 + n * 0.0990460f;
                            v.pinkB1 = 0.96300f * v.pinkB1 + n * 0.2965164f;
                            v.pinkB2 = 0.57000f * v.pinkB2 + n * 1.0526913f;
                            float pink = (v.pinkB0 + v.pinkB1 + v.pinkB2 + n * 0.1848f) * 0.12f;

                            // 1. Trzask wyładowania na początku (high-pass z n)
                            float hp = 0.85f * (v.hpOut + n - v.hpPrev);
                            v.hpPrev = n;
                            v.hpOut = hp;
                            float crackEnv = std::exp(-v.age * 28.0f);
                            float crack = hp * crackEnv * 0.45f;

                            // 2. Dudnienie / echo (wolny filtr dolnoprzepustowy + LFO)
                            v.lfoPhase += 2.0 * 3.14159265 * 1.35 * dt;
                            float lfo = 0.65f + 0.35f * static_cast<float>(std::sin(v.lfoPhase));
                            float cutoff = 0.008f + 0.022f * lfo * (1.0f - p * 0.6f);
                            v.lpSlow += cutoff * (pink - v.lpSlow);

                            // 3. Sub-bas z opadającym strojem (uderzenie w klatkę piersiową)
                            float pitchHz = 78.0f * std::exp(-v.age * 2.2f) + 28.0f;
                            v.subPhase += 2.0 * 3.14159265 * pitchHz * dt;
                            if (v.subPhase > 6.283185307179586) v.subPhase -= 6.283185307179586;
                            float subEnv = std::exp(-v.age * 3.4f);
                            float sub = static_cast<float>(std::sin(v.subPhase)) * subEnv * 0.55f;

                            // Obwiednia: szybki atak, potem wielofalowe echo
                            float attack = std::min(1.0f, v.age / 0.025f);
                            float bodyEnv = std::pow(std.max(0.0f, 1.0f - p), 1.7f) * attack;

                            float thunderMono = (v.lpSlow * 1.85f * lfo + sub + crack) * bodyEnv * v.intensity;

                            // Lekkie rozstrzelenie stereo
                            float gL = 1.0f - std::max(0.0f, v.pan);
                            float gR = 1.0f + std::min(0.0f, v.pan);
                            mixL += thunderMono * gL;
                            mixR += thunderMono * gR;
                            break;
                        }
                        case AudioEventType::CoilZap:      v.duration = 0.22f; break;
                        case AudioEventType::DialClick:    v.duration = 0.04f; break;
                        case AudioEventType::Pickup:       v.duration = 0.18f; break;
                        case AudioEventType::DoorUnlock:   v.duration = 0.45f; break;
                        case AudioEventType::PuzzleSolved: v.duration = 0.90f; break;
                        default:                           v.duration = 0.0f;  break;
                    }
                    break;
                }
            }
        }
    }

    static void callback(ma_device* pDevice, void* pOutput, const void*, ma_uint32 frameCount) {
        auto* impl = static_cast<Impl*>(pDevice->pUserData);
        float* out = static_cast<float*>(pOutput);
        const float sr = static_cast<float>(pDevice->sampleRate);
        const float dt = 1.0f / sr;

        impl->drainEventsToVoices();

        const bool  isMuted   = impl->muted.load(std::memory_order_relaxed);
        const float bpm       = impl->targetBpm.load(std::memory_order_relaxed);
        const float humLevel  = impl->coilHum.load(std::memory_order_relaxed);
        const float threat    = impl->ghostThreat.load(std::memory_order_relaxed);
        const double beatPeriod = 60.0 / (bpm < 40.0f ? 40.0 : (bpm > 190.0f ? 190.0 : bpm));

        for (ma_uint32 i = 0; i < frameCount; ++i) {
            float mix = 0.0f;

            // 1. PrzydŸwiêk cewek (50 Hz + lekka harmoniczna)
            if (humLevel > 0.001f) {
                double s50  = std::sin(impl->humPhase);
                double s150 = std::sin(impl->humPhase * 3.0);
                mix += static_cast<float>(s50 * 0.7 + s150 * 0.3) * humLevel * 0.08f;
                impl->humPhase += 2.0 * 3.141592653589793 * 50.0 / sr;
                if (impl->humPhase > 6.283185307179586) impl->humPhase -= 6.283185307179586;
            }

            // 2. Têtno gdy wróg blisko
            if (threat > 0.05f) {
                impl->heartbeatTimer += dt;
                if (impl->heartbeatTimer >= beatPeriod) {
                    impl->heartbeatTimer -= beatPeriod;
                    impl->heartbeatPulse = 1.0;
                }
                if (impl->heartbeatPulse > 0.0001) {
                    float env = static_cast<float>(std::exp(-impl->heartbeatPulse * 14.0));
                    float sub = std::sin(impl->heartbeatPulse * 6.2831853f * 1.4f);
                    mix += sub * env * threat * 0.18f;
                    impl->heartbeatPulse = std::max(0.0, impl->heartbeatPulse - dt * 4.5);
                }
            }



            // 3. Zdarzenia jednorazowe
            for (auto& v : impl->voices) {
                if (v.type == AudioEventType::None) continue;
                if (v.delayLeft > 0.0f) {
                    v.delayLeft -= dt;
                    continue;
                }
                v.age += dt;
                if (v.age >= v.duration) {
                    v.type = AudioEventType::None;
                    continue;
                }

                float p = v.age / v.duration;
                float env = 1.0f - p;
                float n = nextNoise(v.rng);

                switch (v.type) {
                    case AudioEventType::Thunder: {
                        // Przefiltrowany szum grzmotu
                        impl->lpState = impl->lpState + 0.025f * (n - impl->lpState);
                        mix += impl->lpState * env * env * v.intensity * 0.7f;
                        break;
                    }
                    case AudioEventType::CoilZap: {
                        mix += n * env * v.intensity * 0.25f;
                        break;
                    }
                    case AudioEventType::DialClick: {
                        float click = std::sin(v.age * 6.2831853f * 950.0f) * env * env;
                        mix += click * v.intensity * 0.2f;
                        break;
                    }
                    case AudioEventType::Pickup: {
                        float freq = 320.0f + p * 420.0f;
                        mix += std::sin(v.age * 6.2831853f * freq) * env * v.intensity * 0.18f;
                        break;
                    }
                    case AudioEventType::DoorUnlock: {
                        float freq = 140.0f + (p > 0.5f ? 90.0f : 0.0f);
                        mix += std::sin(v.age * 6.2831853f * freq) * env * v.intensity * 0.22f;
                        break;
                    }
                    case AudioEventType::PuzzleSolved: {
                        float freq = 220.0f * (1.0f + std::floor(p * 3.0f) * 0.25f);
                        mix += std::sin(v.age * 6.2831853f * freq) * env * v.intensity * 0.2f;
                        break;
                    }
                    default: break;
                }
            }

            if (isMuted) mix = 0.0f;
            // Miêkkie ograniczenie, ¿eby nie przesterowaæ
            mix = std::tanh(mix);

            out[i * 2 + 0] = mix;
            out[i * 2 + 1] = mix;
        }
    }
};

bool AudioSystem::init() {
    impl = new Impl();

    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format   = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate        = 48000;
    cfg.dataCallback      = Impl::callback;
    cfg.pUserData         = impl;

    if (ma_device_init(nullptr, &cfg, &impl->device) != MA_SUCCESS) {
        delete impl;
        impl = nullptr;
        return false;
    }
    impl->deviceInited = true;

    if (ma_device_start(&impl->device) != MA_SUCCESS) {
        shutdown();
        return false;
    }

    ready.store(true, std::memory_order_release);
    return true;
}

void AudioSystem::shutdown() {
    ready.store(false, std::memory_order_release);
    if (impl) {
        if (impl->deviceInited) {
            ma_device_uninit(&impl->device);
        }
        delete impl;
        impl = nullptr;
    }
}

void AudioSystem::submitFrame(const AudioFrameInput& input,
                              const AudioEvent* events,
                              int eventCount) {
    if (!ready.load(std::memory_order_acquire) || !impl) return;

    impl->targetBpm.store(input.targetBpm, std::memory_order_relaxed);
    impl->coilHum.store(input.coilHum, std::memory_order_relaxed);
    impl->ghostThreat.store(input.ghostThreat, std::memory_order_relaxed);
    impl->muted.store(input.muted, std::memory_order_relaxed);

    for (int i = 0; i < eventCount; ++i) {
        impl->pushEvent(events[i]);
    }
}
}
