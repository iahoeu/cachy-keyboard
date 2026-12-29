#pragma once

#include <QByteArray>
#include <QMap>
#include <QStringList>
#include <xkbcommon/xkbcommon.h>

#include <memory>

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
QByteArray symbolName(xkb_keysym_t symbol);
QString symbolLabel(xkb_keysym_t symbol);
bool parseSymbols(const QString &input, QList<xkb_keysym_t> &symbols);

class KeyboardMap {
public:
    using Changes = QMap<QByteArray, QList<Level>>;

    KeyboardMap();
    bool load(const Layout &layout, const QString &model, const QString &options);
    bool loadFile(const QByteArray &text);
    xkb_context *context() const { return context_.get(); }
    xkb_keymap *base() const { return base_.get(); }
    KeymapPtr compile(const Changes &changes) const;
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
