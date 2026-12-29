#include "../src/userlayout.h"
#include <QTemporaryDir>
#include "../src/keymap.h"

#include <xkbcommon/xkbcommon-compose.h>

#include <algorithm>
#include <cstdlib>
#include <iostream>

#define CHECK(condition) do { \
    if (!(condition)) { \
        std::cerr << "Failed at line " << __LINE__ << ": " #condition << '\n'; \
        return EXIT_FAILURE; \
    } \
} while (false)

int main()
{
    QTemporaryDir directory;
    CHECK(directory.isValid());
    qputenv("XDG_CONFIG_HOME", directory.path().toUtf8());
    CHECK(!installedLayouts().isEmpty());
    KeyboardMap map;
    CHECK(map.load({"cz", "qwerty", {}}, "pc105", {}));
    const auto original = keyLevels(map.base(), "AE02");
    CHECK(original.size() == 4);
    CHECK(original[3].symbols == QList<xkb_keysym_t>{XKB_KEY_dead_caron});
    CHECK(original[3].modifiers.contains("Shift"));

    auto levels = original;
    CHECK(parseSymbols("dead_acute", levels[3].symbols));
    const auto edited = map.compile({{"AE02", levels}});
    CHECK(edited);
    const auto result = keyLevels(edited.get(), "AE02");
    CHECK(result.size() == original.size());
    CHECK(result[3].symbols == QList<xkb_keysym_t>{XKB_KEY_dead_acute});
    CHECK(keyLevels(edited.get(), "AE03")[3].symbols == keyLevels(map.base(), "AE03")[3].symbols);
    for (int i = 0; i < result.size(); ++i)
        CHECK(result[i].modifiers == original[i].modifiers);

    const std::unique_ptr<xkb_compose_table, decltype(&xkb_compose_table_unref)> table(
        xkb_compose_table_new_from_locale(map.context(), "C.UTF-8", XKB_COMPOSE_COMPILE_NO_FLAGS), xkb_compose_table_unref);
    CHECK(table);
    const std::unique_ptr<xkb_compose_state, decltype(&xkb_compose_state_unref)> compose(
        xkb_compose_state_new(table.get(), XKB_COMPOSE_STATE_NO_FLAGS), xkb_compose_state_unref);
    CHECK(compose);
    xkb_compose_state_feed(compose.get(), result[3].symbols.front());
    CHECK(xkb_compose_state_get_status(compose.get()) == XKB_COMPOSE_COMPOSING);
    xkb_compose_state_feed(compose.get(), XKB_KEY_e);
    CHECK(xkb_compose_state_get_one_sym(compose.get()) == XKB_KEY_eacute);

    CHECK(map.load({"us", {}, {}}, "pc105", {}));
    auto letters = keyLevels(map.base(), "AC01");
    CHECK(letters.size() == 2);
    CHECK(parseSymbols("★", letters[0].symbols));
    const auto custom = map.compile({{"AC01", letters}});
    CHECK(custom);
    CHECK(keyLevels(custom.get(), "AC01")[0].symbols == letters[0].symbols);
    CHECK(keyLevels(custom.get(), "AC01")[1].modifiers == letters[1].modifiers);
    Layout saved;
    CHECK(saveUserLayout(map, {{"AC01", letters}}, {"us", {}, {}},
                         "Test & vlastní", "pc105", {}, saved).isEmpty());
    CHECK(map.load(saved, "pc105", {}));
    CHECK(keyLevels(map.base(), "AC01") == letters);
    const auto catalog = installedLayouts();
    CHECK(std::any_of(catalog.begin(), catalog.end(), [&saved](const Layout &item) {
        return item.name == saved.name && item.description == saved.description;
    }));
    const auto serialize = [](xkb_keymap *keymap) {
        const std::unique_ptr<char, decltype(&std::free)> text(
            xkb_keymap_get_as_string(keymap, XKB_KEYMAP_FORMAT_TEXT_V1), std::free);
        return QByteArray(text.get());
    };
    KeyboardMap imported;
    CHECK(imported.loadFile(serialize(edited.get())));
    CHECK(keyLevels(imported.base(), "AE02") == result);
    auto importedLevels = result;
    CHECK(parseSymbols("dead_grave", importedLevels[3].symbols));
    const auto modifiedImport = imported.compile({{"AE02", importedLevels}});
    CHECK(modifiedImport);
    CHECK(keyLevels(modifiedImport.get(), "AE02") == importedLevels);
    CHECK(keyLevels(modifiedImport.get(), "AE03") == keyLevels(edited.get(), "AE03"));
    CHECK(imported.loadFile(serialize(modifiedImport.get())));
    CHECK(!imported.loadFile("invalid keymap"));
    CHECK(keyLevels(imported.base(), "AE02") == importedLevels);
    CHECK(imported.load({"us", {}, {}}, "pc105", {}));
    CHECK(keyLevels(imported.base(), "AC01")[0].symbols == QList<xkb_keysym_t>{XKB_KEY_a});
    CHECK(imported.loadFile(serialize(imported.base())));
    auto importedLetters = keyLevels(imported.base(), "AC01");
    const auto letterModifiers = importedLetters[1].modifiers;
    CHECK(letterModifiers.contains("Lock"));
    CHECK(parseSymbols("★", importedLetters[0].symbols));
    const auto modifiedLetters = imported.compile({{"AC01", importedLetters}});
    CHECK(modifiedLetters);
    CHECK(keyLevels(modifiedLetters.get(), "AC01") == importedLetters);
    CHECK(keyLevels(modifiedLetters.get(), "AC01")[1].modifiers == letterModifiers);
    CHECK(map.load({"us,cz", {}, {}}, "pc105", {}));
    CHECK(xkb_keymap_num_layouts(map.base()) == 2);
    CHECK(!imported.loadFile(serialize(map.base())));
    return EXIT_SUCCESS;
}
