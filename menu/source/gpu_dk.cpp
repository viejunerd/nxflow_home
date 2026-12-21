// SPDX-License-Identifier: GPL-2.0-or-later

// The menu's GPU on the Switch 1 (gpu.h), with deko3d: the same draws as gpu.cpp's on the Switch 2, the same shaders written for
// deko3d (shaders_dk/, compiled by uam when the menu is built and built into it).
//
// A frame: its commands recorded into one list and sent at its end (EndFrame), the screen then shown; the next frame waits for
// the GPU to be done with the last before it records anything (BeginFrame), so what one frame's commands read (its vertices,
// the pictures it sent) stays as it was until then. A draw's values (gpu.cpp's uniforms) go into the command list itself
// (dkCmdBufPushConstants), each draw its own.
//
// Two of deko3d 0.5.0's own defects, met in 3ds-nx: an indexed draw with a vertex offset leaves the base vertex wrong for the
// draws after it (none here: no draw is indexed, and each draw's vertices are bound where they start), and a blend whose
// colour and alpha destination factors differ gets the colour's for both (none here: both are 1 - source alpha).

#include "gpu.h"

#include <deko3d.h>
#include <switch.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>

#include <unordered_map>
#include <vector>

#include "ui_views.h"

#include "box_fsh_dksh.h"
#include "color_fsh_dksh.h"
#include "layer_fsh_dksh.h"
#include "picture_fsh_dksh.h"
#include "piece_fsh_dksh.h"
#include "quad_fsh_dksh.h"
#include "vsh_dksh.h"
#include "lang.h" // (last: its _() is a macro)

using namespace SwitchFrontend::Ui;

namespace Gpu {
void Log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
}

