// SPDX-License-Identifier: GPL-2.0-or-later

#include "media.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>

#include <sys/stat.h>

#include "library.h"
#include "sound.h"

#ifdef __SWITCH__
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/imgutils.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}
#endif

#include "lang.h" // (last: its _() is a macro)

namespace Media {

using namespace Flow;

using SwitchFrontend::Ui::Image;
using SwitchFrontend::Ui::u32;

namespace {

constexpr const char* kPictures = "/nx2-flow/cache/movies";
constexpr int kPictureW = 480;

std::string Lower(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}

// (a movie's picture in the cache: by its path and its size, so that another file of that name is made again)
std::string PictureFile(const std::string& path) {
    struct stat st {};
    const long long size = stat(OnCard(path).c_str(), &st) == 0 ? static_cast<long long>(st.st_size) : 0;
    std::uint64_t h = 1469598103934665603ULL;
    for (const char ch : path + "|" + std::to_string(size)) {
        h = (h ^ static_cast<unsigned char>(ch)) * 1099511628211ULL;
    }
    char name[40];
    std::snprintf(name, sizeof name, "%016llx", static_cast<unsigned long long>(h));
    return std::string{kPictures} + "/" + name;
}

[[maybe_unused]] bool ReadPicture(const std::string& file, Image& out) {
    std::FILE* f = std::fopen(OnCard(file + ".thumb").c_str(), "rb");
    if (!f) {
        return false;
    }
    unsigned char head[8];
    bool ok = std::fread(head, 1, 8, f) == 8 && std::memcmp(head, "NX2T", 4) == 0;
    if (ok) {
        const int w = head[4] | head[5] << 8, h = head[6] | head[7] << 8;
        ok = w > 0 && h > 0 && w <= 1920 && h <= 1080;
        if (ok) {
            out.w = w;
            out.h = h;
            out.px.resize(static_cast<std::size_t>(w) * h);
            ok = std::fread(out.px.data(), 4, out.px.size(), f) == out.px.size();
            out.gpu_id = 0;
        }
    }
    std::fclose(f);
    return ok;
}

bool WritePicture(const std::string& file, const Image& img) {
    MakeFolders(kPictures);
    std::FILE* f = std::fopen(OnCard(file + ".thumb").c_str(), "wb");
    if (!f) {
        return false;
    }
    const unsigned char head[8] = {'N', 'X', '2', 'T', static_cast<unsigned char>(img.w & 0xFF), static_cast<unsigned char>(img.w >> 8),
                                   static_cast<unsigned char>(img.h & 0xFF), static_cast<unsigned char>(img.h >> 8)};
    const bool ok = std::fwrite(head, 1, 8, f) == 8 && std::fwrite(img.px.data(), 4, img.px.size(), f) == img.px.size();
    std::fclose(f);
    return ok;
}

// ---------------------------------------------------------------------------------------------
// The clock the pictures follow: the sound played, or the time gone by (a movie without sound, or after its sound ended)

std::mutex g_mutex;
State g_state;
std::atomic<bool> g_paused{false};
std::atomic<bool> g_audio_clock{false};
double g_audio_base{};                   // (the second of the first frame of sound after the last jump)
double g_wall_pos{};                     // (the second at g_wall_at)
std::chrono::steady_clock::time_point g_wall_at;
constexpr double kOutputLag = 0.06;      // (what the audio output holds before it is heard)

double ClockLocked() {
    if (g_audio_clock && Sound::Running()) {
        return std::max(g_audio_base, g_audio_base + static_cast<double>(Sound::MoviePlayed()) / Sound::Rate() - kOutputLag);
    }
    if (g_paused) {
        return g_wall_pos;
    }
    return g_wall_pos + std::chrono::duration<double>(std::chrono::steady_clock::now() - g_wall_at).count();
}

void WallFrom(double pos) {
    g_wall_pos = pos;
    g_wall_at = std::chrono::steady_clock::now();
}

// The pictures decoded, in order, waiting for their time; and pixel buffers to reuse.
struct Shown {
    double pts{};
    int w{}, h{};
    std::vector<u32> px;
};
std::deque<Shown> g_frames;
std::vector<std::vector<u32>> g_spare;
constexpr std::size_t kMaxFrames = 6;

std::thread g_thread;
std::atomic<bool> g_run{false};
std::atomic<bool> g_playing{false}; // (the pictures' thread waits meanwhile)
std::atomic<double> g_seek_to{-1.0};

#ifdef __SWITCH__
// ---------------------------------------------------------------------------------------------
// FFmpeg

AVPixelFormat SoftwareFormat(AVCodecContext*, const AVPixelFormat* formats) {
    // (never the Switch 1's video decoder that this FFmpeg also knows: it isn't reached from here)
    for (const AVPixelFormat* f = formats; *f != AV_PIX_FMT_NONE; ++f) {
        const AVPixFmtDescriptor* d = av_pix_fmt_desc_get(*f);
        if (d && !(d->flags & AV_PIX_FMT_FLAG_HWACCEL)) {
            return *f;
        }
    }
    return AV_PIX_FMT_NONE;
}

struct Reader {
    AVFormatContext* fmt{};
    AVCodecContext* video{};
    AVCodecContext* audio{};
    int vi{-1}, ai{-1};
    double start{};    // (the file's first second: times are counted from it)
    double duration{};
    SwsContext* sws{};
    SwrContext* swr{};
    int dw{}, dh{};    // (the pictures' size, as shown)

