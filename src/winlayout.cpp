#include "winlayout.h"
#include "language.h"

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QHash>
#include <QSet>
#include <QSettings>
#include <QTextStream>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QRegularExpression>
#include <QtEndian>
#include <QFileInfo>
#include <QTemporaryDir>

#include <cstring>
#include <future>
#endif

xkb_keycode_t windowsScanCodeToXkb(quint32 scanCode, bool extended)
{
    if (!scanCode)
        return 0;
    const quint32 sc = scanCode & 0xFF;
    if (extended) {
        switch (sc) {
        case 0x1C: return 104; // KP_Enter
        case 0x1D: return 105; // Control_R
        case 0x35: return 106; // KP_Divide
        case 0x37: return 107; // Print
        case 0x38: return 108; // Alt_R / ISO_Level3_Shift
        case 0x47: return 110; // Home
        case 0x48: return 111; // Up
        case 0x49: return 112; // Prior
        case 0x4B: return 113; // Left
        case 0x4D: return 114; // Right
        case 0x4F: return 115; // End
        case 0x50: return 116; // Down
        case 0x51: return 117; // Next
        case 0x52: return 118; // Insert
        case 0x53: return 119; // Delete
        case 0x5B: return 133; // Super_L
        case 0x5C: return 134; // Super_R
        case 0x5D: return 135; // Menu
        default: return 0;
        }
    }
    if (sc == 0x56)
        return 94; // LSGT
    return sc + 8;
}

bool trackKey(xkb_state *state, QSet<xkb_keycode_t> &down, xkb_keycode_t code, bool pressed)
{
    if (pressed ? down.contains(code) : !down.contains(code))
        return false;
    if (pressed)
        down.insert(code);
    else
        down.remove(code);
    xkb_state_update_key(state, code, pressed ? XKB_KEY_DOWN : XKB_KEY_UP);
    return true;
}

namespace {
struct KlcKeyMapping {
    const char *xkbName;
    const char *scanHex;
    const char *vkName;
};

constexpr KlcKeyMapping klcMappings[] = {
    {"TLDE", "29", "OEM_3"},     {"AE01", "02", "1"},         {"AE02", "03", "2"},
    {"AE03", "04", "3"},         {"AE04", "05", "4"},         {"AE05", "06", "5"},
    {"AE06", "07", "6"},         {"AE07", "08", "7"},         {"AE08", "09", "8"},
    {"AE09", "0a", "9"},         {"AE10", "0b", "0"},         {"AE11", "0c", "OEM_MINUS"},
    {"AE12", "0d", "OEM_PLUS"},  {"AD01", "10", "Q"},         {"AD02", "11", "W"},
    {"AD03", "12", "E"},         {"AD04", "13", "R"},         {"AD05", "14", "T"},
    {"AD06", "15", "Y"},         {"AD07", "16", "U"},         {"AD08", "17", "I"},
    {"AD09", "18", "O"},         {"AD10", "19", "P"},         {"AD11", "1a", "OEM_4"},
    {"AD12", "1b", "OEM_6"},     {"AC01", "1e", "A"},         {"AC02", "1f", "S"},
    {"AC03", "20", "D"},         {"AC04", "21", "F"},         {"AC05", "22", "G"},
    {"AC06", "23", "H"},         {"AC07", "24", "J"},         {"AC08", "25", "K"},
    {"AC09", "26", "L"},         {"AC10", "27", "OEM_1"},     {"AC11", "28", "OEM_7"},
    {"BKSL", "2b", "OEM_5"},     {"LSGT", "56", "OEM_102"},   {"AB01", "2c", "Z"},
    {"AB02", "2d", "X"},         {"AB03", "2e", "C"},         {"AB04", "2f", "V"},
    {"AB05", "30", "B"},         {"AB06", "31", "N"},         {"AB07", "32", "M"},
    {"AB08", "33", "OEM_COMMA"}, {"AB09", "34", "OEM_PERIOD"},{"AB10", "35", "OEM_2"},
    {"SPCE", "39", "SPACE"},
};

xkb_mod_mask_t modMask(xkb_keymap *map, const char *name)
{
    const auto index = xkb_keymap_mod_get_index(map, name);
    return index == XKB_MOD_INVALID ? 0 : xkb_mod_mask_t{1} << index;
}

// The character the key types with the given modifiers held, as a KLC cell.
QString klcCell(xkb_state *state, xkb_keycode_t keycode, xkb_mod_mask_t mods)
{
    xkb_state_update_mask(state, mods, 0, 0, 0, 0, 0);
    const xkb_keysym_t *syms = nullptr;
    if (xkb_state_key_get_syms(state, keycode, &syms) != 1)
        return QStringLiteral("-1");
    const auto utf32 = xkb_keysym_to_utf32(syms[0]);
    if (utf32 >= 0x20 && utf32 <= 0xFFFF && utf32 != 0x7F)
        return QStringLiteral("%1").arg(utf32, 4, 16, QLatin1Char('0'));
    return QStringLiteral("-1");
}
} // namespace

