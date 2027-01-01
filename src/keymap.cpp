#include "keymap.h"
#include "language.h"

#include <QCryptographicHash>
#include <QDir>
#include <QSet>
#include <QFile>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <xkbcommon/xkbregistry.h>

#include <cstdlib>

namespace {
QByteArray inferredType(const QList<Level> &levels)
{
    const auto symbolAt = [&levels](int index) {
        return index < levels.size() && levels[index].symbols.size() == 1
            ? levels[index].symbols.front() : xkb_keysym_t(XKB_KEY_NoSymbol);
    };
    const auto isCasePair = [&symbolAt](int index) {
        return xkb_keysym_to_upper(symbolAt(index)) != symbolAt(index)
            && xkb_keysym_to_lower(symbolAt(index + 1)) != symbolAt(index + 1);
    };
    const auto first = symbolAt(0);
    const auto second = symbolAt(1);
    const bool keypad = (first >= XKB_KEY_KP_Space && first <= XKB_KEY_KP_Equal)
        || (second >= XKB_KEY_KP_Space && second <= XKB_KEY_KP_Equal);
    if (levels.size() <= 1)
        return "ONE_LEVEL";
    if (levels.size() == 2)
        return isCasePair(0) ? "ALPHABETIC" : keypad ? "KEYPAD" : "TWO_LEVEL";
    if (levels.size() <= 4) {
        if (isCasePair(0))
            return isCasePair(2) ? "FOUR_LEVEL_ALPHABETIC" : "FOUR_LEVEL_SEMIALPHABETIC";
        return keypad ? "FOUR_LEVEL_KEYPAD" : "FOUR_LEVEL";
    }
    return {};
}
}

QList<Layout> installedLayouts()
{
    const std::unique_ptr<rxkb_context, decltype(&rxkb_context_unref)> registry(
        rxkb_context_new(RXKB_CONTEXT_NO_FLAGS), rxkb_context_unref);
    QList<Layout> result;
    if (!registry || !rxkb_context_parse_default_ruleset(registry.get()))
        return result;

    for (auto *item = rxkb_layout_first(registry.get()); item; item = rxkb_layout_next(item)) {
        result.append({QString::fromUtf8(rxkb_layout_get_name(item)),
                       QString::fromUtf8(rxkb_layout_get_variant(item)),
                       QString::fromUtf8(rxkb_layout_get_description(item))});
    }
    return result;
}

QByteArray symbolName(xkb_keysym_t symbol)
{
    char name[128];
    if (xkb_keysym_get_name(symbol, name, sizeof(name)) < 0)
        return {};
    return name;
}

QString symbolLabel(xkb_keysym_t symbol)
{
    const auto character = char32_t(xkb_keysym_to_utf32(symbol));
    const auto text = QString::fromUcs4(&character, 1);
    return text.front().isPrint() && !text.front().isSpace() ? text : QString::fromLatin1(symbolName(symbol));
}

bool parseSymbols(const QString &input, QList<xkb_keysym_t> &symbols)
{
    symbols.clear();
    const auto value = input.trimmed();
    if (value.isEmpty() || value == QStringLiteral("NoSymbol"))
        return true;

    for (const auto &part : value.split(',')) {
        const auto token = part.trimmed();
        auto symbol = xkb_keysym_from_name(token.toLatin1(), XKB_KEYSYM_NO_FLAGS);
        const auto characters = token.toUcs4();
        if (symbol == XKB_KEY_NoSymbol && characters.size() == 1)
            symbol = xkb_utf32_to_keysym(characters.front());
        if (symbol == XKB_KEY_NoSymbol)
            return false;
        symbols.append(symbol);
    }
    return true;
}