    ~Reader() {
        sws_freeContext(sws);
        swr_free(&swr);
        avcodec_free_context(&video);
        avcodec_free_context(&audio);
        avformat_close_input(&fmt);
    }

    bool Open(const std::string& path, bool with_audio, int threads, std::string& why) {
        const std::string url = "file:" + OnCard(path);
        if (avformat_open_input(&fmt, url.c_str(), nullptr, nullptr) < 0) {
            why = _("it could not be opened");
            return false;
        }
        if (avformat_find_stream_info(fmt, nullptr) < 0) {
            why = _("it could not be read");
            return false;
        }
        start = fmt->start_time != AV_NOPTS_VALUE ? fmt->start_time / static_cast<double>(AV_TIME_BASE) : 0.0;
        duration = fmt->duration > 0 ? fmt->duration / static_cast<double>(AV_TIME_BASE) : 0.0;
        const AVCodec* vc = nullptr;
        vi = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, &vc, 0);
        if (vi < 0 || !vc) {
            why = vi == AVERROR_DECODER_NOT_FOUND ? _("its video's codec isn't one this player has") : _("it has no video");
            return false;
        }
        video = avcodec_alloc_context3(vc);
        avcodec_parameters_to_context(video, fmt->streams[vi]->codecpar);
        video->thread_count = threads;
        video->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
        video->get_format = SoftwareFormat;
        if (avcodec_open2(video, vc, nullptr) < 0) {
            why = std::string{_("its video (")} + vc->name + _(") could not be decoded");
            return false;
        }
        const AVRational sar = av_guess_sample_aspect_ratio(fmt, fmt->streams[vi], nullptr);
        const double shown_w = video->width * (sar.num > 0 && sar.den > 0 ? av_q2d(sar) : 1.0);
        dw = kPictureW;
        dh = 0;
        if (shown_w > 0 && video->height > 0) {
            dh = static_cast<int>(std::lround(kPictureW * video->height / shown_w)) & ~1;
        }
        if (with_audio) {
            const AVCodec* ac = nullptr;
            ai = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, vi, &ac, 0);
            if (ai >= 0 && ac) {
                audio = avcodec_alloc_context3(ac);
                avcodec_parameters_to_context(audio, fmt->streams[ai]->codecpar);
                AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
                if (avcodec_open2(audio, ac, nullptr) < 0 ||
                    swr_alloc_set_opts2(&swr, &stereo, AV_SAMPLE_FMT_S16, Sound::Rate(), &audio->ch_layout, audio->sample_fmt,
                                        audio->sample_rate, 0, nullptr) < 0 ||
                    swr_init(swr) < 0) {
                    avcodec_free_context(&audio);
                    swr_free(&swr);
                    ai = -1;
                }
            } else {
                ai = -1;
            }
        }
        return true;
    }

