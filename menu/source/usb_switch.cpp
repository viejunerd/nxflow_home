// SPDX-License-Identifier: GPL-2.0-or-later

// A USB drive on the console (experimental): the Platform calls of platform.h over usb/ (usb:hs, SCSI, FatFs read-only).
// The drive is opened when the menu first lists it, and let go before a game starts (HEN opens it itself for the game's RomFS).

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include <switch.h>

#include "library.h"
#include "lfs/lfs_run.h"
#include "platform.h"
#include "usb/usbms.h"
#include "lang.h" // (last: its _() is a macro)

namespace {
bool g_mounted = false;
bool g_watching = false;  // (no drive: usb:hs stays open, only to hear of one put in)
std::string g_why;
std::FILE* g_log = nullptr;

Result g_open_rc = 0;
// The read form HEN is told to use: the fastest one measured (4 KiB x 4, the form known to work, until then).
u32 g_urb = 0x1000, g_urbs = 4;
// What the drive read at when it was opened (Platform::UsbMeasured).
Platform::UsbSpeed g_speed;

Result OpenUsbHs(Service* out) {
    return g_open_rc = smGetService(out, "usb:hs");
}

void Log(const char* line) {
    // (the drive's own words, for when it isn't read: /nx2-flow/usb-log.txt)
    if (!g_log) {
        Flow::MakeFolders(Flow::kHome);
        g_log = std::fopen(Flow::OnCard(std::string{Flow::kHome} + "/usb-log.txt").c_str(), "w");
    }
    if (g_log) {
        std::fprintf(g_log, "%s\n", line);
        std::fflush(g_log);
    }
}

// MiB/s of 8 MiB read in pieces of 256 KiB from the partition's start, at the form set; -1 when a read failed.
double Measure() {
    const UsbmsInfo* info = usbms_info();
    const u32 piece = 0x40000, blocks = piece / info->block_size;
    std::vector<u8> buf(piece);
    u32 lba = info->partition_lba;
    const u64 start = armGetSystemTick();
    for (u32 done = 0; done < (8u << 20); done += piece, lba += blocks) {
        if (lba + blocks > info->block_count || usbms_read_blocks(lba, blocks, buf.data())) {
            return -1;
        }
    }
    const u64 ns = armTicksToNs(armGetSystemTick() - start);
    return ns ? 8.0 * 1e9 / (double)ns : 0;
}

// MiB/s of 24 reads of 64 KiB at places spread over the volume, out of order (what a game does between its loading
// screens); -1 when a read failed, 0 when the volume is too small to tell.
double MeasureApart() {
    const UsbmsInfo* info = usbms_info();
    const u32 piece = 0x10000, reads = 24;
    const u32 blocks = info->block_size ? piece / info->block_size : 0;
    if (!blocks || info->block_count <= info->partition_lba || info->block_count - info->partition_lba < blocks * reads * 2) {
        return 0;
    }
    const u64 span = info->block_count - info->partition_lba - blocks;
    std::vector<u8> buf(piece);
    const u64 start = armGetSystemTick();
    for (u32 i = 0; i < reads; i++) {
        const u32 lba = info->partition_lba + static_cast<u32>(span / reads * ((i * 7) % reads));
        if (usbms_read_blocks(lba, blocks, buf.data())) {
            return -1;
        }
    }
    const u64 ns = armTicksToNs(armGetSystemTick() - start);
    return ns ? (reads * piece / 1048576.0) * 1e9 / (double)ns : 0;
}

// Takes the drive with room for the largest form, measures the forms and keeps the fastest. 0: mounted.
int AttachMeasured() {
    static const u32 forms[][2] = {{0x1000, 4}, {0x4000, 4}, {0x10000, 4}};
    g_urb = 0x1000, g_urbs = 4;
    int attach = usbms_attach(0x10000, 4);
    if (attach != 0 || usbms_mount()) {
        return attach != 0 ? attach : -1;
    }
    char line[300];
    int length = std::snprintf(line, sizeof line, "speed:");
    double best = 0;
    bool failed = false;
    for (const auto& form : forms) {
        if (usbms_set_transfer(form[0], form[1])) {
            break;
        }
        const double mbs = Measure();
        if (mbs < 0) {
            length += std::snprintf(line + length, sizeof line - length, " %ux%uK failed (%s);", form[1], form[0] >> 10,
                                    usbms_error());
            failed = true;
            break;
        }
        length += std::snprintf(line + length, sizeof line - length, " %ux%uK %.1f MB/s;", form[1], form[0] >> 10, mbs);
        if (mbs > best * 1.05) {  // (a larger form only when it is really faster)
            best = mbs, g_urb = form[0], g_urbs = form[1];
        }
    }
    double apart = 0;
    if (!failed) {
        usbms_set_transfer(g_urb, g_urbs);
        apart = MeasureApart();
        if (apart < 0) {
            length += std::snprintf(line + length, sizeof line - length, " apart failed (%s);", usbms_error());
            apart = 0;
            failed = true;
        } else {
            length += std::snprintf(line + length, sizeof line - length, " apart 24x64K %.1f MB/s;", apart);
        }
    }
    if (failed) {
        // a failed transfer leaves the drive taking no more: again, at the form known to work
        g_urb = 0x1000, g_urbs = 4;
        usbms_close();
        if (usbms_open(OpenUsbHs, Log, 3000) || (attach = usbms_attach(0x1000, 4)) != 0 || usbms_mount()) {
            Log(line);
            return attach != 0 ? attach : -1;
        }
    }
    g_speed.row = best, g_speed.apart = apart, g_speed.packet = usbms_info()->in_max_packet;
    std::snprintf(line + length, sizeof line - length, " HEN is told %ux%uK", g_urbs, g_urb >> 10);
    Log(line);
    return 0;
}

struct Listing {
    std::vector<Platform::UsbEntry>* out;
};
void Each(const char* name, int is_dir, u64 size, void* context) {
    static_cast<Listing*>(context)->out->push_back({name, is_dir != 0, size});
}
} // namespace