bool exportKlcFile(xkb_keymap *map, const QString &path, const QString &layoutName, QString &error)
{
    if (!map) {
        error = L("Není načtena žádná mapa klávesnice.", "No keymap is loaded.");
        return false;
    }

    QString out;
    QTextStream s(&out);
    const auto safeName = layoutName.simplified().left(32);
    s << "KBD\tIahoKbd\t\"" << safeName << "\"\r\n\r\n"
      << "COPYRIGHT\t\"Iaho Keyboard Tool\"\r\n"
      << "COMPANY\t\"Iaho Keyboard Tool\"\r\n"
      << "LOCALENAME\t\"en-US\"\r\n"
      << "LOCALEID\t\"00000409\"\r\n"
      << "VERSION\t1.0\r\n\r\n"
      << "SHIFTSTATE\r\n\r\n"
      << "0\t//Column 4\r\n"
      << "1\t//Column 5 : Shft\r\n"
      << "2\t//Column 6 :       Ctrl\r\n"
      << "6\t//Column 7 :       Ctrl Alt\r\n"
      << "7\t//Column 8 : Shft  Ctrl Alt\r\n\r\n"
      << "LAYOUT\t\t;an extra '@' at the end is a dead key\r\n\r\n"
      << "//SC\tVK_\t\tCap\t0\t1\t2\t6\t7\r\n"
      << "//--\t----\t\t----\t----\t----\t----\t----\t----\r\n\r\n";

    // Windows AltGr (Ctrl+Alt) corresponds to the XKB level-three modifier, Mod5.
    const auto shift = modMask(map, "Shift");
    const auto lock = modMask(map, "Lock");
    const auto altGr = modMask(map, "Mod5");
    const std::unique_ptr<xkb_state, decltype(&xkb_state_unref)> state(xkb_state_new(map), xkb_state_unref);
    if (!state) {
        error = L("Nepodařilo se vytvořit stav XKB.",
            "The XKB state could not be created.");
        return false;
    }
    for (const auto &entry : klcMappings) {
        const auto code = xkb_keymap_key_by_name(map, entry.xkbName);
        if (code == XKB_KEYCODE_INVALID)
            continue;
        const auto c0 = klcCell(state.get(), code, 0);
        const auto c1 = klcCell(state.get(), code, shift);
        const auto c6 = klcCell(state.get(), code, altGr);
        const auto c7 = klcCell(state.get(), code, shift | altGr);
        const int cap = (c0 != c1 && klcCell(state.get(), code, lock) == c1) ? 1 : 0;
        s << entry.scanHex << "\t" << entry.vkName << "\t\t" << cap << "\t"
          << c0 << "\t" << c1 << "\t-1\t" << c6 << "\t" << c7 << "\r\n";
    }
    s << "\r\nKEYNAME\r\n\r\n"
      << "01\tEsc\r\n0e\tBackspace\r\n0f\tTab\r\n1c\tEnter\r\n1d\tCtrl\r\n"
      << "2a\tShift\r\n36\t\"Right Shift\"\r\n37\t\"Num *\"\r\n38\tAlt\r\n"
      << "39\tSpace\r\n3a\t\"Caps Lock\"\r\n\r\n"
      << "ENDKBD\r\n";

    // MSKLC expects UTF-16LE with BOM.
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        error = file.errorString();
        return false;
    }
    const QByteArray bom("\xFF\xFE", 2);
    const QByteArray utf16(reinterpret_cast<const char *>(out.utf16()), out.size() * 2);
    if (file.write(bom) != bom.size() || file.write(utf16) != utf16.size() || !file.commit()) {
        error = file.errorString();
        return false;
    }
    return true;
}

#ifdef Q_OS_WIN
namespace {
// Registry value that marks layouts installed by this program. It keeps the name used before the rename.
const QString cachyMarker = QStringLiteral("Cachy Keyboard");
const QString layoutsKey = QStringLiteral("HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet\\Control\\Keyboard Layouts");

QString layoutId(HKL layout, const QSettings &registry)
{
    const auto device = quint16((reinterpret_cast<quintptr>(layout) >> 16) & 0xFFFF);
    if ((device & 0xF000) != 0xF000)
        return QStringLiteral("%1").arg(device, 8, 16, QLatin1Char('0')).toUpper();
    // Variant layouts are identified by the "Layout Id" value of their registry key.
    const auto id = QStringLiteral("%1").arg(device & 0x0FFF, 4, 16, QLatin1Char('0'));
    for (const auto &klid : registry.childGroups()) {
        if (registry.value(klid + "/Layout Id").toString().compare(id, Qt::CaseInsensitive) == 0)
            return klid.toUpper();
    }
    return {};
}

// Windows layout identifiers (KLID) with an XKB counterpart.
const QMap<QString, std::pair<const char *, const char *>> &knownLayouts()
{
    static const QMap<QString, std::pair<const char *, const char *>> known{
        {"00000405", {"cz", ""}},    {"00010405", {"cz", "qwerty"}}, {"0000041B", {"sk", ""}},
        {"0001041B", {"sk", "qwerty"}}, {"00000409", {"us", ""}},  {"00020409", {"us", "intl"}},
        {"00010409", {"us", "dvorak"}}, {"00000809", {"gb", ""}},  {"00000407", {"de", ""}},
        {"00000807", {"ch", ""}},    {"0000100C", {"ch", "fr"}},   {"0000040C", {"fr", ""}},
        {"0000080C", {"be", ""}},    {"00000415", {"pl", ""}},     {"0000040E", {"hu", ""}},
        {"00000410", {"it", ""}},    {"0000040A", {"es", ""}},     {"0000080A", {"latam", ""}},
        {"00000816", {"pt", ""}},    {"00000416", {"br", ""}},     {"00000419", {"ru", ""}},
        {"00000422", {"ua", ""}},    {"00000413", {"nl", ""}},     {"00000406", {"dk", ""}},
        {"00000414", {"no", ""}},    {"0000041D", {"se", ""}},     {"0000040B", {"fi", ""}},
        {"0000041F", {"tr", ""}},    {"00000408", {"gr", ""}},     {"00000425", {"ee", ""}},
        {"00000426", {"lv", ""}},    {"00000427", {"lt", ""}},     {"00000424", {"si", ""}},
        {"0000041A", {"hr", ""}},    {"00000402", {"bg", ""}},     {"00000418", {"ro", ""}},
        {"00010418", {"ro", "std"}}, {"00000411", {"jp", ""}},     {"00001009", {"ca", ""}},
    };
    return known;
}
} // namespace