    /// The size the pictures are shown at: within w x h, its shape kept, even.
    void FitTo(int w, int h) {
        const AVRational sar = av_guess_sample_aspect_ratio(fmt, fmt->streams[vi], nullptr);
        const double shown_w = video->width * (sar.num > 0 && sar.den > 0 ? av_q2d(sar) : 1.0), shown_h = video->height;
        if (shown_w <= 0 || shown_h <= 0) {
            dw = w, dh = h;
            return;
        }
        if (shown_w * h > shown_h * w) {
            dw = w;
            dh = static_cast<int>(std::lround(w * shown_h / shown_w));
        } else {
            dh = h;
            dw = static_cast<int>(std::lround(h * shown_w / shown_h));
        }
        dw = std::max(2, dw & ~1);
        dh = std::max(2, dh & ~1);
    }

    double Seconds(const AVFrame* f, int stream) const {
        const int64_t ts = f->best_effort_timestamp != AV_NOPTS_VALUE ? f->best_effort_timestamp : f->pts;
        return ts == AV_NOPTS_VALUE ? -1.0 : ts * av_q2d(fmt->streams[stream]->time_base) - start;
    }

    void Picture(const AVFrame* f, std::vector<u32>& px) {
        sws = sws_getCachedContext(sws, f->width, f->height, static_cast<AVPixelFormat>(f->format), dw, dh, AV_PIX_FMT_RGBA,
                                   SWS_BILINEAR, nullptr, nullptr, nullptr);
        px.resize(static_cast<std::size_t>(dw) * dh);
        uint8_t* dst[4] = {reinterpret_cast<uint8_t*>(px.data()), nullptr, nullptr, nullptr};
        int lines[4] = {dw * 4, 0, 0, 0};
        if (sws) {
            sws_scale(sws, f->data, f->linesize, 0, f->height, dst, lines);
        }
        for (u32& p : px) {
            p |= 0xFF000000u; // (opaque, whatever the scaler left there)
        }
    }
};

// ---------------------------------------------------------------------------------------------
// The player's thread: reads the file, decodes its pictures ahead (a few) and its sound ahead (into the audio output's queue)

