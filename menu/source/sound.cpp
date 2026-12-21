// SPDX-License-Identifier: GPL-2.0-or-later

#include "sound.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#ifdef __SWITCH__
#include <switch.h>
#endif

#include "lang.h" // (last: its _() is a macro)

namespace Sound {
namespace {

int g_rate = 48000;                // (the output's rate: what every sound is made at)
using Pcm = std::vector<int16_t>;  // stereo frames, one after the other, at g_rate

std::uint32_t Le32(const std::uint8_t* p) {
    return p[0] | p[1] << 8 | p[2] << 16 | static_cast<std::uint32_t>(p[3]) << 24;
}
std::uint16_t Le16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>(p[0] | p[1] << 8);
}

// ---------------------------------------------------------------------------------------------
// WAV files: 16- or 8-bit PCM, or IMA ADPCM (Microsoft's, 4 bits a sample), mono or stereo

struct Wav {
    int format{}, channels{}, rate{}, bits{}, block{}, per_block{};
    long data_at{};
    std::uint32_t data_size{};
};

bool ReadHeader(std::FILE* f, Wav& w, std::string& why) {
    std::uint8_t h[12];
    if (std::fread(h, 1, 12, f) != 12 || std::memcmp(h, "RIFF", 4) != 0 || std::memcmp(h + 8, "WAVE", 4) != 0) {
        why = _("not a WAV file");
        return false;
    }
    bool fmt = false;
    for (;;) {
        std::uint8_t c[8];
        if (std::fread(c, 1, 8, f) != 8) {
            break;
        }
        const std::uint32_t n = Le32(c + 4);
        if (std::memcmp(c, "fmt ", 4) == 0) {
            std::uint8_t b[64] = {};
            const std::size_t take = std::min<std::uint32_t>(n, sizeof b);
            if (std::fread(b, 1, take, f) != take) {
                break;
            }
            w.format = Le16(b), w.channels = Le16(b + 2), w.rate = static_cast<int>(Le32(b + 4));
            w.block = Le16(b + 12), w.bits = Le16(b + 14);
            if (w.format == 0xFFFE && take >= 26) {
                w.format = Le16(b + 24); // (WAVE_FORMAT_EXTENSIBLE: its sub-format's first word)
            }
            if (w.format == 0x11 && take >= 20) {
                w.per_block = Le16(b + 18);
            }
            std::fseek(f, static_cast<long>(n - take + (n & 1)), SEEK_CUR);
            fmt = true;
        } else if (std::memcmp(c, "data", 4) == 0) {
            w.data_at = std::ftell(f);
            w.data_size = n;
            break;
        } else {
            std::fseek(f, static_cast<long>(n + (n & 1)), SEEK_CUR);
        }
    }
    if (!fmt || w.data_at <= 0) {
        why = _("empty or incomplete WAV file");
        return false;
    }
    const bool pcm = w.format == 1 && (w.bits == 16 || w.bits == 8);
    const bool adpcm = w.format == 0x11 && w.bits == 4 && w.block > 0 && w.per_block > 1;
    if (!pcm && !adpcm) {
        why = _("unsupported WAV encoding (requires 8/16-bit PCM or IMA ADPCM)");
        return false;
    }
    if (w.channels < 1 || w.channels > 2 || w.rate < 8000 || w.rate > 192000) {
        why = _("unsupported WAV channels or sample rate");
        return false;
    }
    return true;
}

constexpr int kStep[89] = {7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,    28,
                           31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,   118,
                           130,   143,   157,   173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,   494,
                           544,   598,   658,   724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,
                           2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,
                           9493,  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
constexpr int kIndex[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

int Adpcm(int& pred, int& index, int nibble) {
    const int step = kStep[index];
    int diff = step >> 3;
    if (nibble & 1) {
        diff += step >> 2;
    }
    if (nibble & 2) {
        diff += step >> 1;
    }
    if (nibble & 4) {
        diff += step;
    }
    pred = std::clamp(nibble & 8 ? pred - diff : pred + diff, -32768, 32767);
    index = std::clamp(index + kIndex[nibble & 7], 0, 88);
    return pred;
}

/// A WAV file's frames, in order, as stereo 16-bit (a mono file's on both sides).
struct Source {
    std::FILE* f{};
    Wav w;
    std::uint32_t left{};
    std::vector<int16_t> frames;
    std::size_t at{};

    ~Source() {
        if (f) {
            std::fclose(f);
        }
    }
    bool Open(const std::string& path, std::string& why) {
        f = std::fopen(path.c_str(), "rb");
        if (!f) {
            why = _("could not open file");
            return false;
        }
        if (!ReadHeader(f, w, why)) {
            return false;
        }
        left = w.data_size;
        return true;
    }
    bool Rewind() {
        frames.clear();
        at = 0;
        left = w.data_size;
        return std::fseek(f, w.data_at, SEEK_SET) == 0;
    }
    bool Refill() {
        frames.clear();
        at = 0;
        if (left == 0) {
            return false;
        }
        if (w.format == 1) {
            const std::uint32_t frame = static_cast<std::uint32_t>(w.channels * w.bits / 8);
            std::vector<std::uint8_t> b(std::min<std::uint32_t>(left, 4096 * frame) / frame * frame);
            const std::size_t n = std::fread(b.data(), 1, b.size(), f) / frame * frame;
            if (n == 0) {
                left = 0;
                return false;
            }
            left -= static_cast<std::uint32_t>(n);
            frames.reserve(n / frame * 2);
            for (std::size_t p = 0; p < n; p += frame) {
                int s[2];
                for (int c = 0; c < w.channels; ++c) {
                    s[c] = w.bits == 16 ? static_cast<int16_t>(Le16(&b[p + c * 2])) : (b[p + c] - 128) << 8;
                }
                frames.push_back(static_cast<int16_t>(s[0]));
                frames.push_back(static_cast<int16_t>(w.channels == 2 ? s[1] : s[0]));
            }
            return true;
        }
        // IMA ADPCM: a block at a time, each channel's predictor and step in its header
        std::vector<std::uint8_t> b(std::min<std::uint32_t>(left, static_cast<std::uint32_t>(w.block)));
        const std::size_t n = std::fread(b.data(), 1, b.size(), f);
        left = n < b.size() ? 0 : left - static_cast<std::uint32_t>(n);
        const int ch = w.channels;
        if (n < static_cast<std::size_t>(4 * ch)) {
            return false;
        }
        int pred[2] = {}, index[2] = {};
        std::vector<int16_t> out[2];
        for (int c = 0; c < ch; ++c) {
            pred[c] = static_cast<int16_t>(Le16(&b[4 * c]));
            index[c] = std::clamp(static_cast<int>(b[4 * c + 2]), 0, 88);
            out[c].push_back(static_cast<int16_t>(pred[c]));
        }
        std::size_t p = 4 * ch;
        if (ch == 1) {
            for (; p < n; ++p) {
                out[0].push_back(static_cast<int16_t>(Adpcm(pred[0], index[0], b[p] & 15)));
                out[0].push_back(static_cast<int16_t>(Adpcm(pred[0], index[0], b[p] >> 4)));
            }
        } else {
            for (; p + 8 <= n; p += 8) {
                for (int c = 0; c < 2; ++c) {
                    for (int k = 0; k < 4; ++k) {
                        const std::uint8_t byte = b[p + c * 4 + k];
                        out[c].push_back(static_cast<int16_t>(Adpcm(pred[c], index[c], byte & 15)));
                        out[c].push_back(static_cast<int16_t>(Adpcm(pred[c], index[c], byte >> 4)));
                    }
                }
            }
        }
        std::size_t count = std::min<std::size_t>(out[0].size(), static_cast<std::size_t>(w.per_block));
        if (ch == 2) {
            count = std::min(count, out[1].size());
        }
        frames.reserve(count * 2);
        for (std::size_t k = 0; k < count; ++k) {
            frames.push_back(out[0][k]);
            frames.push_back(out[ch == 2 ? 1 : 0][k]);
        }
        return count > 0;
    }
    bool Next(int16_t& l, int16_t& r) {
        while (at * 2 >= frames.size()) {
            if (!Refill()) {
                return false;
            }
        }
        l = frames[at * 2], r = frames[at * 2 + 1];
        ++at;
        return true;
    }
};

/// A source at the output's rate (linear between its frames), from its start again at its end when it loops.
struct Stream {
    Source src;
    bool loop{};
    float volume{1.0f};
    std::string file;
    double step{1.0}, pos{};
    int16_t a[2]{}, b[2]{};
    bool primed{};

    bool Pull(int16_t* f) {
        if (src.Next(f[0], f[1])) {
            return true;
        }
        return loop && src.Rewind() && src.Next(f[0], f[1]);
    }
    bool Frame(float& l, float& r) {
        if (!primed) {
            if (!Pull(a)) {
                return false;
            }
            if (!Pull(b)) {
                b[0] = a[0], b[1] = a[1];
            }
            primed = true;
        }
        while (pos >= 1.0) {
            a[0] = b[0], a[1] = b[1];
            if (!Pull(b)) {
                return false;
            }
            pos -= 1.0;
        }
        const float t = static_cast<float>(pos);
        l = a[0] + (b[0] - a[0]) * t;
        r = a[1] + (b[1] - a[1]) * t;
        pos += step;
        return true;
    }
};

// ---------------------------------------------------------------------------------------------
// The menu's own effects: tones, made here

struct Note {
    float from, to; // (Hz, sliding)
    float ms, volume;
    int wave;       // 0 sine, 1 triangle, 2 square, 3 noise
};

Pcm Make(std::initializer_list<Note> notes) {
    Pcm out;
    unsigned seed = 12345;
    for (const Note& n : notes) {
        const int frames = static_cast<int>(n.ms * g_rate / 1000.0f);
        double phase = 0.0;
        for (int i = 0; i < frames; ++i) {
            const float t = static_cast<float>(i) / std::max(1, frames - 1);
            const float freq = n.from + (n.to - n.from) * t;
            phase += freq / g_rate;
            const double x = phase - std::floor(phase);
            float v = 0.0f;
            switch (n.wave) {
            case 1:
                v = static_cast<float>(x < 0.5 ? 4 * x - 1 : 3 - 4 * x);
                break;
            case 2:
                v = x < 0.5 ? 0.6f : -0.6f;
                break;
            case 3:
                seed = seed * 1103515245u + 12345u;
                v = static_cast<float>((seed >> 16) & 0x7FFF) / 16384.0f - 1.0f;
                break;
            default:
                v = static_cast<float>(std::sin(phase * 6.283185307179586));
                break;
            }
            // (a quick rise, then dying away)
            const float attack = std::min(1.0f, i / (0.002f * g_rate));
            const float env = attack * std::exp(-4.5f * t);
            const int16_t s = static_cast<int16_t>(std::clamp(v * env * n.volume * 32767.0f, -32767.0f, 32767.0f));
            out.push_back(s);
            out.push_back(s);
        }
    }
    return out;
}

std::map<std::string, std::shared_ptr<const Pcm>> OwnEffects() {
    std::map<std::string, std::shared_ptr<const Pcm>> e;
    const auto put = [&](const char* name, Pcm pcm) { e[name] = std::make_shared<const Pcm>(std::move(pcm)); };
    put("move", Make({{1480, 1400, 28, 0.20f, 0}}));
    put("focus", Make({{1100, 1050, 24, 0.16f, 0}}));
    put("select", Make({{784, 784, 45, 0.24f, 1}, {1175, 1175, 80, 0.24f, 1}}));
    put("start", Make({{659, 659, 60, 0.24f, 1}, {880, 880, 60, 0.24f, 1}, {1319, 1319, 140, 0.26f, 1}}));
    put("back", Make({{880, 560, 80, 0.20f, 1}}));
    put("close", Make({{880, 560, 80, 0.18f, 1}}));
    put("open", Make({{560, 880, 70, 0.20f, 1}}));
    put("page", Make({{300, 900, 90, 0.10f, 3}}));
    put("style", Make({{1047, 1047, 50, 0.18f, 0}, {1568, 1568, 110, 0.18f, 0}}));
    put("carry", Make({{523, 784, 60, 0.20f, 1}}));
    put("drop", Make({{784, 523, 60, 0.20f, 1}}));
    put("error", Make({{220, 220, 90, 0.16f, 2}, {196, 196, 140, 0.16f, 2}}));
    put("ask", Make({{1175, 1175, 60, 0.20f, 0}, {988, 988, 100, 0.20f, 0}}));
    put("toggle", Make({{1568, 1568, 22, 0.16f, 0}}));
    return e;
}

/// A whole WAV file at the output's rate (at most ten seconds of it), for an effect.
std::shared_ptr<const Pcm> LoadEffect(const std::string& path, std::string& why) {
    Stream s;
    if (!s.src.Open(path, why)) {
        return nullptr;
    }
    s.step = static_cast<double>(s.src.w.rate) / g_rate;
    Pcm out;
    float l = 0, r = 0;
    const std::size_t most = static_cast<std::size_t>(g_rate) * 10;
    while (out.size() / 2 < most && s.Frame(l, r)) {
        out.push_back(static_cast<int16_t>(l));
        out.push_back(static_cast<int16_t>(r));
    }
    if (out.empty()) {
        why = _("has no sound in it");
        return nullptr;
    }
    return std::make_shared<const Pcm>(std::move(out));
}

// ---------------------------------------------------------------------------------------------
// The mix

struct Voice {
    std::shared_ptr<const Pcm> pcm;
    std::size_t at{};
    float volume{1.0f};
};

std::mutex g_mutex;
std::vector<Voice> g_voices;
std::shared_ptr<Stream> g_music;
std::map<std::string, std::shared_ptr<const Pcm>> g_own, g_style;
std::map<std::string, std::string> g_style_files;
float g_style_volume = 1.0f;
float g_effects = 0.65f, g_music_level = 0.65f;
std::string g_problems;
std::atomic<bool> g_running{false};
std::thread g_thread;

// (a movie's sound: a ring of stereo frames, filled by the movie's thread, emptied by the mixer)
constexpr std::size_t kMovieFrames = 48000 * 2;
std::mutex g_movie_mutex;
std::vector<std::int16_t> g_movie(kMovieFrames * 2);
std::size_t g_movie_read{}, g_movie_count{};
std::atomic<std::uint64_t> g_movie_played{0};
std::atomic<bool> g_movie_paused{false};

// (a banner's sound: one at a time, looped from its loop's frame, or once)
struct JingleNow {
    std::shared_ptr<const Pcm> pcm;
    std::size_t at{};
    long long loop_from{-1};
    float volume{1.0f};
};
JingleNow g_jingle;

[[maybe_unused]] void Mix(int16_t* out, int frames) {
    std::vector<float> acc(static_cast<std::size_t>(frames) * 2, 0.0f);
    std::shared_ptr<Stream> music;
    float music_level = 0.0f;
    {
        std::lock_guard lock{g_mutex};
        if (g_jingle.pcm) {
            const Pcm& p = *g_jingle.pcm;
            const std::size_t n = p.size() / 2;
            const float vol = g_jingle.volume * std::max(g_effects, 0.5f);
            for (int i = 0; i < frames; ++i) {
                if (g_jingle.at >= n) {
                    if (g_jingle.loop_from < 0 || static_cast<std::size_t>(g_jingle.loop_from) >= n) {
                        g_jingle.pcm.reset();
                        break;
                    }
                    g_jingle.at = static_cast<std::size_t>(g_jingle.loop_from);
                }
                acc[i * 2] += p[g_jingle.at * 2] * vol;
                acc[i * 2 + 1] += p[g_jingle.at * 2 + 1] * vol;
                ++g_jingle.at;
            }
        }
        for (Voice& v : g_voices) {
            const Pcm& p = *v.pcm;
            const float vol = v.volume * g_effects;
            for (int i = 0; i < frames && v.at * 2 < p.size(); ++i, ++v.at) {
                acc[i * 2] += p[v.at * 2] * vol;
                acc[i * 2 + 1] += p[v.at * 2 + 1] * vol;
            }
        }
        g_voices.erase(std::remove_if(g_voices.begin(), g_voices.end(), [](const Voice& v) { return v.at * 2 >= v.pcm->size(); }),
                       g_voices.end());
        music = g_music;
        music_level = g_music_level * (g_jingle.pcm ? 0.2f : 1.0f); // (a banner's sound over the music)
    }
    if (music && music_level > 0.0f) {
        // (read and made off the lock: only this thread moves a stream on)
        const float vol = music->volume * music_level;
        float l = 0, r = 0;
        for (int i = 0; i < frames; ++i) {
            if (!music->Frame(l, r)) {
                std::lock_guard lock{g_mutex};
                if (g_music == music) {
                    g_music.reset(); // (its end, not looping)
                }
                break;
            }
            acc[i * 2] += l * vol;
            acc[i * 2 + 1] += r * vol;
        }
    }
    if (!g_movie_paused) {
        std::lock_guard lock{g_movie_mutex};
        const std::size_t n = std::min<std::size_t>(g_movie_count, static_cast<std::size_t>(frames));
        for (std::size_t i = 0; i < n; ++i) {
            const std::size_t at = (g_movie_read + i) % kMovieFrames;
            acc[i * 2] += g_movie[at * 2];
            acc[i * 2 + 1] += g_movie[at * 2 + 1];
        }
        g_movie_read = (g_movie_read + n) % kMovieFrames;
        g_movie_count -= n;
        g_movie_played += n;
    }
    for (int i = 0; i < frames * 2; ++i) {
        out[i] = static_cast<int16_t>(std::clamp(acc[i], -32767.0f, 32767.0f));
    }
}

#ifdef __SWITCH__
constexpr int kFrames = 1024;                    // (21 ms a buffer)
constexpr std::size_t kBytes = kFrames * 2 * 2;  // (4096: as the output wants, a page's multiple)
constexpr int kBuffers = 4;
AudioOutBuffer g_buffers[kBuffers];
void* g_memory[kBuffers];

void Run() {
    while (g_running) {
        AudioOutBuffer* released = nullptr;
        u32 count = 0;
        const Result rc = audoutWaitPlayFinish(&released, &count, 100'000'000ULL);
        if (R_FAILED(rc) || released == nullptr || count == 0) {
            continue;
        }
        Mix(static_cast<int16_t*>(released->buffer), kFrames);
        audoutAppendAudioOutBuffer(released);
    }
}
#endif

} // namespace

bool Start(std::string& why) {
#ifdef __SWITCH__
    if (g_running) {
        return true;
    }
    Result rc = audoutInitialize();
    if (R_SUCCEEDED(rc)) {
        rc = audoutStartAudioOut();
        if (R_FAILED(rc)) {
            audoutExit();
        }
    }
    if (R_FAILED(rc)) {
        char text[64];
        std::snprintf(text, sizeof text, _("could not initialize audio output (%04u-%04u)"), 2000 + R_MODULE(rc), R_DESCRIPTION(rc));
        why = text;
        return false;
    }
    g_rate = static_cast<int>(audoutGetSampleRate());
    if (g_rate < 8000) {
        g_rate = 48000;
    }
    {
        std::lock_guard lock{g_mutex};
        g_own = OwnEffects();
    }
    for (int k = 0; k < kBuffers; ++k) {
        g_memory[k] = std::aligned_alloc(0x1000, kBytes);
        std::memset(g_memory[k], 0, kBytes);
        g_buffers[k] = AudioOutBuffer{};
        g_buffers[k].buffer = g_memory[k];
        g_buffers[k].buffer_size = kBytes;
        g_buffers[k].data_size = kBytes;
        audoutAppendAudioOutBuffer(&g_buffers[k]);
    }
    g_running = true;
    g_thread = std::thread{Run};
    return true;
#else
    why = _("audio disabled in preview build");
    std::lock_guard lock{g_mutex};
    g_own = OwnEffects();
    return false;
#endif
}

void Stop() {
#ifdef __SWITCH__
    if (!g_running) {
        return;
    }
    g_running = false;
    if (g_thread.joinable()) {
        g_thread.join();
    }
    audoutStopAudioOut();
    audoutExit();
    for (void*& m : g_memory) {
        std::free(m);
        m = nullptr;
    }
#endif
    std::lock_guard lock{g_mutex};
    g_voices.clear();
    g_music.reset();
}

int Rate() {
    return g_rate;
}

bool Running() {
    return g_running;
}

int MovieRoom() {
    std::lock_guard lock{g_movie_mutex};
    return static_cast<int>(kMovieFrames - g_movie_count);
}

std::size_t MovieQueued() {
    std::lock_guard lock{g_movie_mutex};
    return g_movie_count;
}

void MovieFeed(const std::int16_t* frames, int count) {
    std::lock_guard lock{g_movie_mutex};
    const std::size_t n = std::min<std::size_t>(static_cast<std::size_t>(std::max(count, 0)), kMovieFrames - g_movie_count);
    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t at = (g_movie_read + g_movie_count + i) % kMovieFrames;
        g_movie[at * 2] = frames[i * 2];
        g_movie[at * 2 + 1] = frames[i * 2 + 1];
    }
    g_movie_count += n;
}

void MovieClear() {
    std::lock_guard lock{g_movie_mutex};
    g_movie_read = g_movie_count = 0;
    g_movie_played = 0;
}

std::uint64_t MoviePlayed() {
    return g_movie_played;
}

void MoviePause(bool paused) {
    g_movie_paused = paused;
}

void Jingle(const std::int16_t* frames, std::size_t count, int rate, long long loop_from, float volume) {
    if (!frames || count == 0 || rate <= 0) {
        StopJingle();
        return;
    }
    // (to the output's rate, linearly: a banner's sound is a few seconds at 32000 Hz or so)
    const double step = static_cast<double>(rate) / g_rate;
    const std::size_t most = std::min<std::size_t>(static_cast<std::size_t>(count / step), static_cast<std::size_t>(g_rate) * 60);
    Pcm out(most * 2);
    for (std::size_t i = 0; i < most; ++i) {
        const double at = i * step;
        const std::size_t a = std::min(static_cast<std::size_t>(at), count - 1), b = std::min(a + 1, count - 1);
        const float t = static_cast<float>(at - static_cast<double>(a));
        for (int c = 0; c < 2; ++c) {
            out[i * 2 + c] = static_cast<int16_t>(frames[a * 2 + c] * (1.0f - t) + frames[b * 2 + c] * t);
        }
    }
    auto pcm = std::make_shared<const Pcm>(std::move(out));
    std::lock_guard lock{g_mutex};
    g_jingle = {pcm, 0, loop_from < 0 ? -1 : static_cast<long long>(loop_from / step), std::clamp(volume, 0.0f, 1.0f)};
}

void StopJingle() {
    std::lock_guard lock{g_mutex};
    g_jingle = {};
}

void Effect(const std::string& name) {
    if (!g_running) {
        return;
    }
    std::lock_guard lock{g_mutex};
    if (g_effects <= 0.0f) {
        return;
    }
    std::shared_ptr<const Pcm> pcm;
    float volume = 1.0f;
    if (auto it = g_style.find(name); it != g_style.end()) {
        pcm = it->second;
        volume = g_style_volume;
    } else if (auto own = g_own.find(name); own != g_own.end()) {
        pcm = own->second;
    }
    if (!pcm) {
        return;
    }
    // (the same effect again at once: the one before gives way to it)
    g_voices.erase(std::remove_if(g_voices.begin(), g_voices.end(), [&](const Voice& v) { return v.pcm == pcm; }), g_voices.end());
    if (g_voices.size() >= 8) {
        g_voices.erase(g_voices.begin());
    }
    g_voices.push_back({pcm, 0, volume});
}

void UseEffects(const std::map<std::string, std::string>& files, float volume) {
    {
        std::lock_guard lock{g_mutex};
        if (files == g_style_files) {
            g_style_volume = volume;
            return;
        }
    }
    std::map<std::string, std::shared_ptr<const Pcm>> loaded;
    std::string problems;
    for (const auto& [name, path] : files) {
        std::string why;
        if (auto pcm = LoadEffect(path, why)) {
            loaded[name] = std::move(pcm);
        } else {
            problems += _("sound \"") + name + "\" (" + path + "): " + why + "\n";
        }
    }
    std::lock_guard lock{g_mutex};
    g_style = std::move(loaded);
    g_style_files = files;
    g_style_volume = volume;
    g_problems += problems;
}

void Music(const std::string& file, float volume, bool loop) {
    {
        std::lock_guard lock{g_mutex};
        if (g_music && g_music->file == file) {
            g_music->volume = volume;
            g_music->loop = loop;
            return;
        }
        if (file.empty()) {
            g_music.reset();
            return;
        }
    }
    auto s = std::make_shared<Stream>();
    std::string why;
    if (!s->src.Open(file, why)) {
        std::lock_guard lock{g_mutex};
        g_music.reset();
        g_problems += _("music (") + file + "): " + why + "\n";
        return;
    }
    s->file = file;
    s->volume = std::clamp(volume, 0.0f, 1.0f);
    s->loop = loop;
    s->step = static_cast<double>(s->src.w.rate) / g_rate;
    std::lock_guard lock{g_mutex};
    g_music = std::move(s);
}

void Levels(float effects, float music) {
    std::lock_guard lock{g_mutex};
    g_effects = std::clamp(effects, 0.0f, 1.0f);
    g_music_level = std::clamp(music, 0.0f, 1.0f);
}

std::string Problems() {
    std::lock_guard lock{g_mutex};
    std::string out;
    out.swap(g_problems);
    return out;
}

} // namespace Sound