quint16 windowsLanguage(const QString &xkbName)
{
    const auto &known = knownLayouts();
    for (auto it = known.cbegin(); it != known.cend(); ++it) {
        if (xkbName == QLatin1String(it->first))
            return quint16(it.key().right(4).toUShort(nullptr, 16));
    }
    return quint16(reinterpret_cast<quintptr>(GetKeyboardLayout(0)) & 0xFFFF);
}

QList<WindowsLayout> windowsLayouts(int &activeIndex)
{
    const auto &known = knownLayouts();
    const QSettings registry(layoutsKey, QSettings::NativeFormat);
    activeIndex = -1;
    QList<HKL> handles(GetKeyboardLayoutList(0, nullptr));
    handles.resize(GetKeyboardLayoutList(int(handles.size()), handles.data()));
    const auto active = layoutId(GetKeyboardLayout(0), registry);
    QList<WindowsLayout> result;
    for (const auto handle : handles) {
        const auto klid = layoutId(handle, registry);
        auto xkb = known.constFind(klid);
        const bool exact = xkb != known.cend();
        if (!exact)
            xkb = known.constFind("0000" + klid.right(4));
        if (klid.isEmpty() || xkb == known.cend())
            continue;
        if (klid == active && activeIndex < 0)
            activeIndex = int(result.size());
        result.append({{QString::fromLatin1(xkb->first), QString::fromLatin1(xkb->second), {}},
                       registry.value(klid + "/Layout Text").toString(), klid, exact,
                       registry.contains(klid + "/" + cachyMarker)});
    }
    return result;
}

namespace {
// Layout DLL tables as declared in kbd.h of the Windows Driver Kit.
struct KbdModifiers {
    void *vkToBit;
    WORD maxModBits;
    BYTE modNumber[1];
};

struct KbdVkToWcharTable {
    const BYTE *rows;
    BYTE modifications;
    BYTE rowSize;
};

struct KbdTables {
    const KbdModifiers *charModifiers;
    const KbdVkToWcharTable *vkToWcharTable;
    void *deadKey;
    void *keyNames;
    void *keyNamesExt;
    void *keyNamesDead;
    const USHORT *vscToVk;
    BYTE maxVscToVk;
    void *vscToVkE0;
    void *vscToVkE1;
    DWORD localeFlags;
};

constexpr WCHAR wchNone = 0xF000;
constexpr WCHAR wchDead = 0xF001;
constexpr BYTE capsLock = 0x01;
constexpr BYTE capsLockAltGr = 0x04;
constexpr DWORD altGrFlag = 0x0001;

xkb_keysym_t deadKeysym(WCHAR ch)
{
    static const QHash<WCHAR, xkb_keysym_t> dead{
        {0x60, XKB_KEY_dead_grave}, {0xB4, XKB_KEY_dead_acute}, {0x27, XKB_KEY_dead_acute},
        {0x5E, XKB_KEY_dead_circumflex}, {0x2C6, XKB_KEY_dead_circumflex}, {0x7E, XKB_KEY_dead_tilde},
        {0x2DC, XKB_KEY_dead_tilde}, {0xA8, XKB_KEY_dead_diaeresis}, {0x22, XKB_KEY_dead_diaeresis},
        {0x2C7, XKB_KEY_dead_caron}, {0xB0, XKB_KEY_dead_abovering}, {0x2DA, XKB_KEY_dead_abovering},
        {0xB8, XKB_KEY_dead_cedilla}, {0x2DB, XKB_KEY_dead_ogonek}, {0x2D8, XKB_KEY_dead_breve},
        {0x2DD, XKB_KEY_dead_doubleacute}, {0x2D9, XKB_KEY_dead_abovedot}, {0xAF, XKB_KEY_dead_macron},
    };
    return dead.value(ch, xkb_utf32_to_keysym(ch));
}

struct DllKey {
    xkb_keysym_t symbols[4]{};
    BYTE attributes = 0;
};

// Characters per virtual key for no modifier, Shift, AltGr and Shift+AltGr.
QHash<BYTE, DllKey> dllKeys(const KbdTables *tables)
{
    QHash<BYTE, DllKey> keys;
    const auto *modifiers = tables->charModifiers;
    const BYTE states[4]{0, 1, 6, 7}; // KBDSHIFT = 1, KBDCTRL | KBDALT = 6
    for (auto *table = tables->vkToWcharTable; table && table->rows; ++table) {
        for (const BYTE *row = table->rows; row[0]; row += table->rowSize) {
            if (row[0] == 0xFF)
                continue;
            const auto *next = row + table->rowSize;
            const auto character = [&](const BYTE *from, int column) {
                WCHAR ch;
                std::memcpy(&ch, from + 2 + 2 * column, sizeof(ch));
                return ch;
            };
            DllKey key;
            key.attributes = row[1];
            bool any = false;
            for (int i = 0; i < 4; ++i) {
                if (states[i] > modifiers->maxModBits)
                    continue;
                const int column = modifiers->modNumber[states[i]];
                if (column >= table->modifications)
                    continue;
                const auto ch = character(row, column);
                xkb_keysym_t symbol = XKB_KEY_NoSymbol;
                if (ch == wchDead && next[0] == 0xFF)
                    symbol = deadKeysym(character(next, column));
                else if (ch >= 0x20 && ch != 0x7F && ch < wchNone)
                    symbol = xkb_utf32_to_keysym(ch);
                key.symbols[i] = symbol;
                any = any || symbol != XKB_KEY_NoSymbol;
            }
            if (any && !keys.contains(row[0]))
                keys.insert(row[0], key);
        }
    }
    return keys;
}

QByteArray keyStatement(const QByteArray &name, const DllKey &key)
{
    const bool four = key.symbols[2] != XKB_KEY_NoSymbol || key.symbols[3] != XKB_KEY_NoSymbol;
    const int count = four ? 4 : key.symbols[1] != XKB_KEY_NoSymbol ? 2 : 1;
    QByteArray type;
    if (four)
        type = !(key.attributes & capsLock) ? "FOUR_LEVEL"
            : (key.attributes & capsLockAltGr) ? "FOUR_LEVEL_ALPHABETIC" : "FOUR_LEVEL_SEMIALPHABETIC";
    else
        type = count == 1 ? "ONE_LEVEL" : (key.attributes & capsLock) ? "ALPHABETIC" : "TWO_LEVEL";
    QList<QByteArray> names;
    for (int i = 0; i < count; ++i)
        names.append(key.symbols[i] == XKB_KEY_NoSymbol ? QByteArray("NoSymbol") : symbolName(key.symbols[i]));
    // replace drops base levels that the DLL leaves empty, which override would keep.
    return "    replace key <" + name + "> { type[Group1] = \"" + type + "\", symbols[Group1] = ["
        + names.join(", ") + "] };\n";
}
} // namespace