void Play(Reader* r, double from) {
    AVPacket* packet = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    std::deque<AVPacket*> video_packets;
    std::vector<std::int16_t> pending; // (sound decoded, not yet queued: stereo frames)
    std::vector<std::int16_t> conv;
    double pending_at = 0.0;
    bool first_sound = true, eof = false, video_flushed = false, video_done = false, audio_done = r->ai < 0;
    double skip_until = from;

    const auto clear = [&](double at) {
        for (AVPacket*& p : video_packets) {
            av_packet_free(&p);
        }
        video_packets.clear();
        pending.clear();
        avcodec_flush_buffers(r->video);
        if (r->audio) {
            avcodec_flush_buffers(r->audio);
        }
        {
            std::lock_guard lock{g_mutex};
            for (Shown& s : g_frames) {
                g_spare.push_back(std::move(s.px));
            }
            g_frames.clear();
            Sound::MovieClear();
            g_audio_base = at;
            g_audio_clock = r->ai >= 0;
            WallFrom(at);
            g_state.ended = false;
        }
        first_sound = true;
        eof = video_flushed = video_done = false;
        audio_done = r->ai < 0;
        skip_until = at;
    };
    const auto seek = [&](double at) {
        at = std::clamp(at, 0.0, r->duration > 1 ? r->duration - 1 : at);
        const int64_t ts = static_cast<int64_t>((at + r->start) * AV_TIME_BASE);
        av_seek_frame(r->fmt, -1, ts, AVSEEK_FLAG_BACKWARD);
        clear(at);
    };
    if (from > 0.5) {
        seek(from);
    } else {
        clear(0.0);
    }

    const auto sound_frames = [&](AVFrame* f) {
        const double at = r->Seconds(f, r->ai);
        const int out_max = swr_get_out_samples(r->swr, f->nb_samples);
        if (out_max <= 0) {
            return;
        }
        conv.resize(static_cast<std::size_t>(out_max) * 2);
        uint8_t* out[1] = {reinterpret_cast<uint8_t*>(conv.data())};
        const int n = swr_convert(r->swr, out, out_max, const_cast<const uint8_t**>(f->extended_data), f->nb_samples);
        if (n <= 0) {
            return;
        }
        int skip = 0;
        if (at >= 0 && at < skip_until) {
            skip = std::min(n, static_cast<int>((skip_until - at) * Sound::Rate()));
        }
        if (skip >= n) {
            return;
        }
        if (pending.empty()) {
            pending_at = at >= 0 ? at + static_cast<double>(skip) / Sound::Rate() : skip_until;
        }
        pending.insert(pending.end(), conv.begin() + skip * 2, conv.begin() + n * 2);
    };
    const auto decode_sound = [&](const AVPacket* p) {
        if (avcodec_send_packet(r->audio, p) < 0 && p) {
            return;
        }
        while (avcodec_receive_frame(r->audio, frame) == 0) {
            sound_frames(frame);
            av_frame_unref(frame);
        }
    };
    // (one step of the pictures: a picture out of the decoder, or a packet into it; false when it has nothing to do)
    const auto decode_picture = [&]() {
        const int got = avcodec_receive_frame(r->video, frame);
        if (got == 0) {
            const double at = r->Seconds(frame, r->vi);
            if (at < 0 || at >= skip_until - 0.02) {
                std::vector<u32> px;
                {
                    std::lock_guard lock{g_mutex};
                    if (!g_spare.empty()) {
                        px = std::move(g_spare.back());
                        g_spare.pop_back();
                    }
                }
                r->Picture(frame, px);
                std::lock_guard lock{g_mutex};
                const double last = g_frames.empty() ? at : g_frames.back().pts;
                g_frames.push_back({at >= 0 ? at : last + 1.0 / 30, r->dw, r->dh, std::move(px)});
            }
            av_frame_unref(frame);
            return true;
        }
        if (got == AVERROR_EOF) {
            video_done = true;
            return false;
        }
        if (!video_packets.empty()) {
            AVPacket* p = video_packets.front();
            video_packets.pop_front();
            avcodec_send_packet(r->video, p);
            av_packet_free(&p);
            return true;
        }
        if (eof && !video_flushed) {
            avcodec_send_packet(r->video, nullptr);
            video_flushed = true;
            return true;
        }
        return false;
    };

    while (g_run) {
        if (const double to = g_seek_to.exchange(-1.0); to >= 0.0) {
            seek(to);
            continue;
        }
        bool busy = false;
        // the sound decoded: into the output's queue, as far as it has room
        if (!pending.empty()) {
            const int room = Sound::MovieRoom();
            const int n = std::min<int>(room, static_cast<int>(pending.size() / 2));
            if (n > 0) {
                if (first_sound) {
                    std::lock_guard lock{g_mutex};
                    g_audio_base = pending_at;
                    first_sound = false;
                }
                Sound::MovieFeed(pending.data(), n);
                pending.erase(pending.begin(), pending.begin() + n * 2);
                pending_at += static_cast<double>(n) / Sound::Rate();
                busy = true;
            }
        }
        // the pictures: a few ahead
        std::size_t queued;
        {
            std::lock_guard lock{g_mutex};
            queued = g_frames.size();
        }
        if (queued < kMaxFrames && !video_done && decode_picture()) {
            busy = true;
        }
        // the file: read on while the sound ahead is short and the pictures' packets aren't too many
        if (!eof && pending.size() / 2 < static_cast<std::size_t>(Sound::Rate() / 4) && video_packets.size() < 400) {
            const int got = av_read_frame(r->fmt, packet);
            if (got < 0) {
                eof = true;
                if (r->audio && !audio_done) {
                    decode_sound(nullptr);
                    audio_done = true;
                }
            } else if (packet->stream_index == r->vi) {
                AVPacket* keep = av_packet_alloc();
                av_packet_move_ref(keep, packet);
                video_packets.push_back(keep);
            } else if (packet->stream_index == r->ai && r->audio) {
                decode_sound(packet);
            }
            av_packet_unref(packet);
            busy = true;
        }
        // the end: when the sound is played out, the time goes on by the clock; the movie ends with its last picture
        {
            std::lock_guard lock{g_mutex};
            if (g_audio_clock && audio_done && pending.empty() && Sound::MovieQueued() == 0) {
                const double now = ClockLocked();
                g_audio_clock = false;
                WallFrom(now);
            }
            if (eof && video_done && video_packets.empty() && g_frames.empty() && pending.empty() && Sound::MovieQueued() == 0) {
                g_state.ended = true;
            }
        }
        if (!busy) {
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
    }
    for (AVPacket*& p : video_packets) {
        av_packet_free(&p);
    }
    av_frame_free(&frame);
    av_packet_free(&packet);
    delete r;
}

// ---------------------------------------------------------------------------------------------
// Pictures of the movies

bool MakePicture(const std::string& path, Image& out) {
    Reader r;
    std::string why;
    if (!r.Open(path, false, 2, why)) {
        return false;
    }
    r.FitTo(kPictureW, kPictureW * 9 / 16);
    // (from the first minutes: three in, or a tenth of a short one)
    const double at = r.duration > 0 ? std::min(180.0, r.duration * 0.1) : 0.0;
    if (at > 0.5) {
        av_seek_frame(r.fmt, -1, static_cast<int64_t>((at + r.start) * AV_TIME_BASE), AVSEEK_FLAG_BACKWARD);
    }
    AVPacket* packet = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    bool done = false;
    int frames = 0;
    for (int reads = 0; !done && reads < 3000; ++reads) {
        const bool eof = av_read_frame(r.fmt, packet) < 0;
        if (!eof && packet->stream_index != r.vi) {
            av_packet_unref(packet);
            continue;
        }
        avcodec_send_packet(r.video, eof ? nullptr : packet);
        av_packet_unref(packet);
        while (!done && avcodec_receive_frame(r.video, frame) == 0) {
            ++frames;
            // (the first picture at that second or after; one, at worst, after many)
            if (r.Seconds(frame, r.vi) >= at - 0.5 || frames > 400 || eof) {
                std::vector<u32> px;
                r.Picture(frame, px);
                out.w = r.dw;
                out.h = r.dh;
                out.px = std::move(px);
                out.gpu_id = 0;
                done = true;
            }
            av_frame_unref(frame);
        }
        if (eof) {
            break;
        }
    }
    av_frame_free(&frame);
    av_packet_free(&packet);
    return done;
}
#else
// (the PC's previews: a made-up picture, its colours from the name)
bool MakePicture(const std::string& path, Image& out) {
    std::uint32_t h = 2166136261u;
    for (const char ch : Name(path)) {
        h = (h ^ static_cast<unsigned char>(ch)) * 16777619u;
    }
    out.w = 480;
    out.h = 270;
    out.px.resize(static_cast<std::size_t>(out.w) * out.h);
    const int r0 = h & 0xFF, g0 = (h >> 8) & 0xFF, b0 = (h >> 16) & 0xFF;
    for (int y = 0; y < out.h; ++y) {
        for (int x = 0; x < out.w; ++x) {
            const float t = static_cast<float>(y) / out.h, s = static_cast<float>(x) / out.w;
            const bool sun = (x - 340) * (x - 340) + (y - 110) * (y - 110) < 50 * 50;
            const bool hill = y > 190 - 30 * std::sin(s * 6.0f + (h & 7));
            const int r = sun ? 250 : hill ? r0 / 4 : static_cast<int>(r0 * (1 - t) + 30 * t);
            const int g = sun ? 220 : hill ? g0 / 4 + 20 : static_cast<int>(g0 * (1 - t) + 20 * t);
            const int b = sun ? 150 : hill ? b0 / 4 : static_cast<int>(b0 * (1 - t) + 60 * t);
            out.px[static_cast<std::size_t>(y) * out.w + x] = 0xFF000000u | static_cast<u32>(b) << 16 | static_cast<u32>(g) << 8 | static_cast<u32>(r);
        }
    }
    out.gpu_id = 0;
    return true;
}
#endif

// ---------------------------------------------------------------------------------------------
// The pictures' thread

std::mutex g_want_mutex;
std::condition_variable g_want_cv;
std::deque<std::string> g_wanted;
std::thread g_pictures;
bool g_pictures_run = false;

void MakePictures() {
    for (;;) {
        std::string path;
        {
            std::unique_lock lock{g_want_mutex};
            g_want_cv.wait_for(lock, std::chrono::milliseconds(200), [] { return !g_pictures_run || (!g_wanted.empty() && !g_playing); });
            if (!g_pictures_run) {
                return;
            }
            if (g_wanted.empty() || g_playing) {
                continue;
            }
            path = g_wanted.front();
            g_wanted.pop_front();
        }
        const std::string file = PictureFile(path);
        if (Exists(file + ".thumb") || Exists(file + ".none")) {
            continue;
        }
        Image img;
        if (MakePicture(path, img) && !img.Empty()) {
            WritePicture(file, img);
        } else if (std::FILE* f = std::fopen(OnCard(file + ".none").c_str(), "wb")) {
            std::fclose(f); // (not asked again: it can't be read)
        }
    }
}

} // namespace