namespace Platform {

bool UsbOpen(std::string& why) {
    if (g_mounted) {
        return true;
    }
    if (g_watching) {
        usbms_close();
        g_watching = false;
    }
    g_speed = {};
    // (the forms of a read measured, the fastest kept: 4 KiB x 4 is the one known to work on Switch 2)
    int attach = 0;
    if (usbms_open(OpenUsbHs, Log, 3000) || (attach = AttachMeasured()) != 0) {
        g_why = usbms_error();
        if (g_why.empty()) {
            g_why = _("no USB drive answered");
        }
        if (g_open_rc == 0x615) {
            // (SM: out of sessions. usb:hs gives one: a kaiHEN that serves a game from the drive keeps it, and so does another
            // homebrew program that was left in this same process without letting go)
            g_why = _("the drive is in use by another program. Close the game this menu runs over from HOME and open it again; if "
                    "that doesn't help, restart the console");
        }
        why = g_why;
        usbms_close();
        // with no drive at all, usb:hs is kept open (no wait) to hear of one put in. Not after a drive that failed: it is
        // offered again at once, and would be tried over and over.
        if (attach == USBMS_NO_DRIVE && usbms_open(OpenUsbHs, Log, 0) == 0) {
            usbms_changed();
            g_watching = true;
            Log("watching for a drive");
        }
        return false;
    }
    usbms_changed();  // (what taking the drive itself signalled)
    const UsbmsInfo* info = usbms_info();
    char line[200];
    std::snprintf(line, sizeof line, "mounted: %.8s %.16s %04x:%04x, %u blocks of %u, fs %u", info->vendor, info->product, info->vid,
                  info->pid, info->block_count, info->block_size, info->fs_type);
    Log(line);
    g_mounted = true;
    return true;
}

UsbSpeed UsbMeasured() {
    return g_mounted ? g_speed : UsbSpeed{};
}

void UsbReadForm(unsigned& urb_size, unsigned& urbs) {
    urb_size = g_urb, urbs = g_urbs;
}

void UsbClose() {
    if (g_mounted || g_watching) {
        usbms_close();
        Log(g_mounted ? "let go" : "stopped watching");
        g_mounted = g_watching = false;
    }
}

bool UsbChanged() {
    if (!usbms_changed()) {
        return false;
    }
    if (g_watching) {
        Log("a drive was put in");
        return true;
    }
    if (!g_mounted) {
        return false;
    }
    // the drive in use still answers (another drive put in beside it, or a signal of its own): nothing changed
    const u32 block = usbms_info()->block_size;
    if (block && block <= 0x4000) {
        std::vector<unsigned char> buf(block);
        if (usbms_read_blocks(0, 1, buf.data()) == 0) {
            Log("usb:hs changed; the drive in use still answers");
            return false;
        }
    }
    Log("the drive was taken out");
    return true;
}

std::vector<UsbEntry> UsbList(const std::string& path) {
    std::vector<UsbEntry> out;
    if (!g_mounted) {
        return out;
    }
    Listing l{&out};
    if (usbms_list(path.empty() ? "/" : path.c_str(), Each, &l) < 0) {
        out.clear();
    }
    return out;
}

std::uint64_t UsbImageSize(const std::string& path) {
    if (!g_mounted) {
        return 0;
    }
    u64 size = 0;
    UsbmsImage* image = usbms_image_open(path.c_str(), &size);
    if (!image) {
        return 0;
    }
    usbms_image_close(image);
    return size;
}

Nup::ReadFn UsbReader(const std::string& path, std::uint64_t& size) {
    if (!g_mounted) {
        return {};
    }
    u64 bytes = 0;
    UsbmsImage* image = usbms_image_open(path.c_str(), &bytes);
    if (!image) {
        return {};
    }
    size = bytes;
    std::shared_ptr<UsbmsImage> kept{image, [](UsbmsImage* i) { usbms_image_close(i); }};
    return [kept, bytes](std::uint64_t at, void* to, std::size_t n) {
        return g_mounted && at <= bytes && n <= bytes - at && usbms_image_read(kept.get(), at, to, n) == 0;
    };
}

bool UsbCopy(const std::string& from, const std::string& to_card_path, std::string& why) {
    if (!g_mounted) {
        why = _("the USB drive isn't open");
        return false;
    }
    u64 size = 0;
    UsbmsFile* f = usbms_file_open(from.c_str(), &size);
    if (!f) {
        why = from + _(" can't be read from the USB drive (") + usbms_error() + ")";
        return false;
    }
    const std::string to = Flow::OnCard(to_card_path), temp = to + ".tmp";
    std::FILE* out = std::fopen(temp.c_str(), "wb");
    if (!out) {
        usbms_file_close(f);
        why = to_card_path + _(" can't be written");
        return false;
    }
    std::vector<unsigned char> buf(0x40000);
    bool ok = true;
    for (u64 at = 0; ok && at < size;) {
        const std::size_t n = static_cast<std::size_t>(std::min<u64>(buf.size(), size - at));
        ok = usbms_file_read(f, at, buf.data(), n) == 0 && std::fwrite(buf.data(), 1, n, out) == n;
        at += n;
    }
    usbms_file_close(f);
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
    return lfs_hen_reads_usb() != 0;
}

} // namespace Platform
