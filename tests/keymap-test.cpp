#include "../src/userlayout.h"
#include <QTemporaryDir>
#include <QtEndian>
#include "../src/keymap.h"
#include "../src/windll.h"
#include "../src/winlayout.h"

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
    {
        // Editing another level must not turn an already empty level into VoidSymbol.
        auto text = serialize(edited.get());
        // Depending on the libxkbcommon version, keysyms are serialized by name or as hex values.
        const auto key = text.indexOf("<AE02>", text.indexOf("xkb_symbols"));
        const QByteArray acute = text.indexOf("dead_acute", key) > key ? "dead_acute" : "0xfe51";
        const auto last = text.indexOf(acute, key);
        CHECK(key >= 0 && last > key);
        text.replace(last, acute.size(), "NoSymbol");
        KeyboardMap sparse;
        CHECK(sparse.loadFile(text));
        auto sparseLevels = keyLevels(sparse.base(), "AE02");
        CHECK(sparseLevels.size() == 4 && sparseLevels[3].symbols.isEmpty());
        CHECK(parseSymbols("ecaron", sparseLevels[1].symbols));
        const auto sparseEdit = sparse.compile({{"AE02", sparseLevels}});
        CHECK(sparseEdit);
        CHECK(keyLevels(sparseEdit.get(), "AE02") == sparseLevels);
    }
    {
        // Both layout DLL images are PE files of the right machine with the descriptor export.
        LayoutDlls dlls;
        QString dllError;
        CHECK(buildLayoutDlls(map.base(), nullptr, "test.dll", dlls, dllError));
        const auto machine = [](const QByteArray &image) {
            const auto pe = qFromLittleEndian<quint32>(image.constData() + 0x3C);
            return image.mid(pe, 4) == QByteArray("PE\0\0", 4) ? qFromLittleEndian<quint16>(image.constData() + pe + 4) : 0;
        };
        CHECK(machine(dlls.native) == 0x8664 && machine(dlls.wow64) == 0x014C);
        CHECK(dlls.native.contains("KbdLayerDescriptor") && dlls.wow64.contains("KbdLayerDescriptor"));
    }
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
    CHECK(map.load({"us", {}, {}}, "pc105", {}));
    const auto mod5 = xkb_mod_mask_t{1} << xkb_keymap_mod_get_index(map.base(), "Mod5");
    KeyboardMap::Changes removable;
    CHECK(map.assignCombination(removable, "AE02", mod5, {XKB_KEY_ecaron}));
    const auto withMod5 = map.compile(removable);
    CHECK(withMod5);
    CHECK(keyLevels(withMod5.get(), "AE02").size() == 3);
    QString klcError;
    const auto klcPath = directory.filePath("mod5.klc");
    CHECK(exportKlcFile(withMod5.get(), klcPath, "Test", klcError));
    QFile klc(klcPath);
    CHECK(klc.open(QIODevice::ReadOnly));
    const auto klcBytes = klc.readAll().mid(2);
    const auto klcText = QString::fromUtf16(reinterpret_cast<const char16_t *>(klcBytes.constData()),
                                            klcBytes.size() / 2);
    // Column order: SC VK Cap 0 Shift Ctrl AltGr Shift+AltGr.
    CHECK(klcText.contains("03\t2\t\t0\t0032\t0040\t-1\t011b\t"));
    CHECK(!map.removeCombination(removable, "AE02", 0));
    auto touched = removable;
    touched["AE02"].levels = keyLevels(withMod5.get(), "AE02");
    CHECK(parseSymbols("3", touched["AE02"].levels[0].symbols));
    CHECK(map.removeCombination(removable, "AE02", 2));
    CHECK(removable.isEmpty());
    CHECK(map.removeCombination(touched, "AE02", 2));
    const auto withoutMod5 = map.compile(touched);
    CHECK(withoutMod5);
    CHECK(keyLevels(withoutMod5.get(), "AE02").size() == 2);
    CHECK(keyLevels(withoutMod5.get(), "AE02")[0].symbols == QList<xkb_keysym_t>{XKB_KEY_3});

    {
        const std::unique_ptr<xkb_state, decltype(&xkb_state_unref)> held(xkb_state_new(map.base()), xkb_state_unref);
        const auto shiftKey = xkb_keymap_key_by_name(map.base(), "LFSH");
        QSet<xkb_keycode_t> down;
        CHECK(trackKey(held.get(), down, shiftKey, true));
        CHECK(!trackKey(held.get(), down, shiftKey, true));
        CHECK(trackKey(held.get(), down, shiftKey, false));
        CHECK(!xkb_state_mod_name_is_active(held.get(), "Shift", XKB_STATE_MODS_EFFECTIVE));
    }

    {
        // Caps Lock stays on after its key is released, until the next press.
        const std::unique_ptr<xkb_state, decltype(&xkb_state_unref)> caps(xkb_state_new(map.base()), xkb_state_unref);
        const auto letter = xkb_keymap_key_by_name(map.base(), "AC01");
        CHECK(!capsLockActive(caps.get()));
        toggleCapsLock(caps.get());
        CHECK(capsLockActive(caps.get()) && xkb_state_key_get_one_sym(caps.get(), letter) == XKB_KEY_A);
        toggleCapsLock(caps.get());
        CHECK(!capsLockActive(caps.get()) && xkb_state_key_get_one_sym(caps.get(), letter) == XKB_KEY_a);
    }

    const Layout source{"cz", "qwerty", {}};
    CHECK(map.load(source, "pc105", {}));
    KeyboardMap::Changes advanced;
    const auto modifierMask = [](xkb_keymap *keymap, const char *name) {
        return xkb_mod_mask_t{1} << xkb_keymap_mod_get_index(keymap, name);
    };
    const auto ctrl = modifierMask(map.base(), "Control");
    const auto shift = modifierMask(map.base(), "Shift");
    const auto combo = ctrl | shift;
    CHECK(map.assignCombination(advanced, "AC01", combo, {XKB_KEY_Greek_OMEGA}));
    CHECK(map.assignCombination(advanced, "AC01", ctrl, {XKB_KEY_Greek_alpha}));
    CHECK(map.assignModifier(advanced, "CAPS", "Control"));
    CHECK(map.assignModifier(advanced, "MENU", "AltGr"));
    const auto checkAdvanced = [&](xkb_keymap *keymap, xkb_layout_index_t group = 0) {
        const std::unique_ptr<xkb_state, decltype(&xkb_state_unref)> state(xkb_state_new(keymap), xkb_state_unref);
        const auto keyCode = [keymap](const char *name) { return xkb_keymap_key_by_name(keymap, name); };
        const auto symbol = [&] { return xkb_state_key_get_one_sym(state.get(), keyCode("AC01")); };
        xkb_state_update_mask(state.get(), 0, 0, 0, 0, 0, group);
        if (symbol() != XKB_KEY_a)
            return false;
        xkb_state_update_key(state.get(), keyCode("CAPS"), XKB_KEY_DOWN);
        if (symbol() != XKB_KEY_Greek_alpha)
            return false;
        xkb_state_update_key(state.get(), keyCode("LFSH"), XKB_KEY_DOWN);
        if (symbol() != XKB_KEY_Greek_OMEGA)
            return false;
        xkb_state_update_key(state.get(), keyCode("CAPS"), XKB_KEY_UP);
        if (symbol() != XKB_KEY_A)
            return false;
        xkb_state_update_key(state.get(), keyCode("LFSH"), XKB_KEY_UP);
        xkb_state_update_key(state.get(), keyCode("MENU"), XKB_KEY_DOWN);
        return symbol() == keyLevels(map.base(), "AC01")[2].symbols.front();
    };
    const auto advancedMap = map.compile(advanced);
    CHECK(advancedMap && checkAdvanced(advancedMap.get()));
    CHECK(imported.loadFile(serialize(advancedMap.get())));
    CHECK(checkAdvanced(imported.base()));
    Layout advancedSaved;
    CHECK(saveUserLayout(map, advanced, source, "Vlastní kombinace", "pc105", {}, advancedSaved).isEmpty());
    CHECK(imported.load(advancedSaved, "pc105", {}));
    CHECK(checkAdvanced(imported.base()));
    CHECK(imported.load({"us," + advancedSaved.name, {}, {}}, "pc105", {}));
    CHECK(checkAdvanced(imported.base(), 1));
    const std::unique_ptr<xkb_state, decltype(&xkb_state_unref)> originalGroup(
        xkb_state_new(imported.base()), xkb_state_unref);
    CHECK(originalGroup);
    const auto caps = xkb_keymap_key_by_name(imported.base(), "CAPS");
    xkb_state_update_key(originalGroup.get(), caps, XKB_KEY_DOWN);
    xkb_state_update_key(originalGroup.get(), caps, XKB_KEY_UP);
    CHECK(xkb_state_key_get_one_sym(originalGroup.get(), xkb_keymap_key_by_name(imported.base(), "AC01")) == XKB_KEY_A);

    // An exported map must survive as a standalone layout, alone and next to another one.
    CHECK(imported.loadFile(serialize(advancedMap.get())));
    Layout restored;
    QStringList systemKeys;
    CHECK(saveUserLayout(imported, {}, {}, "Obnovené", "pc105", {}, restored, &systemKeys).isEmpty());
    CHECK(systemKeys.isEmpty());
    KeyboardMap reloaded;
    CHECK(reloaded.load(restored, "pc105", {}));
    CHECK(checkAdvanced(reloaded.base()));
    CHECK(reloaded.load({"us," + restored.name, {}, {}}, "pc105", {}));
    CHECK(checkAdvanced(reloaded.base(), 1));

    // Edits made after the import are saved too.
    auto restoredLevels = keyLevels(imported.base(), "AE02");
    CHECK(parseSymbols("dead_grave", restoredLevels[3].symbols));
    CHECK(saveUserLayout(imported, {{"AE02", restoredLevels}}, {}, "Upravené", "pc105", {}, restored).isEmpty());
    CHECK(reloaded.load(restored, "pc105", {}));
    CHECK(keyLevels(reloaded.base(), "AE02") == restoredLevels);
    CHECK(checkAdvanced(reloaded.base()));

    // Media keys come from the system after the layout and are reported instead of blocking the save.
    auto mute = keyLevels(imported.base(), "MUTE");
    CHECK(parseSymbols("F20", mute[0].symbols));
    CHECK(saveUserLayout(imported, {{"MUTE", mute}}, {}, "Média", "pc105", {}, restored, &systemKeys).isEmpty());
    CHECK(systemKeys == QStringList{"MUTE"});

    // A registry without the editor's own types or rules, as after a clean installation.
    QTemporaryDir clean;
    CHECK(clean.isValid());
    qputenv("XDG_CONFIG_HOME", clean.path().toUtf8());
    CHECK(saveUserLayout(imported, {}, {}, "Obnovené", "pc105", {}, restored).isEmpty());
    CHECK(reloaded.load(restored, "pc105", {}));
    CHECK(checkAdvanced(reloaded.base()));
    return EXIT_SUCCESS;
}
