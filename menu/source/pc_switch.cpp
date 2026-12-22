// SPDX-License-Identifier: GPL-2.0-or-later

// A PC that serves game folders on the local network (experimental): the Platform::Pc calls of platform.h. The PC runs the
// nx2-flow companion (or the kaiHEN fork's tools/net_image_server.py); the protocol is that fork's hen/source/net_client.hpp:
// a request "NXN1", an operation, an offset and a size; a reply "NXN1", a status and a size. The menu lists the PC's folders
// and copies each game's small files with it; as a game runs, HEN reads its RomFS image from the PC the same way.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <switch.h>

#include "library.h"
#include "lfs/lfs_run.h"
#include "platform.h"
#include "lang.h" // (last: its _() is a macro)

namespace {
constexpr unsigned short kPort = 28380;
constexpr std::uint32_t kOpen = 1, kRead = 2, kList = 3;
constexpr std::size_t kPiece = 0x40000;

struct Request {
    char magic[4];
    std::uint32_t operation;
    std::uint64_t offset;
    std::uint32_t size;
    std::uint32_t zero;
};
struct Reply {
    char magic[4];
    std::uint32_t status;
    std::uint64_t size;
};

int g_fd = -1;
std::string g_why;

void Drop() {
    if (g_fd >= 0) {
        close(g_fd);
    }
    g_fd = -1;
}

bool SendAll(const void* bytes, std::size_t size) {
    const char* at = static_cast<const char*>(bytes);
    while (size) {
        const ssize_t n = send(g_fd, at, size, 0);
        if (n <= 0) {
            return false;
        }
        at += n, size -= static_cast<std::size_t>(n);
    }
    return true;
}

bool ReceiveAll(void* bytes, std::size_t size) {
    char* at = static_cast<char*>(bytes);
    while (size) {
        const ssize_t n = recv(g_fd, at, size, 0);
        if (n <= 0) {
            return false;
        }
        at += n, size -= static_cast<std::size_t>(n);
    }
    return true;
}

/// One request and its reply's head. False, with g_why: the connection broke (it is dropped) or the PC said no.
bool Exchange(std::uint32_t operation, std::uint64_t offset, std::uint32_t size, const std::string& path, Reply& reply) {
    if (g_fd < 0) {
        g_why = _("no connection to the PC");
        return false;
    }
    const Request request = {{'N', 'X', 'N', '1'}, operation, offset, size, 0};
    if (!SendAll(&request, sizeof request) || (!path.empty() && !SendAll(path.data(), path.size())) ||
        !ReceiveAll(&reply, sizeof reply) || std::memcmp(reply.magic, "NXN1", 4) != 0) {
        g_why = _("the connection to the PC broke");
        Drop();
        return false;
    }
    if (reply.status) {
        g_why = reply.status == 2 ? _("it isn't in the folder the PC serves") : _("the PC refused");
        return false;
    }
    return true;
}

/// "a.b.c.d" or "a.b.c.d:port", a private address (games are read from the local network only).
bool ParseHost(const std::string& host, in_addr& address, unsigned short& port) {
    const std::size_t colon = host.find(':');
    port = colon == std::string::npos ? kPort : static_cast<unsigned short>(std::atoi(host.c_str() + colon + 1));
    if (!port || inet_aton(host.substr(0, colon).c_str(), &address) == 0) {
        return false;
    }
    const std::uint32_t ip = ntohl(address.s_addr);
    const unsigned a = ip >> 24, b = ip >> 16 & 0xff;
    return a == 10 || (a == 192 && b == 168) || (a == 172 && b >= 16 && b <= 31);
}

std::string g_open_path; // (the file the PC has open for this connection: one at a time)

bool OpenFile(const std::string& path, std::uint64_t& size) {
    Reply reply{};
    g_open_path.clear();
    if (!Exchange(kOpen, 0, static_cast<std::uint32_t>(path.size()), path, reply)) {
        return false;
    }
    size = reply.size;
    g_open_path = path;
    return true;
}

bool ReadPiece(std::uint64_t offset, void* out, std::size_t size) {
    Reply reply{};
    if (!Exchange(kRead, offset, static_cast<std::uint32_t>(size), {}, reply)) {
        return false;
    }
    if (reply.size != size || !ReceiveAll(out, size)) {
        g_why = _("the connection to the PC broke");
        Drop();
        return false;
    }
    return true;
}
} // namespace

