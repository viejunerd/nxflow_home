// SPDX-License-Identifier: GPL-2.0-or-later
// The menu's language: its text is written in English in the code, each piece in _() (N_() in a table of constants, put
// in _() where it is shown), and looked up here in the Spanish catalogue (lang/es.txt, made into lang_es.h by
// tools/make_lang.py) when Spanish is the one in use. Text the catalogue doesn't have is shown as it is.
#pragma once

#include <initializer_list>
#include <string>
#include <utility>
#include <string_view>
#include <unordered_map>

namespace Lang {

/// What the user chose in Settings (menu.cfg's menu_language=): the console's own language, or one of these.
enum Choice { Auto = 0, English = 1, Spanish = 2, ChoiceCount = 3 };

namespace detail {
inline bool spanish = false;
inline int choice = Auto;
inline std::string system_code; // The console's language code (es, es-419, en-US...), as the platform told it.

struct Pair {
    const char* en;
    const char* es;
};
inline constexpr Pair kSpanish[] = {
#include "lang_es.h"
};

inline const std::unordered_map<std::string_view, const char*>& SpanishTable() {
    static const std::unordered_map<std::string_view, const char*> table = [] {
        std::unordered_map<std::string_view, const char*> t;
        t.reserve(sizeof kSpanish / sizeof kSpanish[0]);
        for (const Pair& p : kSpanish) {
            t.emplace(p.en, p.es);
        }
        return t;
    }();
    return table;
}
} // namespace detail

/// The console's language code, told once at start: Auto follows it (Spanish for es and es-419).
inline void SetSystem(std::string code) {
    detail::system_code = std::move(code);
}

/// Uses this choice (Auto, English, Spanish) from now on.
inline void Choose(int choice) {
    detail::choice = choice >= Auto && choice < ChoiceCount ? choice : Auto;
    detail::spanish = detail::choice == Spanish ||
                      (detail::choice == Auto && detail::system_code.compare(0, 2, "es") == 0);
}

inline int Chosen() {
    return detail::choice;
}

inline bool IsSpanish() {
    return detail::spanish;
}

/// menu.cfg's value for a choice, and the choice for a value ("" and anything else: Auto).
inline const char* ChoiceKey(int choice) {
    return choice == English ? "en" : choice == Spanish ? "es" : "auto";
}
inline int ChoiceOf(std::string_view key) {
    return key == "en" ? English : key == "es" ? Spanish : Auto;
}

/// A piece of text in the language in use.
inline const char* Tr(const char* en) {
    if (!detail::spanish || !en) {
        return en;
    }
    const auto& t = detail::SpanishTable();
    const auto it = t.find(en);
    return it == t.end() ? en : it->second;
}
inline std::string Tr(const std::string& en) {
    if (!detail::spanish) {
        return en;
    }
    const auto& t = detail::SpanishTable();
    const auto it = t.find(en);
    return it == t.end() ? en : std::string{it->second};
}

/// The text with each {name} in it in place of its value, for a sentence whose words go in another order in another
/// language: Fill(_("{game} was moved to {place}"), {{"game", name}, {"place", where}}).
inline std::string Fill(std::string text, std::initializer_list<std::pair<std::string_view, std::string>> values) {
    for (const auto& [name, value] : values) {
        const std::string key = "{" + std::string{name} + "}";
        for (std::size_t at = text.find(key); at != std::string::npos; at = text.find(key, at + value.size())) {
            text.replace(at, key.size(), value);
        }
    }
    return text;
}

} // namespace Lang

#define _(s) ::Lang::Tr(s)
#define N_(s) s