QByteArray windowsLayoutKeymap(const QString &klid, QString &error)
{
    const QSettings registry(QStringLiteral("HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet\\Control\\Keyboard Layouts\\") + klid,
                             QSettings::NativeFormat);
    const auto file = registry.value("Layout File").toString();
    if (file.isEmpty() || file.contains('/') || file.contains('\\')) {
        error = L("Rozložení %1 nemá v registru platný soubor DLL.",
            "The layout %1 has no valid DLL file in the registry.").arg(klid);
        return {};
    }
    return layoutDllKeymap(file, registry.value("Layout Text").toString(), error);
}

QByteArray layoutDllKeymap(const QString &file, QString name, QString &error)
{
    // A bare file name is looked up in System32 only; a path loads that file.
    const auto flags = file.contains('/') || file.contains('\\') ? 0 : LOAD_LIBRARY_SEARCH_SYSTEM32;
    const auto native = QDir::toNativeSeparators(file);
    const auto library = LoadLibraryExW(reinterpret_cast<LPCWSTR>(native.utf16()), nullptr, flags);
    if (!library) {
        error = L("Soubor %1 nelze načíst.", "The file %1 cannot be read.").arg(file);
        return {};
    }
    using Descriptor = const KbdTables *(*)();
    const auto descriptor = reinterpret_cast<Descriptor>(GetProcAddress(library, "KbdLayerDescriptor"));
    const auto *tables = descriptor ? descriptor() : nullptr;
    if (!tables || !tables->charModifiers || !tables->vkToWcharTable || !tables->vscToVk) {
        FreeLibrary(library);
        error = L("Soubor %1 není rozložení klávesnice Windows.",
            "The file %1 is not a Windows keyboard layout.").arg(file);
        return {};
    }
    const auto keys = dllKeys(tables);
    bool altGr = (tables->localeFlags & altGrFlag) != 0;
    QList<std::pair<xkb_keycode_t, DllKey>> placed;
    for (BYTE scan = 1; scan < tables->maxVscToVk && scan < 0x80; ++scan) {
        // The numeric keypad keeps its XKB keypad symbols.
        if (scan == 0x37 || (scan >= 0x47 && scan <= 0x53))
            continue;
        const auto key = keys.constFind(BYTE(tables->vscToVk[scan] & 0xFF));
        if (key == keys.cend())
            continue;
        placed.append({windowsScanCodeToXkb(scan, false), *key});
        altGr = altGr || key->symbols[2] != XKB_KEY_NoSymbol || key->symbols[3] != XKB_KEY_NoSymbol;
    }
    FreeLibrary(library);

    const std::unique_ptr<xkb_context, decltype(&xkb_context_unref)> context(
        xkb_context_new(XKB_CONTEXT_NO_ENVIRONMENT_NAMES), xkb_context_unref);
    if (!context) {
        error = L("Nepodařilo se vytvořit kontext XKB.",
            "The XKB context could not be created.");
        return {};
    }
    const QByteArray symbols = altGr ? "pc+us+inet(evdev)+level3(ralt_switch)" : "pc+us+inet(evdev)";
    const auto keymapText = [&](const QByteArray &body) {
        return "xkb_keymap {\n"
               "xkb_keycodes { include \"evdev+aliases(qwerty)\" };\n"
               "xkb_types { include \"complete\" };\n"
               "xkb_compat { include \"complete\" };\n"
               "xkb_symbols { include \"" + symbols + "\"\n" + body + "};\n};\n";
    };
    const auto compileText = [&](const QByteArray &text) {
        return KeymapPtr(xkb_keymap_new_from_buffer(context.get(), text.constData(), text.size(),
                                                    XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS));
    };
    const auto reference = compileText(keymapText({}));
    if (!reference) {
        error = L("Základní mapu XKB nelze sestavit.",
            "The base XKB keymap cannot be compiled.");
        return {};
    }
    name.remove('"').remove('\\');
    QByteArray body = "    name[Group1] = \"" + name.toUtf8() + "\";\n";
    for (const auto &[code, key] : placed) {
        if (const char *keyName = xkb_keymap_key_get_name(reference.get(), code))
            body += keyStatement(keyName, key);
    }
    const auto keymap = compileText(keymapText(body));
    if (!keymap) {
        error = L("Z rozložení %1 se nepodařilo sestavit mapu XKB.",
            "No XKB keymap could be built from the layout %1.").arg(file);
        return {};
    }
    const std::unique_ptr<char, decltype(&std::free)> text(
        xkb_keymap_get_as_string(keymap.get(), XKB_KEYMAP_FORMAT_TEXT_V1), std::free);
    return text ? QByteArray(text.get()) : QByteArray();
}

