#include "windll.h"
#include "language.h"

#include <QHash>
#include <QSet>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <memory>

namespace {
constexpr quint16 wchNone = 0xF000;
constexpr quint16 wchDead = 0xF001;
constexpr quint8 capLok = 0x01;
constexpr quint8 sgCaps = 0x02;
constexpr quint8 capLokAltGr = 0x04;
constexpr quint32 kllfAltGr = 0x0001;
constexpr quint32 kbdVersion = 1;

struct KeyPosition {
    const char *xkb;
    quint8 scan;
    quint8 vk; // US virtual key, used unless the key types a Latin letter
};

constexpr KeyPosition positions[] = {
    {"TLDE", 0x29, 0xC0}, {"AE01", 0x02, '1'},  {"AE02", 0x03, '2'},  {"AE03", 0x04, '3'},
    {"AE04", 0x05, '4'},  {"AE05", 0x06, '5'},  {"AE06", 0x07, '6'},  {"AE07", 0x08, '7'},
    {"AE08", 0x09, '8'},  {"AE09", 0x0A, '9'},  {"AE10", 0x0B, '0'},  {"AE11", 0x0C, 0xBD},
    {"AE12", 0x0D, 0xBB}, {"AD01", 0x10, 'Q'},  {"AD02", 0x11, 'W'},  {"AD03", 0x12, 'E'},
    {"AD04", 0x13, 'R'},  {"AD05", 0x14, 'T'},  {"AD06", 0x15, 'Y'},  {"AD07", 0x16, 'U'},
    {"AD08", 0x17, 'I'},  {"AD09", 0x18, 'O'},  {"AD10", 0x19, 'P'},  {"AD11", 0x1A, 0xDB},
    {"AD12", 0x1B, 0xDD}, {"AC01", 0x1E, 'A'},  {"AC02", 0x1F, 'S'},  {"AC03", 0x20, 'D'},
    {"AC04", 0x21, 'F'},  {"AC05", 0x22, 'G'},  {"AC06", 0x23, 'H'},  {"AC07", 0x24, 'J'},
    {"AC08", 0x25, 'K'},  {"AC09", 0x26, 'L'},  {"AC10", 0x27, 0xBA}, {"AC11", 0x28, 0xDE},
    {"BKSL", 0x2B, 0xDC}, {"LSGT", 0x56, 0xE2}, {"AB01", 0x2C, 'Z'},  {"AB02", 0x2D, 'X'},
    {"AB03", 0x2E, 'C'},  {"AB04", 0x2F, 'V'},  {"AB05", 0x30, 'B'},  {"AB06", 0x31, 'N'},
    {"AB07", 0x32, 'M'},  {"AB08", 0x33, 0xBC}, {"AB09", 0x34, 0xBE}, {"AB10", 0x35, 0xBF},
    {"SPCE", 0x39, 0x20},
};

// The scan code table MSKLC writes for 101/102-key keyboards (VK | KBDEXT, KBDMULTIVK, KBDSPECIAL, KBDNUMPAD).
constexpr quint16 scanToVk[] = {
    0xFF, 0x1B, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x30, 0xBD, 0xBB, 0x08, 0x09,
    0x51, 0x57, 0x45, 0x52, 0x54, 0x59, 0x55, 0x49, 0x4F, 0x50, 0xDB, 0xDD, 0x0D, 0xA2, 0x41, 0x53,
    0x44, 0x46, 0x47, 0x48, 0x4A, 0x4B, 0x4C, 0xBA, 0xDE, 0xC0, 0xA0, 0xDC, 0x5A, 0x58, 0x43, 0x56,
    0x42, 0x4E, 0x4D, 0xBC, 0xBE, 0xBF, 0x1A1, 0x26A, 0xA4, 0x20, 0x14, 0x70, 0x71, 0x72, 0x73, 0x74,
    0x75, 0x76, 0x77, 0x78, 0x79, 0x390, 0x291, 0xC24, 0xC26, 0xC21, 0x6D, 0xC25, 0xC0C, 0xC27, 0x6B, 0xC23,
    0xC28, 0xC22, 0xC2D, 0xC2E, 0x2C, 0xFF, 0xE2, 0x7A, 0x7B, 0x0C, 0xEE, 0xF1, 0xEA, 0xF9, 0xF5, 0xF3,
    0xFF, 0xFF, 0xFB, 0x2F, 0x7C, 0x7D, 0x7E, 0x7F, 0x80, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0xED,
    0xFF, 0xE9, 0xFF, 0xC1, 0xFF, 0xFF, 0x87, 0xFF, 0xFF, 0xFF, 0xFF, 0xEB, 0x09, 0xFF, 0xC2,
};

constexpr std::pair<quint8, quint16> scanToVkE0[] = {
    {0x10, 0x1B1}, {0x19, 0x1B0}, {0x1D, 0x1A3}, {0x20, 0x1AD}, {0x21, 0x1B7}, {0x22, 0x1B3}, {0x24, 0x1B2},
    {0x2E, 0x1AE}, {0x30, 0x1AF}, {0x32, 0x1AC}, {0x35, 0x16F}, {0x37, 0x12C}, {0x38, 0x1A5}, {0x47, 0x124},
    {0x48, 0x126}, {0x49, 0x121}, {0x4B, 0x125}, {0x4D, 0x127}, {0x4F, 0x123}, {0x50, 0x128}, {0x51, 0x122},
    {0x52, 0x12D}, {0x53, 0x12E}, {0x5B, 0x15B}, {0x5C, 0x15C}, {0x5D, 0x15D}, {0x5F, 0x15F}, {0x65, 0x1AA},
    {0x66, 0x1AB}, {0x67, 0x1A8}, {0x68, 0x1A9}, {0x69, 0x1A7}, {0x6A, 0x1A6}, {0x6B, 0x1B6}, {0x6C, 0x1B4},
    {0x6D, 0x1B5}, {0x1C, 0x10D}, {0x46, 0x103},
};

constexpr std::pair<quint8, quint16> scanToVkE1[] = {{0x1D, 0x13}};

constexpr std::pair<quint8, const char16_t *> keyNames[] = {
    {0x01, u"Esc"}, {0x0E, u"Backspace"}, {0x0F, u"Tab"}, {0x1C, u"Enter"}, {0x1D, u"Ctrl"},
    {0x2A, u"Shift"}, {0x36, u"Right Shift"}, {0x37, u"Num *"}, {0x38, u"Alt"}, {0x39, u"Space"},
    {0x3A, u"Caps Lock"}, {0x3B, u"F1"}, {0x3C, u"F2"}, {0x3D, u"F3"}, {0x3E, u"F4"}, {0x3F, u"F5"},
    {0x40, u"F6"}, {0x41, u"F7"}, {0x42, u"F8"}, {0x43, u"F9"}, {0x44, u"F10"}, {0x45, u"Pause"},
    {0x46, u"Scroll Lock"}, {0x47, u"Num 7"}, {0x48, u"Num 8"}, {0x49, u"Num 9"}, {0x4A, u"Num -"},
    {0x4B, u"Num 4"}, {0x4C, u"Num 5"}, {0x4D, u"Num 6"}, {0x4E, u"Num +"}, {0x4F, u"Num 1"},
    {0x50, u"Num 2"}, {0x51, u"Num 3"}, {0x52, u"Num 0"}, {0x53, u"Num Del"}, {0x54, u"Sys Req"},
    {0x57, u"F11"}, {0x58, u"F12"}, {0x7C, u"F13"}, {0x7D, u"F14"}, {0x7E, u"F15"}, {0x7F, u"F16"},
    {0x80, u"F17"}, {0x81, u"F18"}, {0x82, u"F19"}, {0x83, u"F20"}, {0x84, u"F21"}, {0x85, u"F22"},
    {0x86, u"F23"}, {0x87, u"F24"},
};

constexpr std::pair<quint8, const char16_t *> keyNamesExt[] = {
    {0x1C, u"Num Enter"}, {0x1D, u"Right Ctrl"}, {0x35, u"Num /"}, {0x37, u"Prnt Scrn"}, {0x38, u"Right Alt"},
    {0x45, u"Num Lock"}, {0x46, u"Break"}, {0x47, u"Home"}, {0x48, u"Up"}, {0x49, u"Page Up"},
    {0x4B, u"Left"}, {0x4D, u"Right"}, {0x4F, u"End"}, {0x50, u"Down"}, {0x51, u"Page Down"},
    {0x52, u"Insert"}, {0x53, u"Delete"}, {0x54, u"<00>"}, {0x56, u"Help"}, {0x5B, u"Left Windows"},
    {0x5C, u"Right Windows"}, {0x5D, u"Application"},
};

struct DeadKey {
    xkb_keysym_t keysym;
    char16_t character; // the spacing character Windows layouts use for the dead key
    const char16_t *name;
};

constexpr DeadKey deadKeys[] = {
    {XKB_KEY_dead_grave, 0x60, u"GRAVE ACCENT"},       {XKB_KEY_dead_acute, 0xB4, u"ACUTE ACCENT"},
    {XKB_KEY_dead_circumflex, 0x5E, u"CIRCUMFLEX"},    {XKB_KEY_dead_tilde, 0x7E, u"TILDE"},
    {XKB_KEY_dead_diaeresis, 0xA8, u"DIAERESIS"},      {XKB_KEY_dead_caron, 0x2C7, u"CARON"},
    {XKB_KEY_dead_abovering, 0xB0, u"RING ABOVE"},     {XKB_KEY_dead_cedilla, 0xB8, u"CEDILLA"},
    {XKB_KEY_dead_ogonek, 0x2DB, u"OGONEK"},           {XKB_KEY_dead_breve, 0x2D8, u"BREVE"},
    {XKB_KEY_dead_doubleacute, 0x2DD, u"DOUBLE ACUTE ACCENT"}, {XKB_KEY_dead_abovedot, 0x2D9, u"DOT ABOVE"},
    {XKB_KEY_dead_macron, 0xAF, u"MACRON"},
};

struct Cell {
    quint16 character = wchNone;
    const DeadKey *dead = nullptr;
    bool operator==(const Cell &other) const { return character == other.character && dead == other.dead; }
};

Cell cell(xkb_state *state, xkb_keycode_t code, xkb_mod_mask_t mods)
{
    xkb_state_update_mask(state, mods, 0, 0, 0, 0, 0);
    const xkb_keysym_t *syms = nullptr;
    if (xkb_state_key_get_syms(state, code, &syms) != 1)
        return {};
    for (const auto &dead : deadKeys) {
        if (dead.keysym == syms[0])
            return {dead.character, &dead};
    }
    const auto utf32 = xkb_keysym_to_utf32(syms[0]);
    // Characters outside the BMP would need ligature tables, and F000-F0FF holds the WCH_ markers.
    if (utf32 < 0x20 || utf32 == 0x7F || utf32 > 0xFFFF || (utf32 >= 0xD800 && utf32 < 0xE000)
        || (utf32 >= 0xF000 && utf32 <= 0xF0FF))
        return {};
    return {quint16(utf32)};
}

xkb_mod_mask_t modMask(xkb_keymap *map, const char *name)
{
    const auto index = xkb_keymap_mod_get_index(map, name);
    return index == XKB_MOD_INVALID ? 0 : xkb_mod_mask_t{1} << index;
}

// Section contents with pointer slots. Pointers hold section offsets until the image is laid out.
class Section {
public:
    QByteArray bytes;
    QList<int> pointers;