namespace {

constexpr int kFramebuffers = 2;
constexpr u32 kCmdSize = 8u << 20;      // (one frame's commands)
constexpr u32 kVertexSize = 8u << 20;   // (one frame's vertices)
constexpr u32 kUploadSize = 48u << 20;  // (one frame's pictures on their way to the GPU: the canvas's layer is 3.5 MiB of it)
constexpr u32 kCodeSize = 64u << 10;
constexpr int kImages = 4096;           // (pictures at once)
constexpr int kSamplers = 16;
constexpr u32 kUboSize = 256;

// The draws' values, as the shaders' block U has them (std140: each a vec4).
struct Uniforms {
    float q0[4], q1[4], shade[4], p0[4], p1[4], face[4], range[4], plastic[4], solid[4], black[4], white[4], misc[4];
};
static_assert(sizeof(Uniforms) <= kUboSize);

struct Vertex {
    float x, y;
    float r, g, b, a;
    float s, t, w;
};

const DkVtxAttribState kAttribs[] = {
    {0, 0, offsetof(Vertex, x), DkVtxAttribSize_2x32, DkVtxAttribType_Float, 0},
    {0, 0, offsetof(Vertex, r), DkVtxAttribSize_4x32, DkVtxAttribType_Float, 0},
    {0, 0, offsetof(Vertex, s), DkVtxAttribSize_3x32, DkVtxAttribType_Float, 0},
};
const DkVtxBufferState kBuffers[] = {{sizeof(Vertex), 0}};

// (samplers: 0 linear and clamped, 1 nearest and clamped (the layer), 2 + s * 3 + t: linear, each way clamped, repeated or mirrored)
enum : int { kLinear = 0, kNearest = 1, kWrapBase = 2 };

DkDevice g_device;
DkQueue g_queue;
DkCmdBuf g_cmd;
DkSwapchain g_swapchain;
DkMemBlock g_fb_mem, g_code_mem, g_cmd_mem, g_data_mem;
DkImage g_framebuffers[kFramebuffers];
DkShader g_vsh, g_color, g_layer, g_picture, g_piece, g_quad, g_box;
int g_slot = -1;         // (the framebuffer this frame draws into)
const DkShader* g_bound; // (the fragment shader bound last in this list)

// g_data_mem: the uniform buffer, the descriptors, this frame's vertices and uploads, one after the other
u32 g_ubo_at, g_images_at, g_samplers_at, g_vertex_at, g_upload_at;
u32 g_vertex_used, g_upload_used;
u8* g_cpu;          // (g_data_mem's, for the CPU)
DkGpuAddr g_gpu_at; // (and for the GPU)

struct Texture {
    DkMemBlock mem{};
    DkImage image{};
    int slot{};      // (its descriptor)
    int w{}, h{};
    int used{};      // (the frame it was last drawn in: one not drawn for a while is let go)
};
std::unordered_map<u64, Texture> g_textures;
std::vector<int> g_free_slots;
std::vector<DkMemBlock> g_dead; // (let go once the GPU is done with the frame that last drew them)
u64 g_next_id = 1;
int g_frame;
Texture g_layer_tex;

constexpr float kW = static_cast<float>(kPanelW), kH = static_cast<float>(kPanelH);

u32 AlignUp(u32 v, u32 a) {
    return (v + a - 1) / a * a;
}

void DebugMessage(void*, const char* context, DkResult result, const char* message) {
    Gpu::Log("deko3d: %s (%d): %s\n", context ? context : "", static_cast<int>(result), message ? message : "");
}

bool LoadShader(DkShader& shader, const u8* code, size_t size, u32& at) {
    if (at + size > kCodeSize) {
        return false;
    }
    std::memcpy(static_cast<u8*>(dkMemBlockGetCpuAddr(g_code_mem)) + at, code, size);
    DkShaderMaker maker;
    dkShaderMakerDefaults(&maker, g_code_mem, at);
    dkShaderInitialize(&shader, &maker);
    at += AlignUp(static_cast<u32>(size), DK_SHADER_CODE_ALIGNMENT);
    return true;
}

// What every list starts with (a frame's, or the rest of one after a flush): where it draws and how.
void BindState() {
    DkImageView view;
    dkImageViewDefaults(&view, &g_framebuffers[g_slot]);
    dkCmdBufBindRenderTarget(g_cmd, &view, nullptr);
    const DkViewport viewport = {0.0f, 0.0f, kW, kH, 0.0f, 1.0f};
    const DkScissor scissor = {0, 0, static_cast<u32>(kPanelW), static_cast<u32>(kPanelH)};
    dkCmdBufSetViewports(g_cmd, 0, &viewport, 1);
    dkCmdBufSetScissors(g_cmd, 0, &scissor, 1);
    DkRasterizerState raster;
    dkRasterizerStateDefaults(&raster);
    raster.cullMode = DkFace_None;
    dkCmdBufBindRasterizerState(g_cmd, &raster);
    DkColorState color;
    dkColorStateDefaults(&color);
    dkColorStateSetBlendEnable(&color, 0, true);
    dkCmdBufBindColorState(g_cmd, &color);
    DkColorWriteState write;
    dkColorWriteStateDefaults(&write);
    dkCmdBufBindColorWriteState(g_cmd, &write);
    DkDepthStencilState depth;
    dkDepthStencilStateDefaults(&depth);
    depth.depthTestEnable = false;
    depth.depthWriteEnable = false;
    dkCmdBufBindDepthStencilState(g_cmd, &depth);
    dkCmdBufBindVtxAttribState(g_cmd, kAttribs, 3);
    dkCmdBufBindVtxBufferState(g_cmd, kBuffers, 1);
    dkCmdBufBindImageDescriptorSet(g_cmd, g_gpu_at + g_images_at, kImages);
    dkCmdBufBindSamplerDescriptorSet(g_cmd, g_gpu_at + g_samplers_at, kSamplers);
    dkCmdBufBindUniformBuffer(g_cmd, DkStage_Fragment, 0, g_gpu_at + g_ubo_at, kUboSize);
    g_bound = nullptr;
}

void Blend(bool premultiplied) {
    DkBlendState blend;
    dkBlendStateDefaults(&blend);
    if (premultiplied) {
        dkBlendStateSetFactors(&blend, DkBlendFactor_One, DkBlendFactor_InvSrcAlpha, DkBlendFactor_One, DkBlendFactor_InvSrcAlpha);
    } else {
        dkBlendStateSetFactors(&blend, DkBlendFactor_SrcAlpha, DkBlendFactor_InvSrcAlpha, DkBlendFactor_One, DkBlendFactor_InvSrcAlpha);
    }
    dkCmdBufBindBlendStates(g_cmd, 0, &blend, 1);
}

// The frame's list so far sent and waited for, and a new one begun where it was: when its room for vertices or uploads is used up.
void Flush() {
    dkQueueSubmitCommands(g_queue, dkCmdBufFinishList(g_cmd));
    dkQueueWaitIdle(g_queue);
    dkCmdBufClear(g_cmd);
    g_vertex_used = g_upload_used = 0;
    BindState();
    Blend(false);
}

// Room in this frame's uploads; null when a picture is bigger than all of it.
u32 Upload(const void* data, u32 size) {
    if (size > kUploadSize) {
        return UINT32_MAX;
    }
    if (g_upload_used + size > kUploadSize) {
        Flush();
    }
    const u32 at = g_upload_at + g_upload_used;
    std::memcpy(g_cpu + at, data, size);
    g_upload_used = AlignUp(g_upload_used + size, 256);
    return at;
}

bool MakeTexture(Texture& t, int w, int h) {
    DkImageLayoutMaker maker;
    dkImageLayoutMakerDefaults(&maker, g_device);
    maker.format = DkImageFormat_RGBA8_Unorm;
    maker.dimensions[0] = static_cast<u32>(w);
    maker.dimensions[1] = static_cast<u32>(h);
    DkImageLayout layout;
    dkImageLayoutInitialize(&layout, &maker);
    const u32 size = AlignUp(static_cast<u32>(dkImageLayoutGetSize(&layout)), DK_MEMBLOCK_ALIGNMENT);
    DkMemBlockMaker mem;
    dkMemBlockMakerDefaults(&mem, g_device, size);
    mem.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
    t.mem = dkMemBlockCreate(&mem);
    if (!t.mem) {
        return false;
    }
    dkImageInitialize(&t.image, &layout, t.mem, 0);
    t.w = w, t.h = h;
    // (its descriptor, in this list before any draw that reads it)
    DkImageView view;
    dkImageViewDefaults(&view, &t.image);
    DkImageDescriptor descriptor;
    dkImageDescriptorInitialize(&descriptor, &view, false, false);
    dkCmdBufPushData(g_cmd, g_gpu_at + g_images_at + static_cast<u32>(t.slot) * sizeof(DkImageDescriptor), &descriptor, sizeof descriptor);
    dkCmdBufBarrier(g_cmd, DkBarrier_None, DkInvalidateFlags_Descriptors);
    return true;
}

void Send(Texture& t, const void* px) {
    const u32 at = Upload(px, static_cast<u32>(t.w) * static_cast<u32>(t.h) * 4);
    if (at == UINT32_MAX) {
        return;
    }
    DkImageView view;
    dkImageViewDefaults(&view, &t.image);
    const DkCopyBuf from = {g_gpu_at + at, 0, 0};
    const DkImageRect rect = {0, 0, 0, static_cast<u32>(t.w), static_cast<u32>(t.h), 1};
    dkCmdBufCopyBufferToImage(g_cmd, &from, &view, &rect, 0);
    dkCmdBufBarrier(g_cmd, DkBarrier_Full, DkInvalidateFlags_Image);
}

/// The GPU's copy of a picture: made and sent the first time it is drawn, sent again when it changed. Its descriptor's slot.
int Bind(const Image& img) {
    if (img.gpu_id != 0) {
        auto it = g_textures.find(img.gpu_id);
        if (it != g_textures.end()) {
            it->second.used = g_frame;
            if (img.gpu_stale) {
                // (what was drawn with it so far this frame is done with it before its pixels change)
                dkCmdBufBarrier(g_cmd, DkBarrier_Full, 0);
                Send(it->second, img.px.data());
                img.gpu_stale = false;
            }
            return it->second.slot;
        }
    }
    if (g_free_slots.empty()) {
        return -1;
    }
    Texture t;
    t.slot = g_free_slots.back();
    if (!MakeTexture(t, img.w, img.h)) {
        return -1;
    }
    g_free_slots.pop_back();
    Send(t, img.px.data());
    t.used = g_frame;
    img.gpu_id = g_next_id++;
    g_textures.emplace(img.gpu_id, t);
    img.gpu_stale = false;
    return t.slot;
}

void Use(const DkShader& fragment) {
    if (g_bound == &fragment) {
        return;
    }
    const DkShader* shaders[] = {&g_vsh, &fragment};
    dkCmdBufBindShaders(g_cmd, DkStageFlag_GraphicsMask, shaders, 2);
    g_bound = &fragment;
}

void Values(const Uniforms& u) {
    dkCmdBufPushConstants(g_cmd, g_gpu_at + g_ubo_at, kUboSize, 0, sizeof u, &u);
}

void Texture0(int slot, int sampler) {
    dkCmdBufBindTexture(g_cmd, DkStage_Fragment, 0, dkMakeTextureHandle(static_cast<u32>(slot), static_cast<u32>(sampler)));
}

void Draw(const DkShader& fragment, const Vertex* v, int n) {
    if (n <= 0) {
        return;
    }
    const u32 size = static_cast<u32>(n) * sizeof(Vertex);
    if (size > kVertexSize) {
        return;
    }
    if (g_vertex_used + size > kVertexSize) {
        Flush();
    }
    Use(fragment);
    const u32 at = g_vertex_at + g_vertex_used;
    std::memcpy(g_cpu + at, v, size);
    g_vertex_used = AlignUp(g_vertex_used + size, 64);
    // (the vertices bound where they start, the draw from vertex 0: see the top of this file)
    dkCmdBufBindVtxBuffer(g_cmd, 0, g_gpu_at + at, size);
    dkCmdBufDraw(g_cmd, DkPrimitive_Triangles, static_cast<u32>(n), 1, 0, 0);
}

void Rgb(u32 c, float out[3]) {
    out[0] = (c & 0xFF) / 255.0f;
    out[1] = ((c >> 8) & 0xFF) / 255.0f;
    out[2] = ((c >> 16) & 0xFF) / 255.0f;
}

void Rect(const DkShader& p, float x0, float y0, float x1, float y1, u32 top, u32 bottom, float s0 = 0, float t0 = 0, float s1 = 1,
          float t1 = 1) {
    float a[3], b[3];
    Rgb(top, a);
    Rgb(bottom, b);
    const float aa = ((top >> 24) & 0xFF) / 255.0f, ba = ((bottom >> 24) & 0xFF) / 255.0f;
    const Vertex v[6] = {
        {x0, y0, a[0], a[1], a[2], aa, s0, t0, 0}, {x1, y0, a[0], a[1], a[2], aa, s1, t0, 0}, {x1, y1, b[0], b[1], b[2], ba, s1, t1, 0},
        {x0, y0, a[0], a[1], a[2], aa, s0, t0, 0}, {x1, y1, b[0], b[1], b[2], ba, s1, t1, 0}, {x0, y1, b[0], b[1], b[2], ba, s0, t1, 0},
    };
    Draw(p, v, 6);
}

void Set4(float out[4], float a, float b = 0, float c = 0, float d = 0) {
    out[0] = a, out[1] = b, out[2] = c, out[3] = d;
}

class Sink final : public GpuSink {
public:
    void Gradient(int x, int y, int w, int h, u32 top, u32 bottom) override {
        Rect(g_color, static_cast<float>(x), static_cast<float>(y), static_cast<float>(x + w), static_cast<float>(y + h), top, bottom);
    }