namespace Platform {

bool PcFind(std::string& host, std::string& why) {
    if (!StartNetwork()) {
        why = _("the console has no network");
        return false;
    }
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        why = "no socket";
        return false;
    }
    int on = 1;
    setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &on, sizeof on);
    timeval wait{0, 600000};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
    // asked of everyone on the network, and of this console's own part of it (its address with 255 at the end)
    const std::uint32_t own = ntohl(gethostid());
    const std::uint32_t to[2] = {0xffffffffu, own | 0xffu};
    bool found = false;
    for (int round = 0; round < 3 && !found; ++round) {
        for (const std::uint32_t address : to) {
            sockaddr_in all{};
            all.sin_family = AF_INET;
            all.sin_port = htons(kPort);
            all.sin_addr.s_addr = htonl(address);
            sendto(fd, "NXN1?", 5, 0, reinterpret_cast<sockaddr*>(&all), sizeof all);
        }
        for (int k = 0; k < 4 && !found; ++k) {
            unsigned char answer[64];
            sockaddr_in from{};
            socklen_t length = sizeof from;
            const ssize_t n = recvfrom(fd, answer, sizeof answer, 0, reinterpret_cast<sockaddr*>(&from), &length);
            if (n < 0) {
                break; // (nobody answered in time)
            }
            if (n >= 7 && std::memcmp(answer, "NXN1!", 5) == 0) {
                const unsigned port = answer[5] | answer[6] << 8;
                host = std::string{inet_ntoa(from.sin_addr)} + ":" + std::to_string(port);
                in_addr parsed{};
                unsigned short parsed_port = 0;
                found = ParseHost(host, parsed, parsed_port);
            }
        }
    }
    close(fd);
    if (!found) {
        why = _("no PC answered on this network: is the companion serving games, on the same network as the console?");
    }
    return found;
}

