#include "userlayout.h"
#include "language.h"

#include <QDir>
#include <QDomDocument>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

#include <cstdlib>

namespace {
bool writeFile(const QString &path, const QByteArray &data)
{
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}

// Serialization drops redundant type entries, so only maps read from text compare equal to an import.
bool reloadAsText(KeyboardMap &map)
{
    const std::unique_ptr<char, decltype(&std::free)> text(
        xkb_keymap_get_as_string(map.base(), XKB_KEYMAP_FORMAT_TEXT_V1), std::free);
    return text && map.loadFile(text.get());
}
}

QString saveUserLayout(const KeyboardMap &map, const KeyboardMap::Changes &changes,
                       const Layout &source, const QString &name, const QString &model,
                       const QString &options, Layout &saved,
                       QStringList *systemKeys)
{
    const auto base = map.imported() ? Layout{"us", {}, {}} : source;
    const QRegularExpression identifier("^[a-zA-Z0-9_-]+$");
    if (name.trimmed().isEmpty() || name.contains(QRegularExpression("[\\x00-\\x1f]"))
        || !identifier.match(base.name).hasMatch()
        || (!base.variant.isEmpty() && !identifier.match(base.variant).hasMatch()))
        return L("Neplatný název rozložení nebo zdrojové varianty.",
            "Invalid name of the layout or the source variant.");

    const auto xdgConfig = qEnvironmentVariable("XDG_CONFIG_HOME");
    const auto configRoot = xdgConfig.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        : xdgConfig;
    const QDir root(configRoot + "/xkb");
    if (!root.mkpath("symbols") || !root.mkpath("rules"))
        return L("Adresář uživatelských rozložení nelze vytvořit.",
            "The user layout directory cannot be created.");
    QLockFile lock(root.filePath(".cachy-keyboard.lock"));
    if (!lock.tryLock())
        return L("Uživatelský katalog rozložení je právě používán.",
            "The user layout catalog is in use.");

    const auto id = "cachy_" + QUuid::createUuid().toString(QUuid::Id128).left(12);
    auto escapedName = name.trimmed().toUtf8();
    escapedName.replace("\\", "\\\\").replace("\"", "\\\"");
    auto include = base.name.toUtf8();
    if (!base.variant.isEmpty())
        include += "(" + base.variant.toUtf8() + ")";
    const auto expected = changes.isEmpty() ? KeymapPtr(xkb_keymap_ref(map.base())) : map.compile(changes);
    KeyboardMap reference;
    if (!expected || (map.imported() && (!reference.load(base, model, options) || !reloadAsText(reference))))
        return L("Zdroj rozložení nelze vytvořit.",
            "The layout source cannot be created.");
    const auto preamble = "    include \"" + include + "\"\n"
                          "    name[Group1] = \"" + escapedName + "\";\n";
    const auto symbols = map.imported() ? differingSymbols(expected.get(), reference.base(), preamble)
                                        : map.symbolsSource(changes, preamble);
    if (symbols.isEmpty())
        return L("Zdroj rozložení nelze vytvořit.",
            "The layout source cannot be created.");

    QDomDocument registry;
    QFile registryFile(root.filePath("rules/evdev.xml"));
    if (registryFile.exists()) {
        if (!registryFile.open(QIODevice::ReadOnly) || !registry.setContent(&registryFile)
            || registry.documentElement().tagName() != "xkbConfigRegistry")
            return L("Stávající uživatelský katalog XKB nelze načíst.",
                "The existing user XKB catalog cannot be read.");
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

    const auto definitions = map.imported() ? customTypes(expected.get()) : map.typeDefinitions(changes);
    const auto rulesPath = root.filePath("rules/evdev");
    const auto typesPath = root.filePath("types/cachy_keyboard_types");
    QByteArray oldRules;
    QByteArray oldTypes;
    const auto readExisting = [](const QString &path, QByteArray &contents) {
        QFile file(path);
        if (!file.exists())
            return true;
        if (!file.open(QIODevice::ReadOnly))
            return false;
        contents = file.readAll();
        return file.error() == QFileDevice::NoError;
    };
    bool wroteTypes = false;
    bool wroteRules = false;
    const auto rollbackTypes = [&] {
        const auto restore = [](const QString &path, const QByteArray &contents) {
            return contents.isNull() ? QFile::remove(path) : writeFile(path, contents);
        };
        bool restored = true;
        if (wroteRules)
            restored = restore(rulesPath, oldRules);
        if (wroteTypes)
            restored = restore(typesPath, oldTypes) && restored;
        return restored;
    };
    const auto saveFailure = [&](const QString &reason) {
        return rollbackTypes() ? reason : reason + L(" Původní pravidla XKB se nepodařilo obnovit.",
            " The original XKB rules could not be restored.");
    };
    if (!definitions.isEmpty()) {
        if (!root.mkpath("types") || !readExisting(rulesPath, oldRules) || !readExisting(typesPath, oldTypes))
            return L("Uživatelská pravidla XKB nelze načíst.",
                "The user XKB rules cannot be read.");
        const QByteArray prefix = "default xkb_types \"cachy_keyboard\" {\n";
        if (!oldTypes.isNull() && (!oldTypes.startsWith(prefix) || !oldTypes.endsWith("};\n")))
            return L("Soubor vlastních typů XKB má neznámý formát.",
                "The custom XKB types file has an unknown format.");
        const auto types = oldTypes.isNull() ? prefix : oldTypes.chopped(3);
        if (!types.contains(definitions)) {
            wroteTypes = writeFile(typesPath, types + definitions + "};\n");
            if (!wroteTypes)
                return L("Vlastní typy XKB nelze uložit.",
                    "The custom XKB types cannot be saved.");
        }
        const QByteArray rule = "! model = types\n  * = +cachy_keyboard_types\n";
        if (!oldRules.contains(rule)) {
            const QByteArray rules = oldRules.isNull() ? QByteArray("! include %S/evdev\n") : oldRules;
            wroteRules = writeFile(rulesPath, rules + "\n" + rule);
            if (!wroteRules)
                return saveFailure(L("Uživatelská pravidla XKB nelze uložit.",
                    "The user XKB rules cannot be saved."));
        }
    }

    const auto symbolsPath = root.filePath("symbols/" + id);
    if (!writeFile(symbolsPath, symbols))
        return saveFailure(L("Soubor symbolů XKB nelze uložit.",
            "The XKB symbols file cannot be saved."));

    KeyboardMap check;
    QStringList overridden;
    const Layout candidate{id, {}, name.trimmed()};
    const auto matches = [&] {
        if (!check.load(candidate, model, options) || (map.imported() && !reloadAsText(check))
            || xkb_keymap_num_layouts(check.base()) != 1
            || QString::fromUtf8(xkb_keymap_layout_get_name(check.base(), 0)) != candidate.description)
            return false;
        for (auto code = xkb_keymap_min_keycode(expected.get()); code <= xkb_keymap_max_keycode(expected.get()); ++code) {
            if (const char *key = xkb_keymap_key_get_name(expected.get(), code)) {
                const auto levels = keyLevels(check.base(), key);
                if (keyLevels(expected.get(), key) == levels)
                    continue;
                // XKB rules apply media keys and options after the layout, so the system version wins.
                if (!map.imported() || levels != keyLevels(reference.base(), key))
                    return false;
                overridden.append(QString::fromLatin1(key));
            }
        }
        return true;
    };
    if (!matches()) {
        QFile::remove(symbolsPath);
        return saveFailure(L("Uložená mapa neodpovídá náhledu XKB.",
            "The saved keymap does not match the XKB preview."));
    }
    if (!writeFile(registryFile.fileName(), registry.toByteArray())) {
        QFile::remove(symbolsPath);
        return saveFailure(L("Uživatelský katalog XKB nelze uložit.",
            "The user XKB catalog cannot be saved."));
    }
    saved = candidate;
    if (systemKeys)
        *systemKeys = overridden;
    return {};
}
