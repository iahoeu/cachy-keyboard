#include "../src/keymap.h"

#include <xkbcommon/xkbcommon-compose.h>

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
    return EXIT_SUCCESS;
}