    void Quad(const Image& img, const struct Quad& q, float u0, float u1, float shade, u32 shade_to, bool mirror,
              float mirror_gap) override {
        const int slot = Bind(img);
        if (slot < 0) {
            return;
        }
        Uniforms u{};
        Set4(u.q0, q.x0, q.x1, q.top0, q.h0);
        Set4(u.q1, q.top1, q.h1, u0, u1);
        float to[3];
        Rgb(shade_to, to);
        Set4(u.shade, to[0], to[1], to[2], std::clamp(shade, 0.0f, 1.0f));
        Set4(u.p0, mirror ? 1.0f : 0.0f, mirror_gap);
        Values(u);
        Texture0(slot, kLinear);
        const float top = std::min(q.top0, q.top1);
        const float hmax = std::max(q.h0, q.h1);
        const float bottom = std::max(q.top0 + q.h0, q.top1 + q.h1) + (mirror ? 2.0f * mirror_gap + hmax * 0.42f + 2.0f : 1.0f);
        Rect(g_quad, std::floor(q.x0), mirror ? top : top - 1.0f, std::ceil(q.x1), bottom, 0xFFFFFFFFu, 0xFFFFFFFFu);
    }

    void Triangle(const Image* img, u32 solid, const BoxFace& face, const BoxVertex& a, const BoxVertex& b, const BoxVertex& d,
                  float shade, u32 shade_to, float mirror_floor, float mirror_span) override {
        const bool textured = img != nullptr && !img->Empty();
        const int slot = textured ? Bind(*img) : -1;
        Uniforms u{};
        Set4(u.p0, slot >= 0 ? 1.0f : 0.0f, static_cast<float>(face.kind), mirror_floor, mirror_span);
        Set4(u.p1, face.radius, static_cast<float>(g_pixelate), face.hinge ? 1.0f : 0.0f);
        Set4(u.face, face.w, face.h, textured ? static_cast<float>(img->w) : 1.0f, textured ? static_cast<float>(img->h) : 1.0f);
        Set4(u.range, face.u0, face.u1, face.v0, face.v1);
        float c[3];
        Rgb(face.plastic, c);
        Set4(u.plastic, c[0], c[1], c[2]);
        Rgb(solid, c);
        Set4(u.solid, c[0], c[1], c[2]);
        Rgb(shade_to, c);
        Set4(u.shade, c[0], c[1], c[2], std::clamp(shade, 0.0f, 1.0f));
        Values(u);
        if (slot >= 0) {
            Texture0(slot, kLinear);
        }
        const Vertex v[3] = {
            {a.x, a.y, 1, 1, 1, 1, a.u, a.v, a.w},
            {b.x, b.y, 1, 1, 1, 1, b.u, b.v, b.w},
            {d.x, d.y, 1, 1, 1, 1, d.u, d.v, d.w},
        };
        Draw(g_box, v, 3);
    }

