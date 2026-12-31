#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#include "AudioSystem.h"

#include <cmath>
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <vector>
#include <string>

namespace fk {
    constexpr int MAX_PENDING_EVENTS = 32;
    constexpr int MAX_VOICES         = 8;

    struct ThunderSample {
        std::vector<float> pcm; // stereo, 48000 Hz, f32
        ma_uint64 frames = 0;
    };

    struct ActiveVoice {
        AudioEventType type = AudioEventType::None;
        float delayLeft  = 0.0f;
        float age        = 0.0f;
        float duration   = 0.0f;
        float intensity  = 1.0f;
        uint32_t rng     = 0x12345678u;
        const ThunderSample* sample = nullptr;
        ma_uint64 cursor = 0;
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

    // Prosta kolejka wejściowa z wątku gry do wątku audio
    std::atomic<uint32_t> writeIdx{0};
    std::atomic<uint32_t> readIdx{0};
    AudioEvent ring[MAX_PENDING_EVENTS]{};

    // Stan syntezy (tylko wewnątrz callbacku audio)
    ActiveVoice voices[MAX_VOICES]{};
    double humPhase        = 0.0;
    double heartbeatTimer  = 0.0;
    double heartbeatPulse  = 0.0;
    float  lpState         = 0.0f;
    uint32_t synthRng      = 0x9E3779B9u;

    std::vector<ThunderSample> thunderSamples;
    size_t nextThunderIdx = 0;

    void pushEvent(const AudioEvent& ev) {
        uint32_t w = writeIdx.load(std::memory_order_relaxed);
        uint32_t next = (w + 1u) % MAX_PENDING_EVENTS;
        if (next == readIdx.load(std::memory_order_acquire)) {
            return; // kolejka pełna — pomiń zamiast blokować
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
                    v.sample    = nullptr;
                    v.cursor    = 0;

                    switch (ev.type) {
                        case AudioEventType::Thunder: {
                            if (!thunderSamples.empty()) {
                                v.sample   = &thunderSamples[nextThunderIdx % thunderSamples.size()];
                                ++nextThunderIdx;
                                v.cursor   = 0;
                                v.duration = static_cast<float>(v.sample->frames) / 48000.0f;
                            } else {
                                v.duration = 1.6f;
                            }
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
            float mix  = 0.0f;
            float mixL = 0.0f;
            float mixR = 0.0f;

            // 1. Przydźwięk cewek (50 Hz + lekka harmoniczna)
            if (humLevel > 0.001f) {
                double s50  = std::sin(impl->humPhase);
                double s150 = std::sin(impl->humPhase * 3.0);
                mix += static_cast<float>(s50 * 0.7 + s150 * 0.3) * humLevel * 0.08f;
                impl->humPhase += 2.0 * 3.141592653589793 * 50.0 / sr;
                if (impl->humPhase > 6.283185307179586) impl->humPhase -= 6.283185307179586;
            }

            // 2. Tętno gdy wróg blisko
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

                if (v.type == AudioEventType::Thunder && v.sample != nullptr) {
                    if (v.cursor < v.sample->frames) {
                        const float* frame = &v.sample->pcm[static_cast<size_t>(v.cursor) * 2];
                        float gain = v.intensity * 0.9f;
                        mixL += frame[0] * gain;
                        mixR += frame[1] * gain;
                        ++v.cursor;
                        if (v.cursor >= v.sample->frames) {
                            v.type = AudioEventType::None;
                            v.sample = nullptr;
                            v.cursor = 0;
                        }
                    } else {
                        v.type = AudioEventType::None;
                        v.sample = nullptr;
                        v.cursor = 0;
                    }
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
                        // fallback gdy nie udało się wczytać plików WAV
                        mix += n * env * v.intensity * 0.35f;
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

            float left  = mixL + mix;
            float right = mixR + mix;
            if (isMuted) {
                left  = 0.0f;
                right = 0.0f;
            }
            out[i * 2 + 0] = std::tanh(left);
            out[i * 2 + 1] = std::tanh(right);
        }
    }
};

bool loadWavStereo48k(const char* path, ThunderSample& out) {
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 2, 48000);
    ma_decoder decoder;
    if (ma_decoder_init_file(path, &cfg, &decoder) != MA_SUCCESS) {
        return false;
    }

    ma_uint64 totalFrames = 0;
    ma_decoder_get_length_in_pcm_frames(&decoder, &totalFrames);
    if (totalFrames == 0) {
        ma_decoder_uninit(&decoder);
        return false;
    }

    out.pcm.resize(static_cast<size_t>(totalFrames) * 2);
    ma_uint64 readFrames = 0;
    ma_decoder_read_pcm_frames(&decoder, out.pcm.data(), totalFrames, &readFrames);
    ma_decoder_uninit(&decoder);

    out.frames = readFrames;
    out.pcm.resize(static_cast<size_t>(readFrames) * 2);
    return out.frames > 0;
}

bool AudioSystem::init() {
    impl = new Impl();

    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format   = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate        = 48000;
    cfg.dataCallback      = Impl::callback;
    cfg.pUserData         = impl;

    const char* paths[3] = {
        "assets/audio/thunder_01.wav",
        "assets/audio/thunder_02.wav",
        "assets/audio/thunder_03.wav"
    };

    for (const char* p : paths) {
        ThunderSample s;
        bool ok = loadWavStereo48k(p, s);
        std::printf("[Audio] %s: %s (%llu frames)\n",
                    ok ? "LOADED" : "FAILED", p, static_cast<unsigned long long>(s.frames));
        if (FILE* f = std::fopen("audio_debug.txt", "a")) {
            std::fprintf(f, "[Audio] %s: %s (%llu frames)\n",
                         ok ? "LOADED" : "FAILED", p, static_cast<unsigned long long>(s.frames));
            std::fclose(f);
        }
        if (ok) {
            impl->thunderSamples.push_back(std::move(s));
        }
    }
    std::fflush(stdout);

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
        impl->thunderSamples.clear();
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
