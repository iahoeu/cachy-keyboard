#pragma once

#include <QByteArray>
#include <QMap>
#include <QStringList>
#include <xkbcommon/xkbcommon.h>

#include <memory>
#include <utility>

struct Layout {
    QString name;
    QString variant;
    QString description;
};

struct Level {
    QString modifiers;
    bool operator==(const Level &) const = default;
    QList<xkb_keysym_t> symbols;
};

struct KeymapDeleter {
    void operator()(xkb_keymap *map) const { xkb_keymap_unref(map); }
};
using KeymapPtr = std::unique_ptr<xkb_keymap, KeymapDeleter>;

QList<Layout> installedLayouts();
QList<Level> keyLevels(xkb_keymap *map, const QByteArray &key);
bool isCapsLockKey(xkb_keymap *map, xkb_keycode_t code);
bool capsLockActive(xkb_state *state);
// Presses and releases the Caps Lock key of the map, if it has one.
void toggleCapsLock(xkb_state *state);
QByteArray symbolName(xkb_keysym_t symbol);
QString symbolLabel(xkb_keysym_t symbol);
// Symbols of a complete map that differ from the reference map, as one symbols section.
QByteArray differingSymbols(xkb_keymap *map, xkb_keymap *reference, const QByteArray &preamble);
// Definitions of the editor's own key types used by a complete map.
QByteArray customTypes(xkb_keymap *map);
bool parseSymbols(const QString &input, QList<xkb_keysym_t> &symbols);

class KeyboardMap {
public:
    struct KeyEdit {
        QList<Level> levels;
        QMap<xkb_mod_mask_t, int> combinations;
        QByteArray role;

        KeyEdit() = default;
        KeyEdit(QList<Level> value) : levels(std::move(value)) {}
    };
    using Changes = QMap<QByteArray, KeyEdit>;

    KeyboardMap();
    bool load(const Layout &layout, const QString &model, const QString &options);
    bool loadFile(const QByteArray &text);
    bool imported() const { return !importedSource_.isEmpty(); }
    xkb_context *context() const { return context_.get(); }
    xkb_keymap *base() const { return base_.get(); }
    KeymapPtr compile(const Changes &changes) const;
    bool assignCombination(Changes &changes, const QByteArray &key, xkb_mod_mask_t mask,
                           const QList<xkb_keysym_t> &symbols) const;
    // Removes the custom combination shown as the given level of the key.
    bool removeCombination(Changes &changes, const QByteArray &key, int level) const;
    bool assignModifier(Changes &changes, const QByteArray &key, const QByteArray &role) const;
    QByteArray typeDefinitions(const Changes &changes) const;
    QByteArray symbolsSource(const Changes &changes, const QByteArray &preamble) const;

private:
    QByteArray symbolEdits(const Changes &changes) const;
    QByteArray importedSource_;
    std::unique_ptr<xkb_context, decltype(&xkb_context_unref)> context_;
    KeymapPtr base_;
    QByteArray keycodes_;
    QByteArray compatibility_;
    QByteArray symbols_;
    QByteArray types_;
};