QList<Level> keyLevels(xkb_keymap *map, const QByteArray &key)
{
    QList<Level> result;
    if (!map)
        return result;
    const auto code = xkb_keymap_key_by_name(map, key.constData());
    if (code == XKB_KEYCODE_INVALID)
        return result;

    const auto count = xkb_keymap_num_levels_for_key(map, code, 0);
    for (xkb_level_index_t level = 0; level < count; ++level) {
        Level row;
        QList<xkb_mod_mask_t> masks(16);
        while (xkb_keymap_key_get_mods_for_level(map, code, 0, level, masks.data(), masks.size())
               == size_t(masks.size())) {
            masks.resize(masks.size() * 2);
        }
        const auto size = xkb_keymap_key_get_mods_for_level(map, code, 0, level, masks.data(), masks.size());
        QStringList combinations;
        for (size_t i = 0; i < size; ++i) {
            QStringList modifiers;
            for (xkb_mod_index_t mod = 0; mod < xkb_keymap_num_mods(map); ++mod) {
                if (masks[i] & (xkb_mod_mask_t{1} << mod))
                    modifiers.append(QString::fromLatin1(xkb_keymap_mod_get_name(map, mod)));
            }
            combinations.append(modifiers.isEmpty() ? L("Bez modifikátoru", "No modifier") : modifiers.join('+'));
        }
        row.modifiers = combinations.isEmpty() ? L("Nedostupná úroveň", "Unavailable level") : combinations.join(" / ");
        const xkb_keysym_t *symbols = nullptr;
        const int length = xkb_keymap_key_get_syms_by_level(map, code, 0, level, &symbols);
        for (int i = 0; i < length; ++i)
            row.symbols.append(symbols[i]);
        result.append(std::move(row));
    }
    return result;
}

namespace {
QStringList serializedStatements(xkb_keymap *map, const QString &pattern)
{
    const std::unique_ptr<char, decltype(&std::free)> text(
        xkb_keymap_get_as_string(map, XKB_KEYMAP_FORMAT_TEXT_V1), std::free);
    QStringList result;
    auto matches = QRegularExpression(pattern, QRegularExpression::DotMatchesEverythingOption
                                                   | QRegularExpression::MultilineOption)
                       .globalMatch(QString::fromUtf8(text.get()));
    while (matches.hasNext())
        result.append(matches.next().captured().trimmed());
    return result;
}
}

QByteArray differingSymbols(xkb_keymap *map, xkb_keymap *reference, const QByteArray &preamble)
{
    const auto pattern = QStringLiteral(R"(^\s*(key\s+<|modifier_map\s).*?\};)");
    const auto known = serializedStatements(reference, pattern);
    QByteArray source = "default xkb_symbols \"edit\" {\n" + preamble;
    for (const auto &statement : serializedStatements(map, pattern)) {
        if (!known.contains(statement))
            source += "    " + statement.toUtf8() + "\n";
    }
    return source + "};\n";
}

