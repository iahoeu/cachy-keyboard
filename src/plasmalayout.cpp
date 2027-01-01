#include "plasmalayout.h"
#include "language.h"

#include <KConfig>
#include <KConfigGroup>
#include <kconfig_version.h>
#include <QDBusArgument>
#include <QDBusInterface>
#include <QDBusReply>
#include <QElapsedTimer>
#include <QThread>

namespace {
QList<std::pair<QString, QString>> layoutList(QDBusInterface &plasma)
{
    const auto reply = plasma.call("getLayoutsList");
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
        return {};
    const auto layouts = qvariant_cast<QDBusArgument>(reply.arguments().front());
    layouts.beginArray();
    QList<std::pair<QString, QString>> result;
    while (!layouts.atEnd()) {
        QString shortName, label, fullName;
        layouts.beginStructure();
        layouts >> shortName >> label >> fullName;
        layouts.endStructure();
        result.append({shortName, fullName});
    }
    layouts.endArray();
    return result;
}

bool waitForLayout(const std::function<bool()> &ready)
{
    QElapsedTimer timer;
    timer.start();
    do {
        if (ready())
            return true;
        QThread::msleep(60);
    } while (timer.elapsed() < 1400);
    return false;
}
}

PlasmaLayoutResult applyPlasmaLayout(const Layout &saved, const Layout &source, std::optional<int> replaceIndex,
                                   const std::function<bool()> &confirm,
                                   const std::function<bool()> &defer, QString &error)
{
    const auto fail = [&error](const QString &message) {
        error = message;
        return PlasmaLayoutResult::Failed;
    };
    QDBusInterface plasma("org.kde.keyboard", "/Layouts", "org.kde.KeyboardLayouts");
    plasma.setTimeout(800);
    const QDBusReply<uint> previous = plasma.call("getLayout");
    if (!previous.isValid())
        return fail(L("Služba rozložení KDE není dostupná.",
            "The KDE layout service is not available."));

    const auto previousList = layoutList(plasma);
    if (previousList.isEmpty())
        return fail(L("Původní seznam rozložení KDE nelze načíst.",
            "The original KDE layout list cannot be read."));

    KConfig config("kxkbrc", KConfig::NoGlobals);
    auto group = config.group("Layout");
    const auto keys = {"Use", "LayoutList", "VariantList", "DisplayNames", "LayoutLoopCount"};
    QMap<QByteArray, QString> before;
    for (const auto *key : keys) {
        if (group.isEntryImmutable(key))
            return fail(L("Nastavení rozložení KDE je uzamčeno.",
                "The KDE layout settings are locked."));
        if (group.hasKey(key))
            before.insert(key, group.readEntry(key, QString()));
    }

    auto names = group.readEntry("LayoutList", QStringList{});
    auto variants = group.readEntry("VariantList", QStringList{});
    auto labels = group.readEntry("DisplayNames", QStringList{});
    const auto loopCount = group.readEntry("LayoutLoopCount", -1);
    const auto model = group.readEntry("Model", QStringLiteral("pc104")).toUtf8();
    const auto options = group.readEntry("ResetOldOptions", false)
        ? group.readEntry("Options", QString()).toUtf8() : qgetenv("XKB_DEFAULT_OPTIONS");
    if (options.contains('!'))
        return fail(L("KDE má volby navázané na pořadí rozložení. Uživatelská mapa je uložená; pořadí uprav v "
            "Nastavení systému.",
            "KDE has options tied to the order of layouts. The user keymap is saved; change the order in "
            "System Settings."));
    const int index = replaceIndex.value_or(0);
    if (replaceIndex && (!group.readEntry("Use", false) || index < 0 || index >= names.size()
                         || names[index] != source.name || variants.value(index) != source.variant
                         || previousList.size() != names.size() || previousList[index].first != source.name)) {
        return fail(L("Vybraná položka už neodpovídá nastavení KDE. Znovu ji načti.",
            "The selected entry no longer matches the KDE settings. Load it again."));
    }
    if (!replaceIndex && (names.isEmpty() || names == QStringList{QString()})) {
        // An imported map has no source layout to keep next to the new one.
        names = source.name.isEmpty() ? QStringList{} : QStringList{source.name};
        variants = {source.variant};
        labels.clear();
    }
    variants.resize(names.size());
    labels.resize(names.size());
    if (replaceIndex) {
        names[index] = saved.name;
        variants[index] = saved.variant;
    } else {
        names.prepend(saved.name);
        variants.prepend(saved.variant);
        labels.prepend(QString());
    }

    const auto layoutArg = names.join(',').toUtf8();
    const auto variantArg = variants.join(',').toUtf8();
    const xkb_rule_names rules{"evdev", model.constData(), layoutArg.constData(),
                               variantArg.constData(), options.constData()};
    const std::unique_ptr<xkb_context, decltype(&xkb_context_unref)> context(
        xkb_context_new(XKB_CONTEXT_NO_ENVIRONMENT_NAMES), xkb_context_unref);
    const KeymapPtr candidate(context ? xkb_keymap_new_from_names(context.get(), &rules, XKB_KEYMAP_COMPILE_NO_FLAGS) : nullptr);
    if (!candidate || xkb_keymap_num_layouts(candidate.get()) != names.size()
        || QString::fromUtf8(xkb_keymap_layout_get_name(candidate.get(), index)) != saved.description)
        return fail(L("Navržený seznam rozložení KDE nelze zkompilovat.",
            "The proposed KDE layout list cannot be compiled."));

    const auto sync = [&] {
#if KCONFIG_VERSION >= QT_VERSION_CHECK(6, 33, 0)
        return config.syncNow();
#else
        return config.sync();
#endif
    };
    const auto select = [&](uint index) {
        const QDBusReply<bool> switched = plasma.call("setLayout", index);
        if (!switched.isValid() || !switched.value())
            return false;
        const QDBusReply<uint> current = plasma.call("getLayout");
        return current.isValid() && current.value() == index;
    };
    const auto writeList = [&](const char *key, const QStringList &values, KConfig::WriteConfigFlags flags) {
        // KConfig encodes a list with one empty item as "\\0", which KWin takes for a variant name.
        if (values == QStringList{QString()})
            group.writeEntry(key, QString(), flags);
        else
            group.writeEntry(key, values, flags);
    };
    const auto write = [&](KConfig::WriteConfigFlags flags) {
        group.writeEntry("Use", true, flags);
        group.writeEntry("LayoutList", names, flags);
        writeList("VariantList", variants, flags);
        if (!replaceIndex) {
            writeList("DisplayNames", labels, flags);
            if (loopCount > 0)
                group.writeEntry("LayoutLoopCount", loopCount + 1, flags);
        }
        return sync();
    };
    const auto restore = [&] {
        for (const auto *key : keys) {
            if (before.contains(key))
                group.writeEntry(key, before.value(key), KConfig::Notify);
            else
                group.deleteEntry(key, KConfig::Notify);
        }
        if (!sync())
            return false;
        return waitForLayout([&] {
            return layoutList(plasma) == previousList && select(previous.value());
        });
    };

    if (!write(KConfig::Notify)) {
        const auto reverted = restore();
        return fail(reverted ? L("Nastavení KDE nelze zapsat.",
            "The KDE settings cannot be written.")
                             : L("Nastavení KDE nelze zapsat ani obnovit.",
                                 "The KDE settings can be neither written nor restored."));
    }
    if (waitForLayout([&] {
            return layoutList(plasma).value(index) == std::pair{saved.name, saved.description} && select(uint(index));
        })) {
        if (confirm()) {
            if (replaceIndex && previous.value() != uint(index) && !select(previous.value())) {
                return fail(restore() ? L("KDE nedokázalo přepnout zpět na dříve aktivní položku.",
                    "KDE could not switch back to the previously active entry.")
                                      : L("Původní nastavení KDE se nepodařilo obnovit.",
                                          "The original KDE settings could not be restored."));
            }
            return PlasmaLayoutResult::Active;
        }
        return restore() ? PlasmaLayoutResult::Restored
                         : fail(L("Původní nastavení KDE se nepodařilo obnovit.",
                             "The original KDE settings could not be restored."));
    }

    if (!restore())
        return fail(L("KDE rozložení nepotvrdilo a původní konfiguraci se nepodařilo obnovit.",
            "KDE did not confirm the layout and the original configuration could not be restored."));
    if (!defer())
        return PlasmaLayoutResult::Restored;
    config.reparseConfiguration();
    for (const auto *key : keys) {
        if (group.hasKey(key) != before.contains(key)
            || (group.hasKey(key) && group.readEntry(key, QString()) != before.value(key))) {
            return fail(L("Nastavení KDE se mezitím změnilo. Znovu načti vybranou položku.",
                "The KDE settings have changed in the meantime. Load the selected entry again."));
        }
    }
    if (write(KConfig::Normal))
        return PlasmaLayoutResult::Deferred;
    const auto reverted = restore();
    return fail(reverted ? L("Nastavení pro příští přihlášení nelze zapsat.",
        "The settings for the next login cannot be written.")
                         : L("Nastavení pro příští přihlášení nelze zapsat ani obnovit.",
                             "The settings for the next login can be neither written nor restored."));
}
