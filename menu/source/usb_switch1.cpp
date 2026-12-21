// SPDX-License-Identifier: GPL-2.0-or-later

// A USB drive on the Switch 1 (platform.h): libusbhsfs (third_party/libusbhsfs, ISC), which mounts a drive's FAT32 or exFAT
// partition as ums0: for the C library's own calls. Only read, as on the Switch 2 (usb_switch.cpp, whose reader of its own
// talks to the Switch 2's usb:hs, which has another shape).
//
// An image is one file, or a folder of parts 00, 01, ..., or Game.nsp.001, .002, ... beside where Game.nsp would be: read as
// one, as usb/usbms.c does on the Switch 2.

#include <switch.h>
#include <sys/stat.h>
#include <dirent.h>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "library.h"
#include "platform.h"
#include "usbhsfs.h"
#include "lang.h" // (last: its _() is a macro)

namespace {

constexpr int kMaxParts = 64;

bool g_started = false;  // (libusbhsfs on: it watches for drives on a thread of its own)
std::string g_mount;     // ("ums0:": the drive read, when one is)
std::FILE* g_log = nullptr;

void Log(const char* line) {
    if (!g_log) {
        g_log = std::fopen("sdmc:/nx2-flow/usb-log.txt", "w");
    }
    if (g_log) {
        std::fprintf(g_log, "%s\n", line);
        std::fflush(g_log);
    }
}

bool Stat(const std::string& path, struct stat& st) {
    return ::stat(path.c_str(), &st) == 0;
}

// The first mounted drive's name, or empty.
std::string FirstMount() {
    UsbHsFsDevice device{};
    if (usbHsFsGetMountedDeviceCount() == 0 || usbHsFsListMountedDevices(&device, 1) != 1) {
        return {};
    }
    char line[200];
    std::snprintf(line, sizeof line, "mounted: %s %s %04x:%04x as %s, fs %u", device.manufacturer, device.product_name, device.vid,
                  device.pid, device.name, device.fs_type);
    Log(line);
    return device.name;
}

// An image's files, in order, and where each starts.
struct Image {
    std::mutex lock;
    std::vector<std::FILE*> files;
    std::vector<std::uint64_t> start, size;
    std::uint64_t total{};
    std::uint64_t at{UINT64_MAX}; // (where the file read last is now: a read that follows it needs no seek)
    int last{-1};

    ~Image() {
        for (std::FILE* f : files) {
            std::fclose(f);
        }
    }

    bool Read(std::uint64_t offset, void* out, std::size_t n) {
        std::lock_guard<std::mutex> hold(lock);
        if (offset > total || n > total - offset) {
            return false;
        }
        auto* to = static_cast<unsigned char*>(out);
        while (n > 0) {
            int k = static_cast<int>(std::upper_bound(start.begin(), start.end(), offset) - start.begin()) - 1;
            if (k < 0 || k >= static_cast<int>(files.size())) {
                return false;
            }
            const std::uint64_t in = offset - start[k];
            const std::size_t take = static_cast<std::size_t>(std::min<std::uint64_t>(n, size[k] - in));
            if (k != last || at != in) {
                if (fseeko(files[k], static_cast<off_t>(in), SEEK_SET) != 0) {
                    last = -1;
                    return false;
                }
            }
            if (std::fread(to, 1, take, files[k]) != take) {
                last = -1;
                return false;
            }
            last = k, at = in + take;
            to += take, offset += take, n -= take;
        }
        return true;
    }
};

// The image at a path of the drive ("/<path>"), opened; null when it isn't there or a part can't be read.
std::unique_ptr<Image> OpenImage(const std::string& path) {
    if (g_mount.empty()) {
        return nullptr;
    }
    const std::string full = g_mount + (path.empty() || path[0] != '/' ? "/" : "") + path;
    struct stat st{};
    const bool there = Stat(full, st);
    const bool cut = !there;                                      // (Game.nsp.001 and on, or nothing)
    const bool folder = cut || S_ISDIR(st.st_mode);
    auto image = std::make_unique<Image>();
    for (int k = 0; k < (folder ? kMaxParts : 1); ++k) {
        char part[16];
        std::string name = full;
        if (cut) {
            std::snprintf(part, sizeof part, ".%03d", k + 1);
            name += part;
        } else if (folder) {
            std::snprintf(part, sizeof part, "/%02d", k);
            name += part;
        }
        struct stat ps{};
        if (!Stat(name, ps) || S_ISDIR(ps.st_mode)) {
            if (folder) {
                break; // (the parts end at the first name that isn't there)
            }
            return nullptr;
        }
        if (ps.st_size <= 0) {
            return nullptr;
        }
        std::FILE* f = std::fopen(name.c_str(), "rb");
        if (!f) {
            return nullptr;
        }
        image->files.push_back(f);
        image->start.push_back(image->total);
        image->size.push_back(static_cast<std::uint64_t>(ps.st_size));
        image->total += static_cast<std::uint64_t>(ps.st_size);
    }
    if (image->files.empty()) {
        return nullptr;
    }
    return image;
}

} // namespace