QByteArray customTypes(xkb_keymap *map)
{
    QByteArray result;
    for (const auto &type : serializedStatements(map, QStringLiteral(R"(^\s*type\s+"CACHY_.*?\};)")))
        result += type.toUtf8() + "\n";
    return result;
}

KeyboardMap::KeyboardMap()
    : context_(xkb_context_new(XKB_CONTEXT_NO_ENVIRONMENT_NAMES), xkb_context_unref)
{
}

bool KeyboardMap::load(const Layout &layout, const QString &model, const QString &options)
{
    importedSource_.clear();
    context_.reset(xkb_context_new(XKB_CONTEXT_NO_ENVIRONMENT_NAMES));
    if (!context_)
        return false;
    const auto modelName = model.toUtf8();
    const auto layoutName = layout.name.toUtf8();
    const auto variant = layout.variant.toUtf8();
    const auto optionNames = options.toUtf8();
    const xkb_rule_names rules{"evdev", modelName.constData(), layoutName.constData(),
                               variant.constData(), optionNames.constData()};
    xkb_component_names components{};
    if (!xkb_components_names_from_rules(context_.get(), &rules, nullptr, &components))
        return false;

    keycodes_ = components.keycodes;
    compatibility_ = components.compatibility;
    symbols_ = components.symbols;
    types_ = components.types;
    std::free(components.keycodes);
    std::free(components.compatibility);
    std::free(components.geometry);
    std::free(components.symbols);
    std::free(components.types);

    base_ = compile({});
    return bool(base_);
}

bool KeyboardMap::loadFile(const QByteArray &text)
{
    const std::unique_ptr<xkb_context, decltype(&xkb_context_unref)> parser(
        xkb_context_new(XKB_CONTEXT_NO_DEFAULT_INCLUDES), xkb_context_unref);
    if (!parser)
        return false;
    KeymapPtr candidate(xkb_keymap_new_from_buffer(parser.get(), text.constData(), text.size(),
                                                  XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS));
    if (!candidate || xkb_keymap_num_layouts(candidate.get()) != 1)
        return false;
    const std::unique_ptr<char, decltype(&std::free)> canonical(
        xkb_keymap_get_as_string(candidate.get(), XKB_KEYMAP_FORMAT_TEXT_V1), std::free);
    if (!canonical)
        return false;
    importedSource_ = QByteArray(canonical.get());
    base_ = std::move(candidate);
    return true;
}

namespace {
const QList<QByteArray> coreModifiers{"Shift", "Lock", "Control", "Mod1", "Mod2", "Mod3", "Mod4", "Mod5"};

QByteArray modifierNames(xkb_mod_mask_t mask)
{
    QList<QByteArray> names;
    for (int i = 0; i < coreModifiers.size(); ++i) {
        if (mask & (xkb_mod_mask_t{1} << i))
            names.append(coreModifiers[i]);
    }
    return names.isEmpty() ? QByteArray("None") : names.join('+');
}

struct ModifierRole {
    xkb_keysym_t symbol;
    QByteArray modifier;
    bool lock = false;
};

const QMap<QByteArray, ModifierRole> modifierRoles{
    {"Shift", {XKB_KEY_Shift_L, "Shift"}},
    {"Control", {XKB_KEY_Control_L, "Control"}},
    {"Alt", {XKB_KEY_Alt_L, "Mod1"}},
    {"AltGr", {XKB_KEY_ISO_Level3_Shift, "Mod5"}},
    {"Super", {XKB_KEY_Super_L, "Mod4"}},
    {"Caps Lock", {XKB_KEY_Caps_Lock, "Lock", true}},
    {"Num Lock", {XKB_KEY_Num_Lock, "Mod2", true}},
};

QByteArray customType(xkb_keymap *map, const QByteArray &key, const KeyboardMap::KeyEdit &edit,
                      QByteArray &definition)
{
    const auto code = xkb_keymap_key_by_name(map, key.constData());
    const std::unique_ptr<xkb_state, decltype(&xkb_state_unref)> state(xkb_state_new(map), xkb_state_unref);
    xkb_mod_mask_t modifiers = 0;
    for (auto mask : edit.combinations.keys())
        modifiers |= mask;
    for (uint mask = 0; mask <= 0xff; ++mask) {
        xkb_state_update_mask(state.get(), mask, 0, 0, 0, 0, 0);
        modifiers |= xkb_state_key_get_consumed_mods2(state.get(), code, XKB_CONSUMED_MODE_XKB) & 0xff;
    }

    QByteArray body = " {\n    modifiers = " + modifierNames(modifiers) + ";\n";
    for (uint mask = 0; mask <= 0xff; ++mask) {
        if (mask & ~modifiers)
            continue;
        xkb_state_update_mask(state.get(), mask, 0, 0, 0, 0, 0);
        const auto custom = edit.combinations.constFind(mask);
        const auto level = custom == edit.combinations.cend()
            ? xkb_state_key_get_level(state.get(), code, 0) : uint(custom.value());
        const auto mods = modifierNames(mask);
        body += "    map[" + mods + "] = Level" + QByteArray::number(level + 1) + ";\n";
        if (custom == edit.combinations.cend()) {
            const auto preserve = mask & ~xkb_state_key_get_consumed_mods2(state.get(), code, XKB_CONSUMED_MODE_XKB);
            if (preserve)
                body += "    preserve[" + mods + "] = " + modifierNames(preserve) + ";\n";
        }
    }
    const auto type = "CACHY_" + QCryptographicHash::hash(body, QCryptographicHash::Sha256).toHex().left(24);
    definition = "type \"" + type + "\"" + body + "};\n";
    return type;
}
}

bool KeyboardMap::assignCombination(Changes &changes, const QByteArray &key, xkb_mod_mask_t mask,
                                    const QList<xkb_keysym_t> &symbols) const
{
    if (!base_ || mask == 0 || mask > 0xff)
        return false;
    auto edit = changes.value(key, keyLevels(base_.get(), key));
    if (edit.levels.isEmpty() || !edit.role.isEmpty())
        return false;
    if (!edit.combinations.contains(mask)) {
        edit.combinations.insert(mask, edit.levels.size());
        edit.levels.append(Level{});
    }
    edit.levels[edit.combinations.value(mask)].symbols = symbols;
    changes.insert(key, edit);
    return true;
}

bool KeyboardMap::removeCombination(Changes &changes, const QByteArray &key, int level) const
{
    const auto item = changes.find(key);
    if (!base_ || item == changes.end())
        return false;
    auto &edit = item.value();
    const auto mask = edit.combinations.key(level, 0);
    if (!mask)
        return false;
    edit.combinations.remove(mask);
    edit.levels.removeAt(level);
    for (auto &index : edit.combinations) {
        if (index > level)
            --index;
    }
    if (edit.combinations.isEmpty()) {
        // Without a custom type the key returns to the base levels and their modifiers.
        const auto original = keyLevels(base_.get(), key);
        if (original.size() != edit.levels.size())
            return false;
        for (int i = 0; i < original.size(); ++i)
            edit.levels[i].modifiers = original[i].modifiers;
        if (edit.levels == original)
            changes.erase(item);
    }
    return true;
}

bool isCapsLockKey(xkb_keymap *map, xkb_keycode_t code)
{
    const xkb_keysym_t *symbols = nullptr;
    return xkb_keymap_key_get_syms_by_level(map, code, 0, 0, &symbols) == 1 && symbols[0] == XKB_KEY_Caps_Lock;
}

bool capsLockActive(xkb_state *state)
{
    return xkb_state_mod_name_is_active(state, XKB_MOD_NAME_CAPS, XKB_STATE_MODS_LOCKED) > 0;
}

void toggleCapsLock(xkb_state *state)
{
    auto *map = xkb_state_get_keymap(state);
    for (auto code = xkb_keymap_min_keycode(map); code <= xkb_keymap_max_keycode(map); ++code) {
        if (isCapsLockKey(map, code)) {
            xkb_state_update_key(state, code, XKB_KEY_DOWN);
            xkb_state_update_key(state, code, XKB_KEY_UP);
            return;
        }
    }
}

bool KeyboardMap::assignModifier(Changes &changes, const QByteArray &key, const QByteArray &role) const
{
    if (!base_ || !modifierRoles.contains(role) || keyLevels(base_.get(), key).isEmpty())
        return false;
    KeyEdit edit({Level{{}, {modifierRoles.value(role).symbol}}});
    edit.role = role;
    changes.insert(key, edit);
    return true;
}

QByteArray KeyboardMap::typeDefinitions(const Changes &changes) const
{
    QSet<QByteArray> seen;
    QByteArray result;
    for (auto item = changes.cbegin(); item != changes.cend(); ++item) {
        if (item->combinations.isEmpty())
            continue;
        QByteArray definition;
        const auto type = customType(base_.get(), item.key(), item.value(), definition);
        if (!seen.contains(type)) {
            seen.insert(type);
            result += definition;
        }
    }
    return result;
}

QByteArray KeyboardMap::symbolsSource(const Changes &changes, const QByteArray &preamble) const
{
    const auto edits = symbolEdits(changes);
    return edits.isNull() ? QByteArray() : "default xkb_symbols \"edit\" {\n" + preamble + edits + "};\n";
}

QByteArray KeyboardMap::symbolEdits(const Changes &changes) const
{
    const std::unique_ptr<char, decltype(&std::free)> baseText(
        xkb_keymap_get_as_string(base_.get(), XKB_KEYMAP_FORMAT_TEXT_V1), std::free);
    if (!baseText)
        return {};
    const auto serialized = QString::fromUtf8(baseText.get());
    QByteArray source("");
    for (auto item = changes.cbegin(); item != changes.cend(); ++item) {
        source += "    override key <" + item.key() + "> { ";
        const QRegularExpression explicitType(
            QStringLiteral(R"(\bkey\s+<%1>\s*\{\s*type\b)")
                .arg(QRegularExpression::escape(QString::fromLatin1(item.key()))));
        // Pin implicit types before replacing symbols that would otherwise change type inference.
        if (!item->role.isEmpty()) {
            const auto role = modifierRoles.value(item->role);
            source += "type[Group1] = \"ONE_LEVEL\", repeat = No, symbols[Group1] = ["
                + symbolName(role.symbol) + "], actions[Group1] = ["
                + (role.lock ? "LockMods" : "SetMods") + "(modifiers=" + role.modifier + ")] };\n";
            continue;
        }
        if (!item->combinations.isEmpty()) {
            QByteArray definition;
            const auto type = customType(base_.get(), item.key(), item.value(), definition);
            source += "type[Group1] = \"" + type + "\", ";
        } else if (!serialized.contains(explicitType)) {
            const auto type = inferredType(keyLevels(base_.get(), item.key()));
            if (!type.isEmpty())
                source += "type[Group1] = \"" + type + "\", ";
        }
        source += "symbols[Group1] = [";
        QList<QByteArray> levels;
        const auto original = keyLevels(base_.get(), item.key());
        for (int i = 0; i < item->levels.size(); ++i) {
            QList<QByteArray> names;
            for (auto symbol : item->levels[i].symbols)
                names.append(symbolName(symbol));
            // NoSymbol keeps the base symbol on override, so only a level that was empty can stay NoSymbol.
            const bool wasEmpty = i >= original.size() || original[i].symbols.isEmpty();
            if (names.size() > 1)
                levels.append("{" + names.join(", ") + "}");
            else if (names.isEmpty())
                levels.append(wasEmpty ? QByteArray("NoSymbol") : QByteArray("VoidSymbol"));
            else
                levels.append(names.front());
        }
        source += levels.join(", ") + "] };\n";
    }
    return source;
}

KeymapPtr KeyboardMap::compile(const Changes &changes) const
{
    if (changes.isEmpty() && !importedSource_.isEmpty())
        return KeymapPtr(xkb_keymap_ref(base_.get()));

    QByteArray symbols = symbols_;
    QByteArray text;
    const auto definitions = typeDefinitions(changes);
    QTemporaryDir directory;
    std::unique_ptr<xkb_context, decltype(&xkb_context_unref)> isolated(nullptr, xkb_context_unref);
    auto *compiler = context_.get();

    if (!importedSource_.isEmpty()) {
        text = importedSource_;
        // The serialized keymap has one top-level symbols block with an unindented closing brace.
        const auto start = text.indexOf("\nxkb_symbols ");
        const auto end = start < 0 ? -1 : text.indexOf("\n};", start);
        const auto edits = symbolEdits(changes);
        if (end < 0 || edits.isNull())
            return {};
        text.insert(end + 1, edits);
        if (!definitions.isEmpty()) {
            const auto typesStart = text.indexOf("\nxkb_types ");
            const auto typesEnd = typesStart < 0 ? -1 : text.indexOf("\n};", typesStart);
            if (typesEnd < 0)
                return {};
            text.insert(typesEnd + 1, definitions);
        }
    } else if (!changes.isEmpty()) {
        if (!directory.isValid() || !QDir(directory.path()).mkdir("symbols"))
            return {};
        QFile overlay(directory.filePath("symbols/cachy_keyboard_editor"));
        if (!overlay.open(QIODevice::WriteOnly))
            return {};
        const auto source = symbolsSource(changes, {});
        if (source.isEmpty())
            return {};
        if (overlay.write(source) != source.size() || !overlay.flush())
            return {};
        overlay.close();

        isolated.reset(xkb_context_new(xkb_context_flags(XKB_CONTEXT_NO_DEFAULT_INCLUDES |
                                                        XKB_CONTEXT_NO_ENVIRONMENT_NAMES)));
        if (!isolated || !xkb_context_include_path_append(isolated.get(), directory.path().toUtf8())
            || !xkb_context_include_path_append_default(isolated.get()))
            return {};
        compiler = isolated.get();
        symbols += "+cachy_keyboard_editor(edit)";
    }

    if (text.isEmpty()) {
        text = "xkb_keymap {"
            "xkb_keycodes { include \"" + keycodes_ + "\" };"
            "xkb_types { include \"" + types_ + "\"\n" + definitions + " };"
            "xkb_compat { include \"" + compatibility_ + "\" };"
            "xkb_symbols { include \"" + symbols + "\" }; };";
    }
    KeymapPtr result(xkb_keymap_new_from_buffer(compiler, text.constData(), text.size(),
                                                XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS));
    if (!result)
        return {};
    for (auto item = changes.cbegin(); item != changes.cend(); ++item) {
        const auto levels = keyLevels(result.get(), item.key());
        if (levels.size() != item->levels.size())
            return {};
        for (int i = 0; i < levels.size(); ++i) {
            const auto &expected = item->levels.at(i);
            const bool blank = expected.symbols.isEmpty() && levels[i].symbols == QList<xkb_keysym_t>{XKB_KEY_VoidSymbol};
            if ((item->combinations.isEmpty() && item->role.isEmpty() && levels[i].modifiers != expected.modifiers)
                || (levels[i].symbols != expected.symbols && !blank))
                return {};
        }
    }
    return result;
}
