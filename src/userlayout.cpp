#include "userlayout.h"

#include <QDir>
#include <QDomDocument>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

namespace {
bool writeFile(const QString &path, const QByteArray &data)
{
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}
}

QString saveUserLayout(const KeyboardMap &map, const KeyboardMap::Changes &changes,
                       const Layout &base, const QString &name, const QString &model,
                       const QString &options, Layout &saved)
{
    const QRegularExpression identifier("^[a-zA-Z0-9_-]+$");
    if (name.trimmed().isEmpty() || name.contains(QRegularExpression("[\\x00-\\x1f]"))
        || !identifier.match(base.name).hasMatch()
        || (!base.variant.isEmpty() && !identifier.match(base.variant).hasMatch()))
        return QStringLiteral("Neplatný název rozložení nebo zdrojové varianty.");

    const QDir root(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/xkb");
    if (!root.mkpath("symbols") || !root.mkpath("rules"))
        return QStringLiteral("Adresář uživatelských rozložení nelze vytvořit.");
    QLockFile lock(root.filePath(".cachy-keyboard.lock"));
    if (!lock.tryLock())
        return QStringLiteral("Uživatelský katalog rozložení je právě používán.");

    const auto id = "cachy_" + QUuid::createUuid().toString(QUuid::Id128).left(12);
    auto escapedName = name.trimmed().toUtf8();
    escapedName.replace("\\", "\\\\").replace("\"", "\\\"");
    auto include = base.name.toUtf8();
    if (!base.variant.isEmpty())
        include += "(" + base.variant.toUtf8() + ")";
    const auto source = map.symbolsSource(changes, "    include \"" + include + "\"\n"
                                                  "    name[Group1] = \"" + escapedName + "\";\n");
    if (source.isEmpty())
        return QStringLiteral("Zdroj rozložení nelze vytvořit.");

    QDomDocument registry;
    QFile registryFile(root.filePath("rules/evdev.xml"));
    if (registryFile.exists()) {
        if (!registryFile.open(QIODevice::ReadOnly) || !registry.setContent(&registryFile)
            || registry.documentElement().tagName() != "xkbConfigRegistry")
            return QStringLiteral("Stávající uživatelský katalog XKB nelze načíst.");
        registryFile.close();
    } else {
        registry.appendChild(registry.createElement("xkbConfigRegistry"));
    }
    auto registryRoot = registry.documentElement();
    auto list = registryRoot.firstChildElement("layoutList");
    if (list.isNull()) {
        list = registry.createElement("layoutList");
        const auto optionsList = registryRoot.firstChildElement("optionList");
        if (optionsList.isNull())
            registryRoot.appendChild(list);
        else
            registryRoot.insertBefore(list, optionsList);
    }
    auto layout = registry.createElement("layout");
    auto config = registry.createElement("configItem");
    for (const auto &[tag, value] : {std::pair{QString("name"), id},
                                   std::pair{QString("shortDescription"), QString("ck")},
                                   std::pair{QString("description"), name.trimmed()}}) {
        auto element = registry.createElement(tag);
        element.appendChild(registry.createTextNode(value));
        config.appendChild(element);
    }
    layout.appendChild(config);
    list.appendChild(layout);

    const auto symbolsPath = root.filePath("symbols/" + id);
    if (!writeFile(symbolsPath, source))
        return QStringLiteral("Soubor symbolů XKB nelze uložit.");

    KeyboardMap check;
    const auto expected = changes.isEmpty() ? KeymapPtr(xkb_keymap_ref(map.base())) : map.compile(changes);
    const Layout candidate{id, {}, name.trimmed()};
    const auto matches = [&] {
        if (!expected || !check.load(candidate, model, options)
            || xkb_keymap_num_layouts(check.base()) != 1
            || QString::fromUtf8(xkb_keymap_layout_get_name(check.base(), 0)) != candidate.description)
            return false;
        for (auto code = xkb_keymap_min_keycode(expected.get()); code <= xkb_keymap_max_keycode(expected.get()); ++code) {
            if (const char *key = xkb_keymap_key_get_name(expected.get(), code)) {
                if (keyLevels(expected.get(), key) != keyLevels(check.base(), key))
                    return false;
            }
        }
        return true;
    };
    if (!matches()) {
        QFile::remove(symbolsPath);
        return QStringLiteral("Uložená mapa neodpovídá náhledu XKB.");
    }
    if (!writeFile(registryFile.fileName(), registry.toByteArray())) {
        QFile::remove(symbolsPath);
        return QStringLiteral("Uživatelský katalog XKB nelze uložit.");
    }
    saved = candidate;
    return {};
}
