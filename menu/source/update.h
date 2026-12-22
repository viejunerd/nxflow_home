// NXFlow Home's updates: the newest release of its repository on GitHub, and its nx2-flow.nro put in
// place of this one. It has everything else in it, and writes it as it opens (bundled.h). (0.9.1-home.5 to home.7 update to a
// release only when it has nx2-game.nro on its own too.)
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace Flow::Updater {

/// Where the releases are (github.com/<this>).
inline constexpr const char* kRepo = "viejunerd/nxflow_home";
/// This build's version, as its releases are tagged without their "v": 0.9.1-home.5 and so on ("dev" when not built by make).
const char* Version();

/// Which version is newer: below 0 when `a` is older than `b`, 0 the same, above 0 newer. A leading "v" is left out, numbers
/// are told apart as numbers ("home.10" is newer than "home.9") and anything else letter by letter.
int Compare(std::string_view a, std::string_view b);
/// A JSON text's first "<key>": "<text>" (enough for GitHub's answer: its tag_name), "" when it hasn't one.
std::string JsonText(const std::string& json, const std::string& key);
/// The SHA-256 a SHA256SUMS.txt gives a file ("<64 hex digits>  <name>" lines), lower case; "" when it doesn't name it.
std::string SumOf(const std::string& sums, const std::string& file);
/// A file's SHA-256, lower case hex; "" when it can't be read.
std::string Sha256File(const std::string& path);

/// One download over a secure connection: the url to a file (a path as fopen takes it). headers: lines to send with it, each
/// ended by \r\n. progress, when given: bytes so far and the whole (0 not said). False, with why, when it isn't all there.
using Fetch = std::function<bool(const std::string& url, const std::string& to, const std::string& headers,
                                 const std::function<void(std::uint64_t, std::uint64_t)>& progress, std::string& error)>;

/// The newest release's tag (v0.9.1-home.6...), as GitHub says it: false, with why, when it can't be asked.
bool Newest(const Fetch& fetch, const std::string& work_file, std::string& tag, std::string& error);

/// The program of that release in place of this one, in `folder` (as fopen takes it: the folder of nx2-flow.nro):
/// downloaded beside it, checked against the release's SHA256SUMS.txt, then put in its place (the old one back where a
/// step fails). progress: the file and its bytes so far, and the whole.
bool Install(const std::string& tag, const std::string& folder, const Fetch& fetch,
             const std::function<void(const std::string&, std::uint64_t, std::uint64_t)>& progress, std::string& error);

/// The question, asked in the background: Start asks GitHub (once at a time, with the given fetch), Poll says what it found
/// once it is done, a single time. Stop waits for it, as the program ends.
enum class Found { Nothing, Newer, Latest, Failed };
void Start(const Fetch& fetch, const std::string& work_file);
Found Poll(std::string& tag, std::string& error);
void Stop();

} // namespace Flow::Updater