    void Picture(const Image& img, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1,
                 float alpha) override {
        if (img.Empty()) {
            return;
        }
        const int slot = Bind(img);
        if (slot < 0) {
            return;
        }
        Uniforms u{};
        Set4(u.misc, std::clamp(alpha, 0.0f, 1.0f));
        Values(u);
        Texture0(slot, kLinear);
        Rect(g_picture, x0, y0, x1, y1, 0xFFFFFFFFu, 0xFFFFFFFFu, u0, v0, u1, v1);
    }

    void Triangles(const float* xy, const u32* colors, int count) override {
        if (count < 3) {
            return;
        }
        std::vector<Vertex> v(static_cast<std::size_t>(count));
        for (int k = 0; k < count; ++k) {
            float c[3];
            Rgb(colors[k], c);
            v[k] = {xy[2 * k], xy[2 * k + 1], c[0], c[1], c[2], ((colors[k] >> 24) & 0xFF) / 255.0f, 0, 0, 0};
        }
        Draw(g_color, v.data(), count - count % 3);
    }

    void Piece(const Image* img, const float* xy, const float* st, const float* colors, const float* black, const float* white,
               int wrap_s, int wrap_t, const int* clip) override {
        if (clip[2] <= clip[0] || clip[3] <= clip[1]) {
            return;
        }
        const bool textured = img != nullptr && !img->Empty();
        const int slot = textured ? Bind(*img) : -1;
        Uniforms u{};
        Set4(u.misc, slot >= 0 ? 1.0f : 0.0f);
        Set4(u.black, black[0], black[1], black[2], black[3]);
        Set4(u.white, white[0], white[1], white[2], white[3]);
        Values(u);
        if (slot >= 0) {
            Texture0(slot, kWrapBase + std::clamp(wrap_s, 0, 2) * 3 + std::clamp(wrap_t, 0, 2));
        }
        // (deko3d's scissor counts rows from the framebuffer's top, as the screen does here)
        const int x0 = std::clamp(clip[0], 0, kPanelW), y0 = std::clamp(clip[1], 0, kPanelH);
        const int x1 = std::clamp(clip[2], 0, kPanelW), y1 = std::clamp(clip[3], 0, kPanelH);
        if (x1 <= x0 || y1 <= y0) {
            return;
        }
        const DkScissor scissor = {static_cast<u32>(x0), static_cast<u32>(y0), static_cast<u32>(x1 - x0), static_cast<u32>(y1 - y0)};
        dkCmdBufSetScissors(g_cmd, 0, &scissor, 1);
        Vertex v[4];
        for (int k = 0; k < 4; ++k) {
            v[k] = {xy[2 * k], xy[2 * k + 1], colors[4 * k], colors[4 * k + 1], colors[4 * k + 2], colors[4 * k + 3], st[2 * k], st[2 * k + 1], 0};
        }
        const Vertex tri[6] = {v[0], v[1], v[3], v[0], v[3], v[2]};
        Draw(g_piece, tri, 6);
        const DkScissor all = {0, 0, static_cast<u32>(kPanelW), static_cast<u32>(kPanelH)};
        dkCmdBufSetScissors(g_cmd, 0, &all, 1);
    }