std::vector<std::string> List(const std::string& folder, const std::vector<std::string>& extensions) {
    std::vector<std::string> out;
    const auto look = [&](const std::string& dir) {
        std::vector<std::string> files;
        const std::vector<std::string> sub = ListFolders(dir, &files);
        for (const std::string& f : files) {
            const std::size_t dot = f.rfind('.');
            if (f.empty() || f[0] == '.' || dot == std::string::npos) {
                continue;
            }
            const std::string ext = Lower(f.substr(dot + 1));
            if (std::find(extensions.begin(), extensions.end(), ext) != extensions.end()) {
                out.push_back(dir + "/" + f);
            }
        }
        return sub;
    };
    for (const std::string& sub : look(folder)) {
        if (!sub.empty() && sub[0] != '.') {
            look(folder + "/" + sub);
        }
    }
    std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) { return Lower(Name(a)) < Lower(Name(b)); });
    return out;
}

std::string Name(const std::string& path) {
    std::string name = path.substr(path.rfind('/') + 1);
    if (const std::size_t dot = name.rfind('.'); dot != std::string::npos && dot > 0) {
        name.resize(dot);
    }
    return name;
}

void Want(const std::vector<std::string>& paths) {
#ifndef __SWITCH__
    (void)paths; // (the previews make their pictures up as they are asked for)
    return;
#endif
    std::lock_guard lock{g_want_mutex};
    g_wanted.assign(paths.begin(), paths.end());
    if (!g_pictures_run) {
        g_pictures_run = true;
        g_pictures = std::thread{MakePictures};
    }
    g_want_cv.notify_one();
}

