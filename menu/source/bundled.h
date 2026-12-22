// SPDX-License-Identifier: GPL-2.0-or-later
//
// What nx2-flow needs beside it on the card, built into it: the game loader, the service stand-in, the plugins and the licenses.
// nx2-flow.nro alone is then the whole install: it writes them as it opens, where they are missing or aren't this build's.
#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace Flow::Bundled {

struct File {
    const char* path; // (of the card)
    const unsigned char* data;
    std::size_t size;
};

/// The files this build has in it (none on a computer, nor in the Switch 1's), and its plugins.
std::vector<File> Files();
std::vector<File> Plugins();

/// Each file on the card as it is here: compared whole, and written (beside it, read back, then put in its place) when it
/// differs. False, with the first that couldn't be written, when any is not there as it should.
bool Write(const std::vector<File>& files, std::string& why);
/// The plugins, only on a card without their folder: one the user changed or deleted stays so.
bool WritePlugins(const std::vector<File>& files, std::string& why);

/// This program in its own place (kMenuNro), where the HOME icons, the game loader and the updates look for it: opened from
/// elsewhere (`self`: a path of the card) it is moved there from /switch, or copied from any other folder, when there is none
/// there or an older one (`version`: this build's). The path it has from now on.
std::string Settle(const std::string& self, const char* version);

} // namespace Flow::Bundled