    /// A pane of glass: on the Switch 1 its tint alone, a see-through rounded box from `top` to `bottom` (what the Switch 2's
    /// GL does when it has no framebuffer to blur the screen in); the blur itself is not drawn here yet.
    void Glass(float x, float y, float w, float h, float r, u32 top, u32 bottom, u32, float, float, float, float) override {
        constexpr int kArc = 8;
        r = std::clamp(r, 0.0f, std::min(w, h) / 2);
        const float cxs[4] = {x + w - r, x + r, x + r, x + w - r}, cys[4] = {y + r, y + r, y + h - r, y + h - r};
        std::vector<float> ring;
        for (int corner = 0; corner < 4; ++corner) {
            for (int k = 0; k <= kArc; ++k) {
                const float a = (corner * 90.0f + 90.0f * k / kArc) * 3.14159265f / 180.0f;
                ring.push_back(cxs[corner] + r * std::cos(a));
                ring.push_back(cys[corner] - r * std::sin(a));
            }
        }
        const int n = static_cast<int>(ring.size() / 2);
        const float mx = x + w / 2, my = y + h / 2;
        const auto at = [&](float py) { return MixColor(top, bottom, h <= 0 ? 0.0f : (py - y) / h); };
        std::vector<float> xy;
        std::vector<u32> col;
        for (int k = 0; k < n; ++k) {
            const int j = (k + 1) % n;
            const float pts[6] = {mx, my, ring[2 * k], ring[2 * k + 1], ring[2 * j], ring[2 * j + 1]};
            xy.insert(xy.end(), pts, pts + 6);
            col.push_back(at(my));
            col.push_back(at(ring[2 * k + 1]));
            col.push_back(at(ring[2 * j + 1]));
        }
        Triangles(xy.data(), col.data(), static_cast<int>(col.size()));
    }
};
Sink g_sink;

void Destroy() {
    if (g_queue) {
        dkQueueWaitIdle(g_queue);
    }
    for (auto& [id, t] : g_textures) {
        dkMemBlockDestroy(t.mem);
    }
    g_textures.clear();
    for (DkMemBlock m : g_dead) {
        dkMemBlockDestroy(m);
    }
    g_dead.clear();
    if (g_layer_tex.mem) {
        dkMemBlockDestroy(g_layer_tex.mem);
        g_layer_tex = {};
    }
    if (g_queue) {
        dkQueueDestroy(g_queue);
        g_queue = nullptr;
    }
    if (g_cmd) {
        dkCmdBufDestroy(g_cmd);
        g_cmd = nullptr;
    }
    if (g_swapchain) {
        dkSwapchainDestroy(g_swapchain);
        g_swapchain = nullptr;
    }
    for (DkMemBlock* m : {&g_data_mem, &g_cmd_mem, &g_code_mem, &g_fb_mem}) {
        if (*m) {
            dkMemBlockDestroy(*m);
            *m = nullptr;
        }
    }
    if (g_device) {
        dkDeviceDestroy(g_device);
        g_device = nullptr;
    }
    g_slot = -1;
}

} // namespace