bool Picture(const std::string& path, Image& out) {
#ifdef __SWITCH__
    return ReadPicture(PictureFile(path), out);
#else
    return MakePicture(path, out);
#endif
}

void StopPictures() {
    {
        std::lock_guard lock{g_want_mutex};
        if (!g_pictures_run) {
            return;
        }
        g_pictures_run = false;
        g_wanted.clear();
    }
    g_want_cv.notify_one();
    if (g_pictures.joinable()) {
        g_pictures.join();
    }
}

bool Open(const std::string& path, double from, std::string& why) {
    Close();
    {
        std::lock_guard lock{g_mutex};
        g_state = {};
        g_frames.clear();
    }
    g_paused = false;
    Sound::MoviePause(false);
    g_seek_to = -1.0;
#ifdef __SWITCH__
    g_playing = true; // (the pictures' thread waits: the player has the processor)
    auto* r = new Reader;
    if (!r->Open(path, true, 4, why)) {
        delete r;
        g_playing = false;
        return false;
    }
    r->FitTo(1280, 720);
    {
        std::lock_guard lock{g_mutex};
        g_state.open = true;
        g_state.sound = r->ai >= 0 && Sound::Running();
        g_state.duration = r->duration;
        g_state.w = r->dw;
        g_state.h = r->dh;
        char about[160];
        std::snprintf(about, sizeof about, "%s %dx%d%s%s", r->video->codec->name, r->video->width, r->video->height,
                      r->audio ? ", " : "", r->audio ? r->audio->codec->name : "");
        g_state.about = about;
    }
    g_run = true;
    g_thread = std::thread{Play, r, from};
    return true;
#else
    (void)path;
    std::lock_guard lock{g_mutex};
    g_state.open = true;
    g_state.duration = 5400.0;
    g_state.w = 1280;
    g_state.h = 536;
    g_state.about = "preview";
    g_audio_clock = false;
    WallFrom(from);
    why.clear();
    return true;
#endif
}

