#include "../src/keymap.h"
#include "../src/windll.h"
#include "../src/winlayout.h"

#include <QFile>
#include <QTemporaryDir>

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
    // The Czech layout DLL ships with every Windows installation.
    QString error;
    const auto text = windowsLayoutKeymap("00000405", error);
    if (text.isEmpty())
        std::cerr << error.toStdString() << '\n';
    CHECK(!text.isEmpty());
    KeyboardMap map;
    CHECK(map.loadFile(text));
    const auto letters = keyLevels(map.base(), "AC01");
    CHECK(letters.size() >= 2);
    CHECK(letters[0].symbols == QList<xkb_keysym_t>{XKB_KEY_a});
    CHECK(letters[1].symbols == QList<xkb_keysym_t>{XKB_KEY_A});
    const auto digits = keyLevels(map.base(), "AE02");
    CHECK(digits.size() == 4);
    CHECK(digits[0].symbols == QList<xkb_keysym_t>{XKB_KEY_ecaron});
    CHECK(digits[1].symbols == QList<xkb_keysym_t>{XKB_KEY_2});
    CHECK(digits[2].symbols == QList<xkb_keysym_t>{XKB_KEY_dead_caron});
    CHECK(digits[2].modifiers.contains("Mod5"));

    // A generated layout DLL reads back with the same characters as its source keymap.
    const std::unique_ptr<xkb_compose_table, decltype(&xkb_compose_table_unref)> compose(
        xkb_compose_table_new_from_locale(map.context(), "en_US.UTF-8", XKB_COMPOSE_COMPILE_NO_FLAGS),
        xkb_compose_table_unref);
    CHECK(compose);
    for (const auto &source : {Layout{"cz", "", {}}, Layout{"de", "", {}}, Layout{"fr", "", {}}}) {
        KeyboardMap original;
        CHECK(original.load(source, "pc105", {}));
        LayoutDlls dlls;
        CHECK(buildLayoutDlls(original.base(), compose.get(), "ckbtest.dll", dlls, error));
        CHECK(dlls.native.startsWith("MZ") && dlls.wow64.startsWith("MZ"));
        QTemporaryDir directory;
        QFile file(directory.filePath("ckbtest.dll"));
        CHECK(file.open(QIODevice::WriteOnly) && file.write(dlls.native) == dlls.native.size());
        file.close();
        const auto roundTrip = layoutDllKeymap(file.fileName(), "Test", error);
        if (roundTrip.isEmpty())
            std::cerr << error.toStdString() << '\n';
        KeyboardMap loaded;
        CHECK(loaded.loadFile(roundTrip));
        const auto symbols = [](xkb_keymap *keymap, const char *key, const char *const *mods) {
            const std::unique_ptr<xkb_state, decltype(&xkb_state_unref)> state(xkb_state_new(keymap), xkb_state_unref);
            xkb_mod_mask_t mask = 0;
            for (; *mods; ++mods)
                mask |= xkb_mod_mask_t{1} << xkb_keymap_mod_get_index(keymap, *mods);
            xkb_state_update_mask(state.get(), mask, 0, 0, 0, 0, 0);
            return xkb_state_key_get_one_sym(state.get(), xkb_keymap_key_by_name(keymap, key));
        };
        const char *const none[]{nullptr}, *const shift[]{"Shift", nullptr}, *const altGr[]{"Mod5", nullptr},
            *const both[]{"Shift", "Mod5", nullptr}, *const caps[]{"Lock", nullptr};
        CHECK(symbols(loaded.base(), "AD03", caps) == XKB_KEY_E);
        for (const char *key : {"TLDE", "AE01", "AE02", "AE03", "AE04", "AE05", "AE06", "AE07", "AE08", "AE09",
                                "AE10", "AE11", "AE12", "AD01", "AD02", "AD03", "AD04", "AD05", "AD06", "AD07",
                                "AD08", "AD09", "AD10", "AD11", "AD12", "AC01", "AC02", "AC03", "AC04", "AC05",
                                "AC06", "AC07", "AC08", "AC09", "AC10", "AC11", "BKSL", "LSGT", "AB01", "AB02",
                                "AB03", "AB04", "AB05", "AB06", "AB07", "AB08", "AB09", "AB10", "SPCE"}) {
            for (const auto *mods : {none, shift, altGr, both}) {
                auto expected = symbols(original.base(), key, mods);
                // Only characters of the Basic Multilingual Plane and dead keys exist in a layout DLL.
                const auto utf32 = xkb_keysym_to_utf32(expected);
                if ((utf32 < 0x20 || utf32 > 0xFFFF) && !(expected >= XKB_KEY_dead_grave && expected <= XKB_KEY_dead_ogonek))
                    expected = XKB_KEY_NoSymbol;
                auto actual = symbols(loaded.base(), key, mods);
                // One character can have several keysym names, e.g. minutes and U2032.
                if (xkb_keysym_to_utf32(actual) && xkb_keysym_to_utf32(actual) == xkb_keysym_to_utf32(expected))
                    actual = expected;
                // XKB falls back to the lower levels when a key read back from a DLL has no AltGr levels.
                if (expected == XKB_KEY_NoSymbol && (mods == altGr || mods == both)
                    && actual == symbols(loaded.base(), key, mods == altGr ? none : shift))
                    actual = expected;
                if (actual != expected)
                    std::cerr << source.name.toStdString() << ' ' << key << ' ' << (mods[0] ? mods[0] : "-")
                              << ' ' << symbolName(expected).constData() << " != " << symbolName(actual).constData() << '\n';
                CHECK(actual == expected);
            }
        }
    }

    int active = -1;
    for (const auto &layout : windowsLayouts(active)) {
        if (!layout.exact) {
            const auto custom = windowsLayoutKeymap(layout.klid, error);
            if (custom.isEmpty())
                std::cerr << error.toStdString() << '\n';
            CHECK(!custom.isEmpty() && KeyboardMap().loadFile(custom));
        }
    }
    return EXIT_SUCCESS;
}