namespace Gpu {

// (what the start did, and deko3d's own reports: in sdmc:/nx2-flow/gpu-log.txt, for a report)
FILE* g_log;
void Log(const char* fmt, ...) {
    if (!g_log) {
        return;
    }
    va_list a;
    va_start(a, fmt);
    vfprintf(g_log, fmt, a);
    va_end(a);
    fflush(g_log);
}

bool Start(std::string& why) {
    g_log = std::fopen("sdmc:/nx2-flow/gpu-log.txt", "w");
    Log("nx2-flow GPU start (deko3d, Switch 1)\n");
    DkDeviceMaker device;
    dkDeviceMakerDefaults(&device);
    device.cbDebug = DebugMessage;
    g_device = dkDeviceCreate(&device);
    if (!g_device) {
        why = _("deko3d: no device");
        Log("failed: %s\n", why.c_str());
        return false;
    }
    // The framebuffers, and the screen they are shown on.
    DkImageLayoutMaker fb;
    dkImageLayoutMakerDefaults(&fb, g_device);
    fb.flags = DkImageFlags_UsageRender | DkImageFlags_UsagePresent | DkImageFlags_HwCompression;
    fb.format = DkImageFormat_RGBA8_Unorm;
    fb.dimensions[0] = kPanelW;
    fb.dimensions[1] = kPanelH;
    DkImageLayout fb_layout;
    dkImageLayoutInitialize(&fb_layout, &fb);
    const u32 fb_align = dkImageLayoutGetAlignment(&fb_layout);
    const u32 fb_size = AlignUp(static_cast<u32>(dkImageLayoutGetSize(&fb_layout)), fb_align);
    DkMemBlockMaker mem;
    dkMemBlockMakerDefaults(&mem, g_device, AlignUp(kFramebuffers * fb_size, DK_MEMBLOCK_ALIGNMENT));
    mem.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
    g_fb_mem = dkMemBlockCreate(&mem);
    const DkImage* images[kFramebuffers];
    for (int k = 0; k < kFramebuffers; ++k) {
        dkImageInitialize(&g_framebuffers[k], &fb_layout, g_fb_mem, static_cast<u32>(k) * fb_size);
        images[k] = &g_framebuffers[k];
    }
    nwindowSetDimensions(nwindowGetDefault(), kPanelW, kPanelH);
    DkSwapchainMaker swap;
    dkSwapchainMakerDefaults(&swap, g_device, nwindowGetDefault(), images, kFramebuffers);
    g_swapchain = dkSwapchainCreate(&swap);
    if (!g_swapchain) {
        why = _("deko3d: no swapchain");
        Log("failed: %s\n", why.c_str());
        Destroy();
        return false;
    }
    // The shaders.
    dkMemBlockMakerDefaults(&mem, g_device, kCodeSize);
    mem.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached | DkMemBlockFlags_Code;
    g_code_mem = dkMemBlockCreate(&mem);
    u32 code_at = 0;
    const bool shaders = LoadShader(g_vsh, vsh_dksh, vsh_dksh_size, code_at) &&
                         LoadShader(g_color, color_fsh_dksh, color_fsh_dksh_size, code_at) &&
                         LoadShader(g_layer, layer_fsh_dksh, layer_fsh_dksh_size, code_at) &&
                         LoadShader(g_picture, picture_fsh_dksh, picture_fsh_dksh_size, code_at) &&
                         LoadShader(g_piece, piece_fsh_dksh, piece_fsh_dksh_size, code_at) &&
                         LoadShader(g_quad, quad_fsh_dksh, quad_fsh_dksh_size, code_at) &&
                         LoadShader(g_box, box_fsh_dksh, box_fsh_dksh_size, code_at);
    if (!shaders) {
        why = _("deko3d: the shaders don't fit");
        Log("failed: %s\n", why.c_str());
        Destroy();
        return false;
    }
    // The commands, and the data the GPU reads: the uniform buffer, the descriptors, a frame's vertices and uploads.
    dkMemBlockMakerDefaults(&mem, g_device, kCmdSize);
    mem.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    g_cmd_mem = dkMemBlockCreate(&mem);
    DkCmdBufMaker cmd;
    dkCmdBufMakerDefaults(&cmd, g_device);
    g_cmd = dkCmdBufCreate(&cmd);
    dkCmdBufAddMemory(g_cmd, g_cmd_mem, 0, kCmdSize);
    g_ubo_at = 0;
    g_images_at = AlignUp(g_ubo_at + kUboSize, DK_IMAGE_DESCRIPTOR_ALIGNMENT);
    g_samplers_at = AlignUp(g_images_at + kImages * sizeof(DkImageDescriptor), DK_SAMPLER_DESCRIPTOR_ALIGNMENT);
    g_vertex_at = AlignUp(g_samplers_at + kSamplers * sizeof(DkSamplerDescriptor), 256);
    g_upload_at = AlignUp(g_vertex_at + kVertexSize, 256);
    dkMemBlockMakerDefaults(&mem, g_device, AlignUp(g_upload_at + kUploadSize, DK_MEMBLOCK_ALIGNMENT));
    mem.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached;
    g_data_mem = dkMemBlockCreate(&mem);
    if (!g_cmd_mem || !g_data_mem || !g_code_mem || !g_fb_mem) {
        why = _("deko3d: not enough memory");
        Log("failed: %s\n", why.c_str());
        Destroy();
        return false;
    }
    g_cpu = static_cast<u8*>(dkMemBlockGetCpuAddr(g_data_mem));
    g_gpu_at = dkMemBlockGetGpuAddr(g_data_mem);
    // (the samplers, written once)
    for (int k = 0; k < kSamplers; ++k) {
        DkSampler sampler;
        dkSamplerDefaults(&sampler);
        DkWrapMode s = DkWrapMode_ClampToEdge, t = DkWrapMode_ClampToEdge;
        if (k >= kWrapBase && k < kWrapBase + 9) {
            const DkWrapMode modes[3] = {DkWrapMode_ClampToEdge, DkWrapMode_Repeat, DkWrapMode_MirroredRepeat};
            s = modes[(k - kWrapBase) / 3], t = modes[(k - kWrapBase) % 3];
        }
        const DkFilter filter = k == kNearest ? DkFilter_Nearest : DkFilter_Linear;
        sampler.minFilter = sampler.magFilter = filter;
        sampler.wrapMode[0] = s, sampler.wrapMode[1] = t, sampler.wrapMode[2] = DkWrapMode_ClampToEdge;
        DkSamplerDescriptor descriptor;
        dkSamplerDescriptorInitialize(&descriptor, &sampler);
        std::memcpy(g_cpu + g_samplers_at + static_cast<u32>(k) * sizeof descriptor, &descriptor, sizeof descriptor);
    }
    g_free_slots.clear();
    for (int k = kImages - 1; k >= 1; --k) {
        g_free_slots.push_back(k);
    }
    DkQueueMaker queue;
    dkQueueMakerDefaults(&queue, g_device);
    queue.flags = DkQueueFlags_Graphics;
    g_queue = dkQueueCreate(&queue);
    if (!g_queue) {
        why = _("deko3d: no queue");
        Log("failed: %s\n", why.c_str());
        Destroy();
        return false;
    }
    // The canvas's layer: descriptor 0.
    g_layer_tex.slot = 0;
    if (!MakeTexture(g_layer_tex, kPanelW, kPanelH)) {
        why = _("deko3d: no room for the layer");
        Log("failed: %s\n", why.c_str());
        Destroy();
        return false;
    }
    dkQueueSubmitCommands(g_queue, dkCmdBufFinishList(g_cmd));
    dkQueueWaitIdle(g_queue);
    dkCmdBufClear(g_cmd);
    Log("started\n");
    g_gpu = &g_sink;
    return true;
}

void BeginFrame() {
    ++g_frame;
    // (the GPU done with the last frame: what it read can be written again, and what was let go, freed)
    dkQueueWaitIdle(g_queue);
    for (DkMemBlock m : g_dead) {
        dkMemBlockDestroy(m);
    }
    g_dead.clear();
    dkCmdBufClear(g_cmd);
    g_vertex_used = g_upload_used = 0;
    g_slot = dkQueueAcquireImage(g_queue, g_swapchain);
    BindState();
    dkCmdBufClearColorFloat(g_cmd, 0, DkColorMask_RGBA, 0.0f, 0.0f, 0.0f, 1.0f);
    Blend(false);
}

void EndFrame(Canvas& layer) {
    // (the canvas over everything: premultiplied)
    Send(g_layer_tex, layer.Data());
    Blend(true);
    Texture0(g_layer_tex.slot, kNearest);
    Rect(g_layer, 0, 0, kW, kH, 0xFFFFFFFFu, 0xFFFFFFFFu);
    dkQueueSubmitCommands(g_queue, dkCmdBufFinishList(g_cmd));
    dkQueuePresentImage(g_queue, g_swapchain, g_slot);
    // (pictures not drawn for two seconds are let go: a cover off the shelf now, an icon drawn once)
    if (g_frame % 60 == 0) {
        for (auto it = g_textures.begin(); it != g_textures.end();) {
            if (g_frame - it->second.used > 120) {
                g_dead.push_back(it->second.mem);
                g_free_slots.push_back(it->second.slot);
                it = g_textures.erase(it);
            } else {
                ++it;
            }
        }
    }
}

void Stop() {
    g_gpu = nullptr;
    g_gpu_canvas = nullptr;
    Destroy();
}

} // namespace Gpu