namespace {
struct HookContext {
    xkb_keymap *map = nullptr;
    xkb_state *state = nullptr;
    xkb_compose_state *compose = nullptr;
    QSet<xkb_keycode_t> suppressedKeys;
    QSet<xkb_keycode_t> down;
    QHash<xkb_keycode_t, DWORD> virtualKeys;
};

HookContext g_hook;

void sendUnicodeChar(char32_t codepoint)
{
    INPUT inputs[4]{};
    int count = 0;
    const auto pushUtf16 = [&](wchar_t ch) {
        inputs[count].type = INPUT_KEYBOARD;
        inputs[count].ki.wScan = ch;
        inputs[count].ki.dwFlags = KEYEVENTF_UNICODE;
        ++count;

        inputs[count].type = INPUT_KEYBOARD;
        inputs[count].ki.wScan = ch;
        inputs[count].ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
        ++count;
    };

    if (codepoint <= 0xFFFF) {
        pushUtf16(static_cast<wchar_t>(codepoint));
    } else {
        const char32_t v = codepoint - 0x10000;
        pushUtf16(static_cast<wchar_t>(0xD800 + (v >> 10)));
        pushUtf16(static_cast<wchar_t>(0xDC00 + (v & 0x3FF)));
    }
    if (count > 0)
        SendInput(count, inputs, sizeof(INPUT));
}

void sendUtf8Text(const QByteArray &utf8)
{
    const auto ucs4 = QString::fromUtf8(utf8).toUcs4();
    for (char32_t ch : ucs4)
        sendUnicodeChar(ch);
}

// Releases keys that Windows already reports up, e.g. after a release the hook did not see.
void releaseStaleKeys()
{
    for (auto it = g_hook.down.begin(); it != g_hook.down.end();) {
        const auto code = *it;
        if (!g_hook.suppressedKeys.contains(code) && !(GetAsyncKeyState(int(g_hook.virtualKeys.value(code))) & 0x8000)) {
            xkb_state_update_key(g_hook.state, code, XKB_KEY_UP);
            it = g_hook.down.erase(it);
        } else {
            ++it;
        }
    }
}

LRESULT CALLBACK lowLevelKeyboardProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode != HC_ACTION || !g_hook.state)
        return CallNextHookEx(nullptr, nCode, wParam, lParam);

    const auto *kb = reinterpret_cast<const KBDLLHOOKSTRUCT *>(lParam);
    if (kb->flags & LLKHF_INJECTED)
        return CallNextHookEx(nullptr, nCode, wParam, lParam);

    const bool isDown = (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN);
    const bool isUp = (wParam == WM_KEYUP || wParam == WM_SYSKEYUP);
    if (!isDown && !isUp)
        return CallNextHookEx(nullptr, nCode, wParam, lParam);

    // Windows sends a fake left Ctrl ahead of AltGr. The XKB map decides what right Alt does.
    if (kb->vkCode == VK_LCONTROL && (kb->scanCode & 0x200))
        return 1;

    const bool extended = (kb->flags & LLKHF_EXTENDED) != 0;
    const xkb_keycode_t code = windowsScanCodeToXkb(kb->scanCode, extended);
    if (!code || !xkb_keymap_key_get_name(g_hook.map, code))
        return CallNextHookEx(nullptr, nCode, wParam, lParam);

    if (isUp) {
        trackKey(g_hook.state, g_hook.down, code, false);
        if (g_hook.suppressedKeys.remove(code))
            return 1;
        return CallNextHookEx(nullptr, nCode, wParam, lParam);
    }

    releaseStaleKeys();
    // Let Windows handle system shortcuts when Ctrl, left Alt or Win is held.
    const bool ctrlHeld = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool laltHeld = (GetAsyncKeyState(VK_LMENU) & 0x8000) != 0;
    const bool winHeld = ((GetAsyncKeyState(VK_LWIN) | GetAsyncKeyState(VK_RWIN)) & 0x8000) != 0;

    const xkb_keysym_t sym = xkb_state_key_get_one_sym(g_hook.state, code);
    g_hook.virtualKeys.insert(code, kb->vkCode);
    trackKey(g_hook.state, g_hook.down, code, true);

    // Level shifts exist only in XKB; Windows would read them as Alt or Ctrl+Alt.
    if (sym == XKB_KEY_ISO_Level3_Shift || sym == XKB_KEY_ISO_Level3_Latch || sym == XKB_KEY_ISO_Level3_Lock
        || sym == XKB_KEY_ISO_Level5_Shift || sym == XKB_KEY_ISO_Level5_Latch || sym == XKB_KEY_ISO_Level5_Lock
        || sym == XKB_KEY_Mode_switch) {
        g_hook.suppressedKeys.insert(code);
        return 1;
    }

    if (ctrlHeld || laltHeld || winHeld)
        return CallNextHookEx(nullptr, nCode, wParam, lParam);

    // Do not swallow the other modifier keys.
    if (sym == XKB_KEY_NoSymbol
        || (sym >= XKB_KEY_Shift_L && sym <= XKB_KEY_Hyper_R)
        || sym == XKB_KEY_Num_Lock) {
        return CallNextHookEx(nullptr, nCode, wParam, lParam);
    }

    if (g_hook.compose && xkb_compose_state_feed(g_hook.compose, sym) == XKB_COMPOSE_FEED_ACCEPTED) {
        switch (xkb_compose_state_get_status(g_hook.compose)) {
        case XKB_COMPOSE_COMPOSING:
            g_hook.suppressedKeys.insert(code);
            return 1;
        case XKB_COMPOSE_COMPOSED: {
            QByteArray result(xkb_compose_state_get_utf8(g_hook.compose, nullptr, 0) + 1, '\0');
            xkb_compose_state_get_utf8(g_hook.compose, result.data(), result.size());
            xkb_compose_state_reset(g_hook.compose);
            sendUtf8Text(result);
            g_hook.suppressedKeys.insert(code);
            return 1;
        }
        case XKB_COMPOSE_CANCELLED:
            xkb_compose_state_reset(g_hook.compose);
            break;
        case XKB_COMPOSE_NOTHING:
            break;
        }
    }

    const char32_t utf32 = xkb_keysym_to_utf32(sym);
    if (utf32 >= 0x20 && utf32 != 0x7F) {
        sendUnicodeChar(utf32);
        g_hook.suppressedKeys.insert(code);
        return 1;
    }

    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