bool PcOpen(const std::string& host, std::string& why) {
    Drop();
    in_addr address{};
    unsigned short port = 0;
    if (!ParseHost(host, address, port)) {
        why = "\"" + host + _("\" isn't an address of a local network (like 192.168.0.67)");
        return false;
    }
    if (!StartNetwork()) {
        why = _("the console has no network");
        return false;
    }
    g_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (g_fd < 0) {
        why = "no socket";
        return false;
    }
    timeval wait{5, 0};
    setsockopt(g_fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
    setsockopt(g_fd, SOL_SOCKET, SO_SNDTIMEO, &wait, sizeof wait);
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_port = htons(port);
    to.sin_addr = address;
    if (connect(g_fd, reinterpret_cast<sockaddr*>(&to), sizeof to) != 0) {
        Drop();
        why = _("the PC at ") + host + _(" doesn't answer: is the companion serving games, on the same network as the console?");
        return false;
    }
    Reply reply{};
    if (!Exchange(kList, 0, 1, "/", reply)) {
        why = _("what answers at ") + host + _(" isn't serving games (") + g_why + ")";
        Drop();
        return false;
    }
    std::vector<char> skip(static_cast<std::size_t>(std::min<std::uint64_t>(reply.size, 1 << 20)));
    if (reply.size > skip.size() || (!skip.empty() && !ReceiveAll(skip.data(), skip.size()))) {
        why = _("the connection to the PC broke");
        Drop();
        return false;
    }
    return true;
}

void PcClose() {
    Drop();
}

std::vector<UsbEntry> PcList(const std::string& path, bool* whole) {
    std::vector<UsbEntry> out;
    if (whole) {
        *whole = false;
    }
    Reply reply{};
    if (!Exchange(kList, 0, static_cast<std::uint32_t>(path.size()), path, reply) || reply.size > (4u << 20)) {
        return out;
    }
    std::string text(static_cast<std::size_t>(reply.size), '\0');
    if (!text.empty() && !ReceiveAll(text.data(), text.size())) {
        Drop();
        return out;
    }
    if (whole) {
        *whole = true;
    }
    // a line an entry: "D name", or "F size name"
    for (std::size_t at = 0; at < text.size();) {
        std::size_t end = text.find('\n', at);
        if (end == std::string::npos) {
            end = text.size();
        }
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        if (line.size() > 2 && line[0] == 'D' && line[1] == ' ') {
            out.push_back({line.substr(2), true, 0});
        } else if (line.size() > 2 && line[0] == 'F' && line[1] == ' ') {
            const std::size_t space = line.find(' ', 2);
            if (space != std::string::npos && space + 1 < line.size()) {
                out.push_back({line.substr(space + 1), false, std::strtoull(line.c_str() + 2, nullptr, 10)});
            }
        }
    }
    return out;
}

std::uint64_t PcImageSize(const std::string& path) {
    std::uint64_t size = 0;
    return OpenFile(path, size) ? size : 0;
}

Nup::ReadFn PcReader(const std::string& path, std::uint64_t& size) {
    if (!OpenFile(path, size)) {
        return {};
    }
    const std::uint64_t bytes = size;
    return [path, bytes](std::uint64_t at, void* to, std::size_t n) {
        if (at > bytes || n > bytes - at) {
            return false;
        }
        std::uint64_t again = 0;
        if (g_open_path != path && !OpenFile(path, again)) {
            return false;
        }
        for (char* p = static_cast<char*>(to); n;) {
            const std::size_t piece = std::min(n, kPiece);
            if (!ReadPiece(at, p, piece)) {
                return false;
            }
            p += piece, at += piece, n -= piece;
        }
        return true;
    };
}

bool PcCopy(const std::string& from, const std::string& to_card_path, std::string& why) {
    std::uint64_t size = 0;
    if (!OpenFile(from, size)) {
        why = from + _(" can't be read from the PC (") + g_why + ")";
        return false;
    }
    const std::string to = Flow::OnCard(to_card_path), temp = to + ".tmp";
    std::FILE* out = std::fopen(temp.c_str(), "wb");
    if (!out) {
        why = to_card_path + _(" can't be written");
        return false;
    }
    std::vector<unsigned char> buf(kPiece);
    bool ok = true;
    for (std::uint64_t at = 0; ok && at < size;) {
        const std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(buf.size(), size - at));
        ok = ReadPiece(at, buf.data(), n) && std::fwrite(buf.data(), 1, n, out) == n;
        at += n;
    }
    if (std::fclose(out) != 0) {
        ok = false;
    }
    std::remove(to.c_str());
    if (!ok || std::rename(temp.c_str(), to.c_str()) != 0) {
        std::remove(temp.c_str());
        why = _("copying ") + from + _(" from the PC to ") + to_card_path + _(" failed");
        return false;
    }
    return true;
}

double PcMeasure(const std::string& image) {
    std::uint64_t size = 0;
    if (!OpenFile(image, size) || size < kPiece) {
        return 0;
    }
    // as a game reads it: requests of 256 KiB, 8 MiB of them from the image's start
    const std::uint64_t total = std::min<std::uint64_t>(size / kPiece * kPiece, 8u << 20);
    std::vector<unsigned char> buf(kPiece);
    const u64 start = armGetSystemTick();
    for (std::uint64_t at = 0; at < total; at += kPiece) {
        if (!ReadPiece(at, buf.data(), kPiece)) {
            return 0;
        }
    }
    const double seconds = static_cast<double>(armTicksToNs(armGetSystemTick() - start)) / 1e9;
    return seconds > 0 ? static_cast<double>(total) / 1e6 / seconds : 0;
}

bool PcWifi(unsigned& strength) {
    static bool nifm_ready = false;
    if (!nifm_ready) {
        nifm_ready = R_SUCCEEDED(nifmInitialize(NifmServiceType_User));
    }
    NifmInternetConnectionType type{};
    u32 bars = 0;
    NifmInternetConnectionStatus status{};
    if (!nifm_ready || R_FAILED(nifmGetInternetConnectionStatus(&type, &bars, &status))) {
        return false; // (not known: said as a cable)
    }
    strength = bars;
    return type == NifmInternetConnectionType_WiFi;
}

bool HenReadsNet() {
    return lfs_hen_reads_net() != 0;
}

} // namespace Platform
