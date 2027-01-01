// UI language table and lookup (base/ui_lang.*): config parsing, table ordering,
// English passthrough, Spanish translations, footer prompt preservation, and counts.

#include "test_framework.h"

#include "gt4r/base/ui_lang.h"

using namespace gt4r;

namespace {

struct LangGuard {
    ui_lang::Lang saved = ui_lang::current();
    ~LangGuard() { ui_lang::set(saved); }
};

} // namespace

TEST(ui_lang_parse_and_table_order) {
    CHECK(ui_lang::parse("") == ui_lang::Lang::En);
    CHECK(ui_lang::parse("en") == ui_lang::Lang::En);
    CHECK(ui_lang::parse("unknown") == ui_lang::Lang::En);
    CHECK(ui_lang::parse("es") == ui_lang::Lang::Es);
    CHECK(ui_lang::parse("ES") == ui_lang::Lang::Es);
    CHECK(ui_lang::parse("Spanish") == ui_lang::Lang::Es);
    CHECK(ui_lang::parse("Español") == ui_lang::Lang::Es);

    CHECK(std::string_view(ui_lang::code(ui_lang::Lang::En)) == "en");
    CHECK(std::string_view(ui_lang::code(ui_lang::Lang::Es)) == "es");
    CHECK(std::string_view(ui_lang::native_name(ui_lang::Lang::En)) == "English");
    CHECK(std::string_view(ui_lang::native_name(ui_lang::Lang::Es)) == "Español");

    CHECK(ui_lang::spanish_entry_count() > 200);
    CHECK(ui_lang::spanish_table_is_sorted());
}

TEST(ui_lang_translations_and_hints) {
    LangGuard guard;

    // English leaves every string untouched.
    ui_lang::set(ui_lang::Lang::En);
    CHECK(ui_lang::tr("Settings") == "Settings");
    CHECK(ui_lang::tr("Play") == "Play");
    CHECK(ui_lang::tr_hint("{Left/Right} Change   {L1|Tab} Next section   {Triangle} Back") ==
          "{Left/Right} Change   {L1|Tab} Next section   {Triangle} Back");
    CHECK(ui_lang::tr_count(0, "active", "active") == "0 active");

    // Spanish translates core launcher, Settings, controls, saves, and footer strings while
    // preserving prompt tokens and passing unknown strings through unchanged.
    ui_lang::set(ui_lang::Lang::Es);
    CHECK(ui_lang::tr("Play") == "Jugar");
    CHECK(ui_lang::tr("Quick race") == "Carrera rápida");
    CHECK(ui_lang::tr("Online battle") == "Batalla en línea");
    CHECK(ui_lang::tr("Settings") == "Ajustes");
    CHECK(ui_lang::tr("Language") == "Idioma");
    CHECK(ui_lang::tr("Views & replays") == "Vistas y repeticiones");
    CHECK(ui_lang::tr("Disc & saves") == "Disco y partidas");
    CHECK(ui_lang::tr("Saved games") == "Partidas guardadas");
    CHECK(ui_lang::tr("Save editor") == "Editor de partidas");
    CHECK(ui_lang::tr("Developer tools") == "Herramientas de desarrollo");
    CHECK(ui_lang::tr("Auto ghost") == "Fantasma automático");
    CHECK(ui_lang::tr("Unlisted string 123") == "Unlisted string 123");
    CHECK(std::string_view(ui_lang::tr_cstr("Display")) == "Pantalla");

    CHECK(ui_lang::tr_hint("{Left/Right} Change   {L1|Tab} Next section   {Triangle|Escape} Sections") ==
          "{Left/Right} Cambiar   {L1|Tab} Siguiente sección   {Triangle|Escape} Secciones");
    CHECK(ui_lang::tr_hint("{Up/Down} Section   {Cross} Open   {Triangle} Back") ==
          "{Up/Down} Sección   {Cross} Abrir   {Triangle} Atrás");

    CHECK(ui_lang::tr_count(0, "active", "active") == "0 activos");
    CHECK(ui_lang::tr_count(1, "active", "active") == "1 activo");
    CHECK(ui_lang::tr_count(3, "active", "active") == "3 activos");
    CHECK(ui_lang::tr_count(2, "file", "files") == "2 archivos");

    CHECK(ui_lang::tr_value("Automatic (4x MSAA)") == "Automático (4x MSAA)");
    CHECK(ui_lang::tr_value("Automatic (Full)") == "Automático (Completo)");
    CHECK(ui_lang::tr_value("Automatic (per pixel)") == "Automático (por píxel)");
    CHECK(ui_lang::tr_value("Automatic (original order)") == "Automático (orden original)");
    CHECK(ui_lang::tr_value("Automatic (2D pages only)") == "Automático (solo páginas 2D)");
    CHECK(ui_lang::tr_value("Lowered when the GPU is too slow (now 85%)") ==
          "Se reduce si la GPU va justa (ahora 85%)");
    CHECK(ui_lang::tr_value("20 % of the screen") == "20 % de la pantalla");
    CHECK(ui_lang::tr_value("35 degrees") == "35 grados");
}