namespace Platform {

bool UsbOpen(std::string& why) {
    if (!g_mount.empty()) {
        return true;
    }
    if (!g_started) {
        const Result rc = usbHsFsInitialize(0);
        char line[80];
        std::snprintf(line, sizeof line, "usbHsFsInitialize rc=0x%x", rc);
        Log(line);
        if (R_FAILED(rc)) {
            why = _("USB drives can't be read here (libusbhsfs: 0x") + [&] {
                char hex[16];
                std::snprintf(hex, sizeof hex, "%x", rc);
                return std::string{hex};
            }() + ")";
            return false;
        }
        g_started = true;
        // (a drive in already: mounted on libusbhsfs's thread, in a moment)
        UEvent* changed = usbHsFsGetStatusChangeUserEvent();
        for (int k = 0; k < 30 && usbHsFsGetMountedDeviceCount() == 0; ++k) {
            if (changed) {
                waitSingle(waiterForUEvent(changed), 100'000'000ull);
            } else {
                svcSleepThread(100'000'000ull);
            }
        }
    }
    g_mount = FirstMount();
    if (g_mount.empty()) {
        why = usbHsFsGetPhysicalDeviceCount() > 0 ? _("the USB drive has no FAT32 or exFAT partition that could be read")
                                                  : _("no USB drive answered");
        return false;
    }
    return true;
}

UsbSpeed UsbMeasured() {
    return {}; // (not measured on the Switch 1: the menu then leaves the speed out)
}

void UsbReadForm(unsigned& urb_size, unsigned& urbs) {
    urb_size = 0x1000, urbs = 4; // (a HEN's, on the Switch 2 only)
}

void UsbClose() {
    if (g_started) {
        usbHsFsExit();
        Log(g_mount.empty() ? "stopped watching" : "let go");
        g_started = false;
        g_mount.clear();
    }
}

bool UsbChanged() {
    if (!g_started) {
        return false;
    }
    UEvent* changed = usbHsFsGetStatusChangeUserEvent();
    if (!changed || R_FAILED(waitSingle(waiterForUEvent(changed), 0))) {
        return false;
    }
    // (the drive in use still mounted: another drive put in beside it, nothing changed for this one)
    if (!g_mount.empty()) {
        struct stat st{};
        if (Stat(g_mount + "/", st)) {
            Log("a drive changed; the one in use is still there");
            return false;
        }
        Log("the drive was taken out");
    } else {
        Log("a drive was put in");
    }
    return true;
}

std::vector<UsbEntry> UsbList(const std::string& path) {
    std::vector<UsbEntry> out;
    if (g_mount.empty()) {
        return out;
    }
    std::string dir = g_mount + (path.empty() ? "/" : (path[0] == '/' ? path : "/" + path));
    DIR* d = opendir(dir.c_str());
    if (!d) {
        return out;
    }
    if (dir.back() != '/') {
        dir += '/';
    }
    while (dirent* e = readdir(d)) {
        const std::string name = e->d_name;
        if (name == "." || name == "..") {
            continue;
        }
        struct stat st{};
        if (!Stat(dir + name, st)) {
            continue;
        }
        out.push_back({name, S_ISDIR(st.st_mode), S_ISDIR(st.st_mode) ? 0 : static_cast<std::uint64_t>(st.st_size)});
    }
    closedir(d);
    return out;
}

std::uint64_t UsbImageSize(const std::string& path) {
    const auto image = OpenImage(path);
    return image ? image->total : 0;
}

Nup::ReadFn UsbReader(const std::string& path, std::uint64_t& size) {
    std::shared_ptr<Image> image = OpenImage(path);
    if (!image) {
        return {};
    }
    size = image->total;
    return [image](std::uint64_t at, void* to, std::size_t n) { return !g_mount.empty() && image->Read(at, to, n); };
}

bool UsbCopy(const std::string& from, const std::string& to_card_path, std::string& why) {
    if (g_mount.empty()) {
        why = _("the USB drive isn't open");
        return false;
    }
    const std::string source = g_mount + (from.empty() || from[0] != '/' ? "/" : "") + from;
    std::FILE* in = std::fopen(source.c_str(), "rb");
    if (!in) {
        why = from + _(" can't be read from the USB drive");
        return false;
    }
    const std::string to = Flow::OnCard(to_card_path), temp = to + ".tmp";
    std::FILE* out = std::fopen(temp.c_str(), "wb");
    if (!out) {
        std::fclose(in);
        why = to_card_path + _(" can't be written");
        return false;
    }
    std::vector<unsigned char> buf(0x40000);
    bool ok = true;
    for (;;) {
        const std::size_t n = std::fread(buf.data(), 1, buf.size(), in);
        if (n == 0) {
            ok = !std::ferror(in);
            break;
        }
        if (std::fwrite(buf.data(), 1, n, out) != n) {
            ok = false;
            break;
        }
    }
    std::fclose(in);
    if (std::fclose(out) != 0) {
        ok = false;
    }
    std::remove(to.c_str());
    if (!ok || std::rename(temp.c_str(), to.c_str()) != 0) {
        std::remove(temp.c_str());
        why = _("copying ") + from + _(" from the USB drive to ") + to_card_path + _(" failed");
        return false;
    }
    return true;
}

bool HenReadsUsb() {
    return false; // (no HEN on the Switch 1: a game of the drive is copied to the card, or run by the game loader)
}

} // namespace Platform
