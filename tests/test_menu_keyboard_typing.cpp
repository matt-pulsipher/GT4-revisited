// Letters typed on a real keyboard into the boot's name entry (menu/keyboard_typing.h): each presses the page's own key, so
// the page's script takes it with its case rule (the first letter a capital, the rest small) and its keys for Backspace
// and Enter.

#include "menu_run_flow.h"

#include "gt4r/menu/keyboard_typing.h"

#include <filesystem>

namespace fs = std::filesystem;

TEST(disc_menu_name_entry_typed) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const fs::path dir = fs::temp_directory_path() / "gt4r-test-typed-name";
    fs::remove_all(dir);
    fs::create_directories(dir);
    Flow f(*disc, "US", dir.string(), false);
    f.rt->boot();
    f.rt->start_project(f.rt->first_project());
    for (int i = 0; i < 400 && f.page() != "EntryRoot" && !f.rt->finished(); ++i) f.rt->update();
    f.rt->settle();
    CHECK(f.page() == "EntryRoot");
    menu::LiveWidget* keyboard = menu::KeyboardTyping::keyboard_of(f.rt->current_page());
    CHECK(keyboard && keyboard->name == "Keyboard");
    if (!keyboard) return;
    const std::shared_ptr<menu::LiveWidget> input = keyboard->child("input");
    auto typed = [&](const std::string& text) {
        menu::KeyboardTyping t;
        t.type(text);
        for (int i = 0; i < 600 && t.pending(); ++i) t.step(*f.rt), f.rt->update();
        f.rt->settle();
        return input ? input->data.text("value") : std::string();
    };
    const std::string name = typed("dRIVER 7!");
    std::printf("  typed \"dRIVER 7!\": \"%s\"\n", name.c_str());
    CHECK(name == "Driver"); // (no keys for the digit, the space or the mark)
    CHECK(typed("\b\b") == "Driv");
    CHECK(typed("abcdefghij") == "Drivabcdef"); // (10 letters at most)
    CHECK(typed("\n") == "Drivabcdef" && f.page() != "EntryRoot"); // Enter: the page's own question
    std::printf("  after Enter: %s\n", f.page().c_str());
    fs::remove_all(dir);
}

// Cloned template keys (named key_0_0 instead of key_a, carrying their letter in a child "label"
// TextFace) are found by KeyboardTyping without needing a disc.
TEST(menu_keyboard_typing_by_label) {
    const menu::Widget layout = menu::parse_layout(std::string_view(R"(RootWindow {
	name string {"EntryRoot"}
	children [1] {
		Composite {
			name string {"Keyboard"}
			children [4] {
				InputTextFace { name string {"input"} }
				Composite {
					name string {"key_0_0"}
					can_focus digit {1}
					children [1] { TextFace { name string {"label"} text string {"G"} } }
				}
				Composite {
					name string {"key_0_1"}
					can_focus digit {1}
					children [1] { TextFace { name string {"label"} text string {"T"} } }
				}
				Composite { name string {"key_enter"} can_focus digit {1} }
			}
		}
	}
})"));
    menu::Runtime rt([](const std::string&) -> std::optional<Bytes> { return std::nullopt; });
    std::shared_ptr<menu::LiveWidget> page = menu::LiveWidget::build(layout, rt.vm().root(), &rt);
    CHECK(menu::KeyboardTyping::keyboard_of(page.get()) == page->children[0].get());
    std::string pressed;
    page->define("onActivate", script::Vm::native("onActivate", [&](script::Vm&, const script::Value&, script::Args args) {
        if (args.size() >= 2) {
            const script::Value w = rt.vm().attribute(args[1], "widget");
            if (auto live = w.as<menu::LiveWidget>()) {
                if (live->name == "key_enter") pressed += '\n';
                else if (auto lbl = live->child("label")) pressed += lbl->data.text("text");
            }
        }
        return script::Value::integer(2);
    }));
    rt.open_page(page, true);
    rt.settle();
    menu::KeyboardTyping typing;
    typing.type("gt\n");
    for (int i = 0; i < 40 && typing.pending(); ++i) typing.step(rt), rt.update();
    rt.settle();
    CHECK(pressed == "GT\n");
}