void releaseHookState()
{
    g_hook.suppressedKeys.clear();
    g_hook.down.clear();
    g_hook.virtualKeys.clear();
    if (g_hook.compose) {
        xkb_compose_state_unref(g_hook.compose);
        g_hook.compose = nullptr;
    }
    if (g_hook.state) {
        xkb_state_unref(g_hook.state);
        g_hook.state = nullptr;
    }
    if (g_hook.map) {
        xkb_keymap_unref(g_hook.map);
        g_hook.map = nullptr;
    }
}
} // namespace

WindowsHookController::~WindowsHookController()
{
    stop();
}

bool WindowsHookController::start(xkb_keymap *map, xkb_compose_table *composeTable, QString &error)
{
    stop();
    if (!map) {
        error = L("Není načtena žádná mapa klávesnice.", "No keymap is loaded.");
        return false;
    }
    g_hook.map = xkb_keymap_ref(map);
    g_hook.state = xkb_state_new(g_hook.map);
    if (!g_hook.state) {
        releaseHookState();
        error = L("Nepodařilo se vytvořit stav XKB.",
            "The XKB state could not be created.");
        return false;
    }
    if (composeTable)
        g_hook.compose = xkb_compose_state_new(composeTable, XKB_COMPOSE_STATE_NO_FLAGS);

    // The hook runs on its own thread so that a busy window cannot delay keys past the hook timeout.
    std::promise<DWORD> ready;
    auto started = ready.get_future();
    thread_ = std::thread([&ready] {
        MSG msg;
        PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);
        const auto hook = SetWindowsHookExW(WH_KEYBOARD_LL, lowLevelKeyboardProc, GetModuleHandleW(nullptr), 0);
        ready.set_value(hook ? GetCurrentThreadId() : 0);
        if (!hook)
            return;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        }
        UnhookWindowsHookEx(hook);
    });
    threadId_ = started.get();
    if (!threadId_) {
        thread_.join();
        releaseHookState();
        error = L("Nepodařilo se zaregistrovat globální háček klávesnice ve Windows.",
            "The global keyboard hook could not be registered in Windows.");
        return false;
    }
    return true;
}

void WindowsHookController::stop()
{
    if (thread_.joinable()) {
        PostThreadMessageW(threadId_, WM_QUIT, 0, 0);
        thread_.join();
        threadId_ = 0;
    }
    releaseHookState();
}

bool WindowsHookController::isActive() const
{
    return thread_.joinable();
}