    int offset() const { return int(bytes.size()); }
    int align(int boundary)
    {
        while (bytes.size() % boundary)
            bytes.append('\0');
        return offset();
    }
    void u8(quint8 value) { bytes.append(char(value)); }
    void u16(quint16 value) { append(value); }
    void u32(quint32 value) { append(value); }
    void u64(quint64 value) { append(value); }
    void pointer(int target)
    {
        if (target < 0) {
            u64(0);
            return;
        }
        pointers.append(offset());
        u64(quint64(target));
    }
    int wideString(const QString &text)
    {
        align(2);
        const auto start = offset();
        for (const auto unit : text)
            u16(unit.unicode());
        u16(0);
        return start;
    }

private:
    template<typename T> void append(T value)
    {
        const auto little = qToLittleEndian(value);
        bytes.append(reinterpret_cast<const char *>(&little), sizeof(little));
    }
};

struct Row {
    quint8 vk;
    quint8 attributes;
    QList<quint16> characters;
};

int writeRows(Section &section, const QList<Row> &rows, int columns)
{
    section.align(2);
    const auto start = section.offset();
    for (const auto &row : rows) {
        section.u8(row.vk);
        section.u8(row.attributes);
        for (int i = 0; i < columns; ++i)
            section.u16(i < row.characters.size() ? row.characters[i] : wchNone);
    }
    for (int i = 0; i < 2 + 2 * columns; ++i)
        section.u8(0);
    return start;
}

int writeScanPairs(Section &section, const std::pair<quint8, quint16> *pairs, size_t count)
{
    section.align(2);
    const auto start = section.offset();
    for (size_t i = 0; i < count; ++i) {
        section.u8(pairs[i].first);
        section.u8(0);
        section.u16(pairs[i].second);
    }
    section.u32(0);
    return start;
}

int writeKeyNames(Section &section, const std::pair<quint8, const char16_t *> *names, size_t count)
{
    QList<int> strings;
    for (size_t i = 0; i < count; ++i)
        strings.append(section.wideString(QString::fromUtf16(names[i].second)));
    section.align(8);
    const auto start = section.offset();
    for (size_t i = 0; i < count; ++i) {
        section.u64(names[i].first);
        section.pointer(strings[int(i)]);
    }
    section.u64(0);
    section.u64(0);
    return start;
}

// Picks virtual keys so that Ctrl+letter shortcuts follow the letters the keys type.
QList<quint8> virtualKeys(const QList<Cell> &bases)
{
    const int count = int(std::size(positions));
    QList<quint8> result(count, 0);
    QSet<quint8> letters;
    for (int i = 0; i < count; ++i) {
        auto ch = bases[i].dead ? 0 : bases[i].character;
        if (ch >= 'a' && ch <= 'z')
            ch -= 'a' - 'A';
        if (ch >= 'A' && ch <= 'Z' && !letters.contains(quint8(ch))) {
            result[i] = quint8(ch);
            letters.insert(quint8(ch));
        }
    }
    QList<quint8> freed;
    for (int i = 0; i < count; ++i) {
        if (result[i] && !letters.contains(positions[i].vk))
            freed.append(positions[i].vk);
    }
    for (int i = 0; i < count; ++i) {
        if (!result[i])
            result[i] = letters.contains(positions[i].vk) ? freed.takeFirst() : positions[i].vk;
    }
    return result;
}

quint16 controlCharacter(quint8 vk)
{
    switch (vk) {
    case 0xDB: return 0x1B; // VK_OEM_4
    case 0xDD: return 0x1D; // VK_OEM_6
    case 0xDC: return 0x1C; // VK_OEM_5
    case 0xE2: return 0x1C; // VK_OEM_102
    case 0x20: return 0x20; // VK_SPACE
    default: return vk >= 'A' && vk <= 'Z' ? quint16(vk & 0x1F) : wchNone; // Ctrl+A is 0x01

    }
}

struct Tables {
    Section section;
    int tables = 0;
};

bool buildTables(xkb_keymap *map, xkb_compose_table *compose, Tables &out, QString &error)
{
    const std::unique_ptr<xkb_state, decltype(&xkb_state_unref)> state(xkb_state_new(map), xkb_state_unref);
    if (!state) {
        error = L("Nepodařilo se vytvořit stav XKB.",
            "The XKB state could not be created.");
        return false;
    }
    const auto shift = modMask(map, "Shift");
    const auto lock = modMask(map, "Lock");
    const auto altGr = modMask(map, "Mod5");
    const auto numLock = modMask(map, "Mod2");

    // Columns: none, Shift, Ctrl, AltGr (Ctrl+Alt), Shift+AltGr.
    constexpr int columns = 5;
    QList<std::array<Cell, 4>> cells;
    QList<std::array<Cell, 4>> locked;
    QList<Cell> bases;
    for (const auto &position : positions) {
        const auto code = xkb_keymap_key_by_name(map, position.xkb);
        std::array<Cell, 4> key{}, caps{};
        if (code != XKB_KEYCODE_INVALID) {
            const xkb_mod_mask_t masks[4]{0, shift, altGr, shift | altGr};
            for (int i = 0; i < 4; ++i) {
                key[i] = cell(state.get(), code, masks[i]);
                caps[i] = cell(state.get(), code, masks[i] | lock);
            }
        }
        cells.append(key);
        locked.append(caps);
        bases.append(key[0]);
    }
    const auto vks = virtualKeys(bases);

    QList<Row> rows;
    QList<const DeadKey *> usedDead;
    bool hasAltGr = false;
    for (int i = 0; i < cells.size(); ++i) {
        const auto &key = cells[i];
        const auto &caps = locked[i];
        if (std::all_of(key.begin(), key.end(), [](const Cell &c) { return c.character == wchNone; }))
            continue;
        const bool hasDead = std::any_of(key.begin(), key.end(), [](const Cell &c) { return c.dead; });
        quint8 attributes = 0;
        bool sgCapsRow = false;
        // Windows Caps Lock cancels with Shift; XKB layouts often keep capitals with Shift+Caps Lock.
        if (caps[0] == key[1] && !(key[0] == key[1]))
            attributes = capLok;
        else if (!(caps[0] == key[0] && caps[1] == key[1]) && !hasDead) {
            attributes = sgCaps;
            sgCapsRow = true;
        }
        if ((attributes & capLok) && caps[2] == key[3] && !(key[2] == key[3]))
            attributes |= capLokAltGr;
        hasAltGr = hasAltGr || key[2].character != wchNone || key[3].character != wchNone;

        const auto value = [](const Cell &c) { return c.dead ? wchDead : c.character; };
        rows.append({vks[i], attributes,
                     {value(key[0]), value(key[1]), controlCharacter(vks[i]), value(key[2]), value(key[3])}});
        if (hasDead) {
            Row dead{0xFF, 0, {}};
            for (const auto column : {0, 1, -1, 2, 3}) {
                const auto *d = column < 0 ? nullptr : key[column].dead;
                dead.characters.append(d ? d->character : wchNone);
                if (d && !usedDead.contains(d))
                    usedDead.append(d);
            }
            rows.append(dead);
        } else if (sgCapsRow) {
            rows.append({vks[i], 0, {caps[0].character, caps[1].character}});
        }
    }
    const auto decimalCode = xkb_keymap_key_by_name(map, "KPDL");
    auto decimal = decimalCode == XKB_KEYCODE_INVALID ? Cell{} : cell(state.get(), decimalCode, numLock);
    if (decimal.dead || decimal.character == wchNone)
        decimal = {'.'};
    rows.append({0x6E, 0, {decimal.character, decimal.character}});

    // Dead key compositions come from the compose sequences <dead key> <character>.
    QList<std::array<quint16, 3>> compositions;
    if (compose && !usedDead.isEmpty()) {
        std::unique_ptr<xkb_compose_table_iterator, decltype(&xkb_compose_table_iterator_free)> it(
            xkb_compose_table_iterator_new(compose), xkb_compose_table_iterator_free);
        QSet<quint32> seen;
        while (auto *entry = it ? xkb_compose_table_iterator_next(it.get()) : nullptr) {
            size_t length = 0;
            const auto *sequence = xkb_compose_table_entry_sequence(entry, &length);
            if (length != 2)
                continue;
            const auto dead = std::find_if(usedDead.begin(), usedDead.end(),
                                           [&](const DeadKey *d) { return d->keysym == sequence[0]; });
            const auto base = xkb_keysym_to_utf32(sequence[1]);
            const auto result = QString::fromUtf8(xkb_compose_table_entry_utf8(entry)).toUcs4();
            if (dead == usedDead.end() || base < 0x21 || base > 0xFFFF || result.size() != 1 || result[0] > 0xFFFF)
                continue;
            const auto both = (quint32((*dead)->character) << 16) | base;
            if (!seen.contains(both)) {
                seen.insert(both);
                compositions.append({(*dead)->character, quint16(base), quint16(result[0])});
            }
        }
    }
    for (const auto *dead : usedDead)
        compositions.append({dead->character, ' ', dead->character});

    auto &s = out.section;
    // Leaf data first, so that every pointer refers to an offset that is already known.
    const auto vkToBit = s.offset();
    const std::pair<quint8, quint8> bits[]{{0x10, 1}, {0x11, 2}, {0x12, 4}}; // Shift, Ctrl, Alt
    for (const auto &[vk, bit] : bits) {
        s.u8(vk);
        s.u8(bit);
    }
    s.u16(0);
    s.align(8);
    const auto modifiers = s.offset();
    s.pointer(vkToBit);
    s.u16(7);
    for (const quint8 column : {0, 1, 2, 0x0F, 0x0F, 0x0F, 3, 4})
        s.u8(column);

    const auto controlRows = writeRows(s, {{0x08, 0, {0x08, 0x08, 0x7F}}, {0x1B, 0, {0x1B, 0x1B, 0x1B}},
                                           {0x0D, 0, {0x0D, 0x0D, 0x0A}}, {0x03, 0, {0x03, 0x03, 0x03}}}, 3);
    const auto mainRows = writeRows(s, rows, columns);
    const auto twoRows = writeRows(s, {{0x09, 0, {0x09, 0x09}}, {0x6B, 0, {'+', '+'}}, {0x6F, 0, {'/', '/'}},
                                       {0x6A, 0, {'*', '*'}}, {0x6D, 0, {'-', '-'}}}, 2);
    QList<Row> digits;
    for (quint8 i = 0; i < 10; ++i)
        digits.append({quint8(0x60 + i), 0, {quint16('0' + i)}});
    const auto digitRows = writeRows(s, digits, 1);
    s.align(8);
    const auto wcharTables = s.offset();
    const std::pair<int, int> wcharRows[]{{controlRows, 3}, {mainRows, columns}, {twoRows, 2}, {digitRows, 1}};
    for (const auto &[rowsAt, count] : wcharRows) {
        s.pointer(rowsAt);
        s.u8(quint8(count));
        s.u8(quint8(2 + 2 * count));
        for (int i = 0; i < 6; ++i)
            s.u8(0);
    }
    for (int i = 0; i < 16; ++i)
        s.u8(0);

    s.align(4);
    const auto deadTable = s.offset();
    for (const auto &[dead, base, composed] : compositions) {
        s.u32((quint32(dead) << 16) | base);
        s.u16(composed);
        s.u16(0);
    }
    s.u64(0);

    const auto names = writeKeyNames(s, keyNames, std::size(keyNames));
    const auto namesExt = writeKeyNames(s, keyNamesExt, std::size(keyNamesExt));
    QList<int> deadNameStrings;
    for (const auto *dead : usedDead)
        deadNameStrings.append(s.wideString(QChar(dead->character) + QString::fromUtf16(dead->name)));
    s.align(8);
    const auto deadNames = s.offset();
    for (const auto at : deadNameStrings)
        s.pointer(at);
    s.u64(0);

    QList<quint16> scan(std::begin(scanToVk), std::end(scanToVk));
    for (int i = 0; i < int(std::size(positions)); ++i)
        scan[positions[i].scan] = vks[i];
    s.align(2);
    const auto scanTable = s.offset();
    for (const auto vk : scan)
        s.u16(vk);
    const auto e0 = writeScanPairs(s, scanToVkE0, std::size(scanToVkE0));
    const auto e1 = writeScanPairs(s, scanToVkE1, std::size(scanToVkE1));

    s.align(8);
    out.tables = s.offset();
    s.pointer(modifiers);
    s.pointer(wcharTables);
    s.pointer(deadTable);
    s.pointer(names);
    s.pointer(namesExt);
    s.pointer(usedDead.isEmpty() ? -1 : deadNames);
    s.pointer(scanTable);
    s.u8(quint8(scan.size()));
    for (int i = 0; i < 7; ++i)
        s.u8(0);
    s.pointer(e0);
    s.pointer(e1);
    s.u32((kbdVersion << 16) | (hasAltGr ? kllfAltGr : 0));
    s.u8(0); // nLgMax
    s.u8(0); // cbLgEntry
    s.u16(0);
    s.pointer(-1); // pLigature
    s.u32(4);      // dwType: 101/102-key keyboard
    s.u32(0);      // dwSubType
    return true;
}

void putU32(QByteArray &bytes, int at, quint32 value) { qToLittleEndian(value, bytes.data() + at); }
void putU64(QByteArray &bytes, int at, quint64 value) { qToLittleEndian(value, bytes.data() + at); }

int alignUp(int value, int boundary) { return (value + boundary - 1) / boundary * boundary; }

QByteArray image(const Tables &tables, const QByteArray &fileName, bool wow64)
{
    constexpr int fileAlignment = 0x200;
    constexpr int sectionAlignment = 0x1000;
    constexpr int headerSize = 0x400;
    constexpr int dataRva = 0x1000;
    const quint64 imageBase = wow64 ? 0x10000000 : 0x180000000;

    Section data = tables.section;
    // KbdLayerDescriptor returns the KBDTABLES address; the WOW64 variant returns it in EDX:EAX.
    data.align(16);
    const auto descriptor = data.offset();
    QList<int> codeRelocations;
    if (wow64) {
        data.u8(0xB8);
        codeRelocations.append(data.offset());
        data.u32(quint32(imageBase + dataRva + tables.tables));
        data.u8(0x33); // xor edx, edx: the upper half of the 64-bit pointer
        data.u8(0xD2);
        data.u8(0xC3);
    } else {
        data.u8(0x48);
        data.u8(0x8D);
        data.u8(0x05);
        data.u32(quint32(tables.tables - (descriptor + 7)));
        data.u8(0xC3);
    }
    data.align(4);
    const auto exportDirectory = data.offset();
    for (int i = 0; i < 40; ++i)
        data.u8(0);
    const auto functions = data.offset();
    data.u32(dataRva + descriptor);
    const auto namePointers = data.offset();
    data.u32(0);
    const auto ordinals = data.offset();
    data.u16(0);
    const auto dllName = data.offset();
    data.bytes += fileName + '\0';
    const auto exportName = data.offset();
    data.bytes += QByteArray("KbdLayerDescriptor") + '\0';
    const auto exportSize = data.offset() - exportDirectory;
    auto &bytes = data.bytes;
    putU32(bytes, exportDirectory + 12, dataRva + dllName);
    putU32(bytes, exportDirectory + 16, 1); // ordinal base
    putU32(bytes, exportDirectory + 20, 1);
    putU32(bytes, exportDirectory + 24, 1);
    putU32(bytes, exportDirectory + 28, dataRva + functions);
    putU32(bytes, exportDirectory + 32, dataRva + namePointers);
    putU32(bytes, exportDirectory + 36, dataRva + ordinals);
    putU32(bytes, namePointers, dataRva + exportName);
    for (const auto slot : data.pointers) {
        const auto target = qFromLittleEndian<quint64>(bytes.constData() + slot);
        putU64(bytes, slot, imageBase + dataRva + target);
    }

    // Base relocations in 4 KiB blocks: DIR64 for x64, HIGHLOW on the low half of 64-bit slots for WOW64.
    QList<int> relocated = data.pointers + codeRelocations;
    std::sort(relocated.begin(), relocated.end());
    Section reloc;
    for (int i = 0; i < relocated.size();) {
        const auto page = (dataRva + relocated[i]) & ~0xFFF;
        const auto blockStart = reloc.offset();
        reloc.u32(quint32(page));
        reloc.u32(0);
        for (; i < relocated.size() && ((dataRva + relocated[i]) & ~0xFFF) == page; ++i) {
            const bool code = codeRelocations.contains(relocated[i]);
            const quint16 type = wow64 || code ? 3 : 10;
            reloc.u16(quint16((type << 12) | ((dataRva + relocated[i]) & 0xFFF)));
        }
        if ((reloc.offset() - blockStart) % 4)
            reloc.u16(0);
        putU32(reloc.bytes, blockStart + 4, quint32(reloc.offset() - blockStart));
    }

    const auto dataSize = int(bytes.size());
    const auto dataRaw = alignUp(dataSize, fileAlignment);
    const auto relocRva = alignUp(dataRva + dataSize, sectionAlignment);
    const auto relocSize = int(reloc.bytes.size());
    const auto relocRaw = alignUp(relocSize, fileAlignment);
    const auto imageSize = alignUp(relocRva + relocSize, sectionAlignment);

    Section header;
    header.u16(0x5A4D); // MZ
    while (header.offset() < 0x3C)
        header.u8(0);
    header.u32(0x80);
    while (header.offset() < 0x80)
        header.u8(0);
    header.u32(0x00004550); // PE\0\0
    header.u16(wow64 ? 0x014C : 0x8664);
    header.u16(2); // sections
    header.u32(0);
    header.u32(0);
    header.u32(0);
    header.u16(wow64 ? 0xE0 : 0xF0);
    header.u16(wow64 ? 0x2102 : 0x2022); // DLL, executable, 32-bit machine or large address aware
    const auto optional = header.offset();
    header.u16(wow64 ? 0x010B : 0x020B);
    header.u8(8);
    header.u8(0);
    header.u32(0);                  // SizeOfCode
    header.u32(quint32(dataRaw + relocRaw));
    header.u32(0);
    header.u32(0);                  // no entry point
    header.u32(dataRva);            // BaseOfCode
    if (wow64) {
        header.u32(dataRva);        // BaseOfData
        header.u32(quint32(imageBase));
    } else {
        header.u64(imageBase);
    }
    header.u32(sectionAlignment);
    header.u32(fileAlignment);
    for (const int version : {4, 0, 4, 0, 5, wow64 ? 0 : 2})
        header.u16(quint16(version));
    header.u32(0);
    header.u32(quint32(imageSize));
    header.u32(headerSize);
    const auto checksumAt = header.offset();
    header.u32(0);
    header.u16(1); // native subsystem
    header.u16(0);
    for (const quint64 size : {0x40000, 0x1000, 0x100000, 0x1000}) {
        if (wow64)
            header.u32(quint32(size));
        else
            header.u64(size);
    }
    header.u32(0);
    header.u32(16);
    for (int i = 0; i < 16; ++i) {
        header.u32(i == 0 ? dataRva + exportDirectory : i == 5 ? relocRva : 0);
        header.u32(i == 0 ? exportSize : i == 5 ? relocSize : 0);
    }
    Q_ASSERT(header.offset() - optional == (wow64 ? 0xE0 : 0xF0));
    const auto section = [&header](const char *name, int virtualSize, int rva, int rawSize, int raw, quint32 flags) {
        QByteArray padded(name);
        padded.resize(8, '\0');
        header.bytes += padded;
        header.u32(quint32(virtualSize));
        header.u32(quint32(rva));
        header.u32(quint32(rawSize));
        header.u32(quint32(raw));
        header.u32(0);
        header.u32(0);
        header.u32(0);
        header.u32(flags);
    };
    section(".data", dataSize, dataRva, dataRaw, headerSize, 0x60000040);
    section(".reloc", relocSize, relocRva, relocRaw, headerSize + dataRaw, 0x42000040);
    header.bytes.resize(headerSize, '\0');

    QByteArray file = header.bytes + bytes;
    file.resize(headerSize + dataRaw, '\0');
    file += reloc.bytes;
    file.resize(headerSize + dataRaw + relocRaw, '\0');

    quint64 sum = 0;
    for (int i = 0; i + 1 < file.size(); i += 2) {
        if (i == checksumAt || i == checksumAt + 2)
            continue;
        sum += qFromLittleEndian<quint16>(file.constData() + i);
        sum = (sum & 0xFFFF) + (sum >> 16);
    }
    sum = (sum & 0xFFFF) + (sum >> 16);
    putU32(file, checksumAt, quint32(sum + quint64(file.size())));
    return file;
}
} // namespace

bool buildLayoutDlls(xkb_keymap *map, xkb_compose_table *compose, const QByteArray &fileName,
                     LayoutDlls &dlls, QString &error)
{
    if (!map) {
        error = L("Není načtena žádná mapa klávesnice.", "No keymap is loaded.");
        return false;
    }
    Tables tables;
    if (!buildTables(map, compose, tables, error))
        return false;
    dlls.native = image(tables, fileName, false);
    dlls.wow64 = image(tables, fileName, true);
    return true;
}
