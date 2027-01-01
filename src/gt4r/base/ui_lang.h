#pragma once

// Launcher and app-menu UI localization (Settings > Language, [ui] language = en | es).
// Defaults to English ("en") so existing behavior and tests remain unchanged unless opted in.
// Translations are looked up at draw time from canonical English keys so internal comparisons
// (switches, focus restoration, dropdown selection) stay language-independent.

#include <cstddef>
#include <string>
#include <string_view>

namespace gt4r::ui_lang {

enum class Lang { En, Es };

// Parses `[ui] language` ("es", "spanish", "español" -> Es; anything else -> En).
Lang parse(std::string_view value);

// Canonical config code ("en", "es") and native display name ("English", "Español").
const char* code(Lang lang);
const char* native_name(Lang lang);

// Process-wide active UI language (defaults to En).
Lang current();
void set(Lang lang);

// Exact lookup in the active language; returns `en` unchanged for English or unknown strings.
std::string_view tr(std::string_view en);

// Null-terminated exact lookup for static string-literal labels (such as tab headers).
const char* tr_cstr(const char* en);

// Convenience std::string wrapper around `tr`.
std::string tr_str(std::string_view en);

// Translates row values and choice labels, handling exact matches as well as dynamic
// composite labels like "Automatic (4x MSAA)", "Automatic (per pixel)", "35 degrees",
// "20 % of the screen", and "Lowered when the GPU is too slow (now 85%)".
std::string tr_value(std::string_view en);

// Translates footer hint strings containing `{Button}` prompt tokens separated by spaces
// (for example "{Left/Right} Change   {L1|Tab} Next section   {Triangle} Back").
std::string tr_hint(std::string_view en);

// Translates common dynamic count labels ("0 active", "3 active", "12 files", etc.).
std::string tr_count(size_t n, std::string_view singular_en, std::string_view plural_en);

// Table inspection helpers for unit tests.
size_t spanish_entry_count();
bool spanish_table_is_sorted();

} // namespace gt4r::ui_lang