namespace {
using InstallLayoutOrTipFunction = BOOL(WINAPI *)(LPCWSTR, DWORD);
constexpr DWORD ilotUninstall = 0x00000001;

QString systemDirectory(bool wow64)
{
    wchar_t path[MAX_PATH];
    const auto length = wow64 ? GetSystemWow64DirectoryW(path, MAX_PATH) : GetSystemDirectoryW(path, MAX_PATH);
    return length && length < MAX_PATH ? QString::fromWCharArray(path, int(length)) : QString();
}

// Deletes a file now or, when Windows still has it loaded, at the next restart.
bool removeFile(const QString &path)
{
    const auto native = QDir::toNativeSeparators(path);
    const auto *name = reinterpret_cast<LPCWSTR>(native.utf16());
    return DeleteFileW(name) || GetLastError() == ERROR_FILE_NOT_FOUND
        || MoveFileExW(name, nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
}

bool writeFile(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.flush();
}

// Changes the user's input list through input.dll, as the Settings app does.
bool installLayoutOrTip(const QString &klid, DWORD flags)
{
    const auto library = LoadLibraryExW(L"input.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!library)
        return false;
    const auto function = reinterpret_cast<InstallLayoutOrTipFunction>(GetProcAddress(library, "InstallLayoutOrTip"));
    const auto profile = klid.right(4) + ':' + klid;
    const bool done = function && function(reinterpret_cast<LPCWSTR>(profile.utf16()), flags);
    FreeLibrary(library);
    return done;
}

HKL loadedLayout(const QString &klid)
{
    const QSettings registry(layoutsKey, QSettings::NativeFormat);
    QList<HKL> handles(GetKeyboardLayoutList(0, nullptr));
    handles.resize(GetKeyboardLayoutList(int(handles.size()), handles.data()));
    for (const auto handle : handles) {
        if (layoutId(handle, registry).compare(klid, Qt::CaseInsensitive) == 0)
            return handle;
    }
    return nullptr;
}

enum AdminResult : DWORD {
    AdminOk = 0,
    AdminBadRequest = 2,
    AdminForeignLayout = 3,
    AdminBadFiles = 4,
    AdminWriteFailed = 5,
    AdminRegistryFailed = 6,
    AdminNoLayoutId = 7,
};

QString adminError(DWORD code)
{
    switch (code) {
    case AdminForeignLayout: return L("Rozložení nenainstaloval Iaho Keyboard Tool.",
        "The layout was not installed by Iaho Keyboard Tool.");
    case AdminBadFiles: return L("Soubory rozložení se mezitím změnily nebo je nelze přečíst.",
        "The layout files changed in the meantime or cannot be read.");
    case AdminWriteFailed: return L("Rozložení nelze zapsat do systémové složky Windows.",
        "The layout cannot be written to the Windows system folder.");
    case AdminRegistryFailed: return L("Rozložení nelze zapsat do registru.",
        "The layout cannot be written to the registry.");
    case AdminNoLayoutId: return L("Pro rozložení není volné číslo Layout Id.",
        "There is no free Layout Id for the layout.");
    default: return L("Instalace jako správce selhala.",
        "The installation as administrator failed.");
    }
}

QByteArray sha256(const QByteArray &bytes)
{
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
}

// Runs this program as administrator and waits for it. Everything the elevated process trusts
// is on its command line, which cannot change after launch; files are checked against hashes.
bool runElevated(const QStringList &arguments, QString &error)
{
    const auto program = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    QStringList quoted{QStringLiteral("--layout-admin")};
    for (const auto &argument : arguments)
        quoted.append('"' + argument + '"');
    const auto parameters = quoted.join(' ');
    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS;
    info.lpVerb = L"runas";
    info.hwnd = GetActiveWindow(); // keeps the UAC prompt in front of the editor
    info.lpFile = reinterpret_cast<LPCWSTR>(program.utf16());
    info.lpParameters = reinterpret_cast<LPCWSTR>(parameters.utf16());
    info.nShow = SW_HIDE;
    if (!ShellExecuteExW(&info) || !info.hProcess) {
        error = GetLastError() == ERROR_CANCELLED ? L("Správcovská oprávnění nebyla udělena.",
            "Administrator rights were not granted.")
                                                  : L("Nepodařilo se spustit instalaci jako správce.",
                                                      "The installation as administrator could not be started.");
        return false;
    }
    WaitForSingleObject(info.hProcess, INFINITE);
    DWORD code = AdminBadRequest;
    GetExitCodeProcess(info.hProcess, &code);
    CloseHandle(info.hProcess);
    if (code != AdminOk) {
        error = adminError(code);
        return false;
    }
    return true;
}

bool validKlid(const QString &klid)
{
    static const QRegularExpression pattern(QStringLiteral("^[0-9a-f]{8}$"));
    return pattern.match(klid).hasMatch();
}

// A free identifier a001xxxx…afffxxxx for the language, the scheme MSKLC uses with a000.
QString freeKlid(quint16 language)
{
    const QSettings layouts(layoutsKey, QSettings::Registry64Format);
    const auto existing = layouts.childGroups();
    for (int n = 1; n < 0x1000; ++n) {
        const auto candidate = QStringLiteral("a%1%2").arg(n, 3, 16, QLatin1Char('0')).arg(language, 4, 16, QLatin1Char('0'));
        if (!existing.contains(candidate, Qt::CaseInsensitive))
            return candidate;
    }
    return {};
}

// A PE image of the machine type that exports the layout descriptor, as buildLayoutDlls writes it.
bool layoutImage(const QByteArray &image, quint16 machine)
{
    if (image.size() < 0x400 || !image.startsWith("MZ"))
        return false;
    const auto pe = qFromLittleEndian<quint32>(image.constData() + 0x3C);
    return pe < 0x200 && image.mid(pe, 4) == QByteArray("PE\0\0", 4)
        && qFromLittleEndian<quint16>(image.constData() + pe + 4) == machine
        && image.contains(QByteArray("KbdLayerDescriptor\0", 19));
}

// install <klid> <name as UTF-8 hex> <directory> <native sha256> <wow64 sha256>
DWORD adminInstall(const QStringList &arguments)
{
    if (arguments.size() != 5 || !validKlid(arguments[0]))
        return AdminBadRequest;
    const auto klid = arguments[0];
    const auto name = QString::fromUtf8(QByteArray::fromHex(arguments[1].toLatin1())).simplified();
    QFile nativeFile(QDir(arguments[2]).filePath("native.dll"));
    QFile wow64File(QDir(arguments[2]).filePath("wow64.dll"));
    if (name.isEmpty() || !nativeFile.open(QIODevice::ReadOnly) || !wow64File.open(QIODevice::ReadOnly))
        return AdminBadFiles;
    // Each file is read once; the verified bytes are the ones written.
    const auto native = nativeFile.readAll();
    const auto wow64 = wow64File.readAll();
    if (sha256(native) != arguments[3].toLatin1() || sha256(wow64) != arguments[4].toLatin1()
        || !layoutImage(native, 0x8664) || !layoutImage(wow64, 0x014C))
        return AdminBadFiles;

    QSettings layouts(layoutsKey, QSettings::Registry64Format);
    if (layouts.childGroups().contains(klid, Qt::CaseInsensitive) && !layouts.contains(klid + "/" + cachyMarker))
        return AdminForeignLayout;
    // A loaded layout DLL cannot be overwritten, so each installation gets a new file name.
    const auto previous = layouts.value(klid + "/Layout File").toString();
    QString file;
    for (int version = 1; file.isEmpty(); ++version) {
        const auto candidate = "cachy-" + klid + "-" + QString::number(version) + ".dll";
        if (candidate.compare(previous, Qt::CaseInsensitive) != 0
            && !QFileInfo::exists(systemDirectory(false) + "/" + candidate)
            && !QFileInfo::exists(systemDirectory(true) + "/" + candidate))
            file = candidate;
    }
    auto id = layouts.value(klid + "/Layout Id").toString();
    if (id.isEmpty()) {
        // Layout Id numbers the variant in keyboard layout handles (0xF000 | id).
        int next = 0xC0;
        for (const auto &other : layouts.childGroups())
            next = qMax(next, layouts.value(other + "/Layout Id").toString().toInt(nullptr, 16) + 1);
        if (next > 0xFFF)
            return AdminNoLayoutId;
        id = QStringLiteral("%1").arg(next, 4, 16, QLatin1Char('0'));
    }
    if (!writeFile(systemDirectory(false) + "/" + file, native) || !writeFile(systemDirectory(true) + "/" + file, wow64)) {
        removeFile(systemDirectory(false) + "/" + file);
        removeFile(systemDirectory(true) + "/" + file);
        return AdminWriteFailed;
    }
    layouts.beginGroup(klid);
    layouts.setValue("Layout File", file);
    layouts.setValue("Layout Text", name);
    layouts.setValue("Layout Id", id);
    layouts.setValue(cachyMarker, 1);
    layouts.endGroup();
    layouts.sync();
    if (layouts.status() != QSettings::NoError) {
        removeFile(systemDirectory(false) + "/" + file);
        removeFile(systemDirectory(true) + "/" + file);
        return AdminRegistryFailed;
    }
    if (!previous.isEmpty() && !previous.contains('/') && !previous.contains('\\')) {
        removeFile(systemDirectory(false) + "/" + previous);
        removeFile(systemDirectory(true) + "/" + previous);
    }
    return AdminOk;
}

// uninstall <klid>
DWORD adminUninstall(const QStringList &arguments)
{
    if (arguments.size() != 1 || !validKlid(arguments[0]))
        return AdminBadRequest;
    const auto klid = arguments[0];
    QSettings layouts(layoutsKey, QSettings::Registry64Format);
    if (!layouts.contains(klid + "/" + cachyMarker))
        return AdminForeignLayout;
    const auto file = layouts.value(klid + "/Layout File").toString();
    layouts.remove(klid);
    layouts.sync();
    if (layouts.status() != QSettings::NoError)
        return AdminRegistryFailed;
    if (!file.isEmpty() && !file.contains('/') && !file.contains('\\')) {
        removeFile(systemDirectory(false) + "/" + file);
        removeFile(systemDirectory(true) + "/" + file);
    }
    return AdminOk;
}
} // namespace

int runLayoutAdmin(const QStringList &arguments)
{
    const auto action = arguments.value(0);
    const auto rest = arguments.mid(1);
    return int(action == "install" ? adminInstall(rest) : action == "uninstall" ? adminUninstall(rest) : AdminBadRequest);
}

bool installWindowsLayout(const LayoutDlls &dlls, const QString &name, quint16 language, QString &klid, QString &error)
{
    klid = klid.isEmpty() ? freeKlid(language) : klid.toLower();
    QTemporaryDir directory;
    if (!validKlid(klid) || !directory.isValid() || !writeFile(directory.filePath("native.dll"), dlls.native)
        || !writeFile(directory.filePath("wow64.dll"), dlls.wow64)) {
        error = L("Soubory rozložení nelze připravit.",
            "The layout files cannot be prepared.");
        return false;
    }
    const auto previous = loadedLayout(klid);
    if (!runElevated({"install", klid, QString::fromLatin1(name.toUtf8().toHex()), QDir::toNativeSeparators(directory.path()),
                      QString::fromLatin1(sha256(dlls.native)), QString::fromLatin1(sha256(dlls.wow64))}, error))
        return false;
    klid = klid.toUpper();
    // A reinstalled layout reloads from its new file once the old one is unloaded.
    if (previous)
        UnloadKeyboardLayout(previous);
    const bool listed = installLayoutOrTip(klid, 0);
    if (!LoadKeyboardLayoutW(reinterpret_cast<LPCWSTR>(klid.utf16()), 0) || !listed) {
        error = L("Rozložení je nainstalované, ale nepodařilo se ho přidat do seznamu vstupních metod.",
            "The layout is installed, but it could not be added to the input method list.");
        return false;
    }
    return true;
}

bool uninstallWindowsLayout(const QString &klid, QString &error)
{
    // The input list changes only once the system part is gone, so a cancelled UAC prompt changes nothing.
    if (!runElevated({"uninstall", klid.toLower()}, error))
        return false;
    installLayoutOrTip(klid, ilotUninstall);
    if (const auto handle = loadedLayout(klid))
        UnloadKeyboardLayout(handle);
    return true;
}
#endif
