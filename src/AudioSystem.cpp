#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#include "AudioSystem.h"

#include <atomic>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace fk {
    constexpr int MAX_PENDING_EVENTS = 32;
    constexpr int MAX_VOICES         = 12;
    constexpr int EVENT_TYPE_COUNT   = static_cast<int>(AudioEventType::Count);

    struct WavSample {
        std::vector<float> pcm; // stereo, 48000 Hz, f32
        ma_uint64 frames = 0;
    };

    struct ActiveVoice {
        AudioEventType type    = AudioEventType::None;
        float delayLeft        = 0.0f;
        float age              = 0.0f;
        float duration         = 0.0f;
        float intensity        = 1.0f;
        float pitchRatio       = 1.0f;
        uint32_t rng           = 0x12345678u;
        const WavSample* sample = nullptr;
        double fracCursor      = 0.0;
    };

    inline uint32_t nextRng(uint32_t& state) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }

    inline float nextNoise(uint32_t& state) {
        uint32_t s = nextRng(state);
        return (static_cast<float>(s & 0x00FFFFFFu) / 8388608.0f) - 1.0f;
    }

    inline int eventIndex(AudioEventType t) {
        const int idx = static_cast<int>(t);
        return (idx >= 0 && idx < EVENT_TYPE_COUNT) ? idx : 0;
    }

    constexpr std::array<float, EVENT_TYPE_COUNT> GAIN_BY_TYPE = {
        0.00f, // None
        0.90f, // Thunder
        0.65f, // CoilZap
        0.45f, // DialClick
        0.60f, // Pickup
        0.75f, // DoorUnlock
        0.70f, // PuzzleSolved
        0.70f, // ShovelDig
        0.85f, // PickaxeBreak
        0.75f, // KeyUnlock
        0.75f, // EnemyHit
        0.90f, // EnemyKill
        0.80f, // PlayerHurt
        0.95f, // PlayerDeath
        0.65f  // CalmPotion
    };

    constexpr std::array<float, EVENT_TYPE_COUNT> PITCH_JITTER_BY_TYPE = {
        0.00f, // None
        0.03f, // Thunder
        0.06f, // CoilZap
        0.08f, // DialClick
        0.05f, // Pickup
        0.04f, // DoorUnlock
        0.02f, // PuzzleSolved
        0.08f, // ShovelDig
        0.06f, // PickaxeBreak
        0.03f, // KeyUnlock
        0.09f, // EnemyHit
        0.03f, // EnemyKill
        0.04f, // PlayerHurt
        0.00f, // PlayerDeath
        0.02f  // CalmPotion
    };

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
        double humPhase       = 0.0;
        double heartbeatTimer = 0.0;
        double heartbeatPulse = 0.0;
        uint32_t synthRng     = 0x9E3779B9u;

        std::array<std::vector<WavSample>, EVENT_TYPE_COUNT> samplesByType{};
        std::array<size_t, EVENT_TYPE_COUNT> roundRobin{};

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

                int slot = -1;
                for (int i = 0; i < MAX_VOICES; ++i) {
                    if (voices[i].type == AudioEventType::None) {
                        slot = i;
                        break;
                    }
                }
                if (slot < 0 && ev.type == AudioEventType::DialClick) {
                    for (int i = 0; i < MAX_VOICES; ++i) {
                        if (voices[i].type == AudioEventType::DialClick) {
                            slot = i;
                            break;
                        }
                    }
                }
                if (slot < 0) continue;

                ActiveVoice& v = voices[slot];
                v.type       = ev.type;
                v.delayLeft  = ev.delay < 0.0f ? 0.0f : ev.delay;
                v.age        = 0.0f;
                v.intensity  = std::max(ev.intensity, 0.5f);
                v.rng        = nextRng(synthRng) ^ (v.rng + 0x27D4EB2Du);
                v.sample     = nullptr;
                v.fracCursor = 0.0;
                v.pitchRatio = 1.0f;

                const int idx = eventIndex(ev.type);
                const float jitter = PITCH_JITTER_BY_TYPE[idx];
                if (jitter > 0.0f) {
                    const float u = static_cast<float>(nextRng(synthRng) & 0xFFFFu) / 65535.0f;
                    v.pitchRatio = 1.0f + (u * 2.0f - 1.0f) * jitter;
                }

                if (!samplesByType[idx].empty()) {
                    auto& pool = samplesByType[idx];
                    v.sample = &pool[roundRobin[idx] % pool.size()];
                    ++roundRobin[idx];
                    v.duration = static_cast<float>(v.sample->frames) / (48000.0f * v.pitchRatio);
                } else {
                    switch (ev.type) {
                        case AudioEventType::Thunder:      v.duration = 1.60f; break;
                        case AudioEventType::CoilZap:      v.duration = 0.22f; break;
                        case AudioEventType::DialClick:    v.duration = 0.04f; break;
                        case AudioEventType::Pickup:       v.duration = 0.18f; break;
                        case AudioEventType::DoorUnlock:   v.duration = 0.45f; break;
                        case AudioEventType::PuzzleSolved: v.duration = 0.90f; break;
                        case AudioEventType::ShovelDig:    v.duration = 0.35f; break;
                        case AudioEventType::PickaxeBreak: v.duration = 0.55f; break;
                        case AudioEventType::KeyUnlock:    v.duration = 0.40f; break;
                        case AudioEventType::EnemyHit:     v.duration = 0.16f; break;
                        case AudioEventType::EnemyKill:    v.duration = 0.50f; break;
                        case AudioEventType::PlayerHurt:   v.duration = 0.28f; break;
                        case AudioEventType::PlayerDeath:  v.duration = 1.20f; break;
                        case AudioEventType::CalmPotion:   v.duration = 0.70f; break;
                        default:                           v.duration = 0.0f;  break;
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

            const bool  isMuted     = impl->muted.load(std::memory_order_relaxed);
            const float bpm         = impl->targetBpm.load(std::memory_order_relaxed);
            const float humLevel    = impl->coilHum.load(std::memory_order_relaxed);
            const float threat      = impl->ghostThreat.load(std::memory_order_relaxed);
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

                    const int idx = eventIndex(v.type);
                    const float gain = GAIN_BY_TYPE[idx] * v.intensity;

                    if (v.sample != nullptr) {
                        const size_t i0 = static_cast<size_t>(v.fracCursor);
                        if (i0 + 1 < v.sample->frames) {
                            const float frac = static_cast<float>(v.fracCursor - static_cast<double>(i0));
                            const float* p0 = &v.sample->pcm[i0 * 2];
                            const float* p1 = &v.sample->pcm[(i0 + 1) * 2];
                            mixL += (p0[0] + (p1[0] - p0[0]) * frac) * gain;
                            mixR += (p0[1] + (p1[1] - p0[1]) * frac) * gain;
                            v.fracCursor += static_cast<double>(v.pitchRatio);
                            continue;
                        }
                        v.type = AudioEventType::None;
                        v.sample = nullptr;
                        v.fracCursor = 0.0;
                        continue;
                    }

                    v.age += dt;
                    if (v.age >= v.duration) {
                        v.type = AudioEventType::None;
                        continue;
                    }

                    const float p   = v.age / v.duration;
                    const float env = 1.0f - p;
                    const float n   = nextNoise(v.rng);

                    switch (v.type) {
                        case AudioEventType::Thunder:      mix += n * env * v.intensity * 0.35f; break;
                        case AudioEventType::CoilZap:      mix += n * env * v.intensity * 0.25f; break;
                        case AudioEventType::DialClick:    mix += std::sin(v.age * 6.2831853f * 950.0f) * env * env * v.intensity * 0.20f; break;
                        case AudioEventType::Pickup:       mix += std::sin(v.age * 6.2831853f * (320.0f + p * 420.0f)) * env * v.intensity * 0.18f; break;
                        case AudioEventType::DoorUnlock:   mix += std::sin(v.age * 6.2831853f * (140.0f + (p > 0.5f ? 90.0f : 0.0f))) * env * v.intensity * 0.22f; break;
                        case AudioEventType::PuzzleSolved: mix += std::sin(v.age * 6.2831853f * (220.0f * (1.0f + std::floor(p * 3.0f) * 0.25f))) * env * v.intensity * 0.20f; break;
                        case AudioEventType::ShovelDig:    mix += n * env * env * v.intensity * 0.28f; break;
                        case AudioEventType::PickaxeBreak: mix += n * env * v.intensity * 0.35f; break;
                        case AudioEventType::KeyUnlock:    mix += std::sin(v.age * 6.2831853f * (160.0f + (p > 0.4f ? 110.0f : 0.0f))) * env * v.intensity * 0.22f; break;
                        case AudioEventType::EnemyHit:     mix += std::sin(v.age * 6.2831853f * (190.0f - p * 90.0f)) * env * v.intensity * 0.25f; break;
                        case AudioEventType::EnemyKill:    mix += std::sin(v.age * 6.2831853f * (120.0f - p * 70.0f)) * env * v.intensity * 0.30f; break;
                        case AudioEventType::PlayerHurt:   mix += (n * 0.4f + std::sin(v.age * 6.2831853f * 160.0f) * 0.6f) * env * v.intensity * 0.30f; break;
                        case AudioEventType::PlayerDeath:  mix += std::sin(v.age * 6.2831853f * (110.0f * (1.0f - p * 0.65f))) * env * v.intensity * 0.32f; break;
                        case AudioEventType::CalmPotion:   mix += std::sin(v.age * 6.2831853f * (440.0f + std::sin(p * 6.2831853f) * 60.0f)) * env * v.intensity * 0.16f; break;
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

    namespace {
        bool loadWavStereo48k(const char* path, WavSample& out) {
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
    } // namespace

    bool AudioSystem::init() {
        impl = new Impl();

        ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
        cfg.playback.format   = ma_format_f32;
        cfg.playback.channels = 2;
        cfg.sampleRate        = 48000;
        cfg.dataCallback      = Impl::callback;
        cfg.pUserData         = impl;

        struct AssetSpec {
            AudioEventType type;
            const char* path;
        };

        const AssetSpec assets[] = {
            { AudioEventType::Thunder,      "assets/audio/thunder_01.wav" },
            { AudioEventType::Thunder,      "assets/audio/thunder_02.wav" },
            { AudioEventType::Thunder,      "assets/audio/thunder_03.wav" },
            { AudioEventType::CoilZap,      "assets/audio/coil_zap_01.wav" },
            { AudioEventType::DialClick,    "assets/audio/dial_click_01.wav" },
            { AudioEventType::Pickup,       "assets/audio/pickup_01.wav" },
            { AudioEventType::DoorUnlock,   "assets/audio/door_unlock_01.wav" },
            { AudioEventType::PuzzleSolved, "assets/audio/puzzle_solved_01.wav" },
            { AudioEventType::ShovelDig,    "assets/audio/shovel_dig_01.wav" },
            { AudioEventType::PickaxeBreak, "assets/audio/pickaxe_break_01.wav" },
            { AudioEventType::KeyUnlock,    "assets/audio/key_unlock_01.wav" },
            { AudioEventType::EnemyHit,     "assets/audio/enemy_hit_01.wav" },
            { AudioEventType::EnemyKill,    "assets/audio/enemy_kill_01.wav" },
            { AudioEventType::PlayerHurt,   "assets/audio/player_hurt_01.wav" },
            { AudioEventType::PlayerDeath,  "assets/audio/player_death_01.wav" },
            { AudioEventType::CalmPotion,   "assets/audio/calm_potion_01.wav" }
        };

        for (const auto& spec : assets) {
            WavSample s;
            const bool ok = loadWavStereo48k(spec.path, s);
            std::printf("[Audio] %s: %s (%llu frames)\n",
                        ok ? "LOADED" : "FAILED", spec.path, static_cast<unsigned long long>(s.frames));
            if (FILE* f = std::fopen("audio_debug.txt", "a")) {
                std::fprintf(f, "[Audio] %s: %s (%llu frames)\n",
                             ok ? "LOADED" : "FAILED", spec.path, static_cast<unsigned long long>(s.frames));
                std::fclose(f);
            }
            if (ok) {
                impl->samplesByType[eventIndex(spec.type)].push_back(std::move(s));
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
            for (auto& pool : impl->samplesByType) {
                pool.clear();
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
} // namespace fk