void Close() {
    g_run = false;
    if (g_thread.joinable()) {
        g_thread.join();
    }
    Sound::MovieClear();
    Sound::MoviePause(false);
    g_playing = false;
    std::lock_guard lock{g_mutex};
    g_frames.clear();
    g_spare.clear();
    g_state = {};
}

void Pause(bool paused) {
    std::lock_guard lock{g_mutex};
    if (paused == g_paused) {
        return;
    }
    if (paused) {
        WallFrom(ClockLocked());
    }
    g_paused = paused;
    Sound::MoviePause(paused);
    if (!paused) {
        g_wall_at = std::chrono::steady_clock::now();
    }
}

void Seek(double seconds) {
    double at = std::max(0.0, seconds);
    {
        std::lock_guard lock{g_mutex};
        if (g_state.duration > 1) {
            at = std::min(at, g_state.duration - 1);
        }
#ifndef __SWITCH__
        WallFrom(at);
#endif
    }
    g_seek_to = at;
}

State Look() {
    std::lock_guard lock{g_mutex};
    State s = g_state;
    s.paused = g_paused;
    s.position = ClockLocked();
    if (g_seek_to >= 0) {
        s.position = g_seek_to;
    }
    if (s.duration > 0) {
        s.position = std::clamp(s.position, 0.0, s.duration);
    }
    s.waiting = s.open && !s.ended && g_frames.empty();
#ifndef __SWITCH__
    s.waiting = false;
#endif
    return s;
}

bool Frame(Image& out) {
#ifdef __SWITCH__
    Shown due;
    bool got = false;
    {
        std::lock_guard lock{g_mutex};
        const double now = ClockLocked();
        while (!g_frames.empty() && g_frames.front().pts <= now + 0.008) {
            if (got) {
                g_spare.push_back(std::move(due.px)); // (one passed over: late)
            }
            due = std::move(g_frames.front());
            g_frames.pop_front();
            got = true;
        }
        // (right after a jump the first picture is shown at once, whatever the clock)
        if (!got && out.Empty() && !g_frames.empty()) {
            due = std::move(g_frames.front());
            g_frames.pop_front();
            got = true;
        }
    }
    if (!got) {
        return false;
    }
    const bool same = out.w == due.w && out.h == due.h && out.gpu_id != 0;
    out.w = due.w;
    out.h = due.h;
    out.px.swap(due.px);
    if (same) {
        out.gpu_stale = true;
    } else {
        out.gpu_id = 0;
    }
    std::lock_guard lock{g_mutex};
    if (g_spare.size() < kMaxFrames + 2) {
        g_spare.push_back(std::move(due.px));
    }
    return true;
#else
    // (the previews: a made-up picture, a band across it at the time it is)
    double now;
    {
        std::lock_guard lock{g_mutex};
        now = ClockLocked();
    }
    out.w = 1280;
    out.h = 536;
    out.px.resize(static_cast<std::size_t>(out.w) * out.h);
    for (int y = 0; y < out.h; ++y) {
        for (int x = 0; x < out.w; ++x) {
            const float t = static_cast<float>(y) / out.h;
            const int r = static_cast<int>(40 + 120 * t), g = static_cast<int>(70 + 60 * (1 - t)), b = 140;
            out.px[static_cast<std::size_t>(y) * out.w + x] = 0xFF000000u | static_cast<u32>(b) << 16 | static_cast<u32>(g) << 8 | static_cast<u32>(r);
        }
    }
    const int band = static_cast<int>(std::fmod(now * 200.0, out.w));
    for (int y = 0; y < out.h; ++y) {
        for (int x = band; x < std::min(out.w, band + 40); ++x) {
            out.px[static_cast<std::size_t>(y) * out.w + x] = 0xFFE0E0E0u;
        }
    }
    out.gpu_id = 0;
    return true;
#endif
}

} // namespace Media
