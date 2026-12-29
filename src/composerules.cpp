#include "composerules.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace {
const QByteArray beginMarker = "# BEGIN Cachy Keyboard Compose";
const QByteArray endMarker = "# END Cachy Keyboard Compose";

struct ComposeFile {
    QByteArray prefix;
    QByteArray suffix;
    QString rules;
};

QString readComposeFile(const QString &path, ComposeFile &source)
{
    QFile file(path);
    if (!file.exists()) {
        source.prefix = "include \"%L\"\n";
        return {};
    }
    if (!file.open(QIODevice::ReadOnly))
        return file.errorString();
    const auto text = file.readAll();
    if (file.error() != QFileDevice::NoError)
        return file.errorString();

    qsizetype start = -1;
    qsizetype rulesStart = -1;
    qsizetype rulesEnd = -1;
    qsizetype suffixStart = -1;
    for (qsizetype offset = 0; offset < text.size();) {
        const auto newline = text.indexOf('\n', offset);
        const auto end = newline < 0 ? text.size() : newline;
        auto line = text.sliced(offset, end - offset);
        if (line.endsWith('\r'))
            line.chop(1);
        if (line == beginMarker) {
            if (start >= 0)
                return QStringLiteral("Soubor obsahuje opakovaný blok pravidel Cachy Keyboard.");
            start = offset;
            rulesStart = end + 1;
        } else if (line == endMarker) {
            if (start < 0 || rulesEnd >= 0)
                return QStringLiteral("Soubor obsahuje neúplný blok pravidel Cachy Keyboard.");
            rulesEnd = offset;
            suffixStart = end + 1;
        }
        offset = end + 1;
    }
    if (start < 0) {
        source.prefix = text;
    } else {
        if (rulesEnd < 0)
            return QStringLiteral("Soubor obsahuje neúplný blok pravidel Cachy Keyboard.");
        source.prefix = text.first(start);
        source.rules = QString::fromUtf8(text.mid(rulesStart, rulesEnd - rulesStart)).trimmed();
        source.suffix = text.mid(suffixStart);
    }
    return {};
}

void captureDiagnostic(xkb_context *context, xkb_log_level level, const char *format, va_list arguments)
{
    auto *diagnostic = static_cast<QString *>(xkb_context_get_user_data(context));
    const auto message = QString::vasprintf(format, arguments);
    // Exact overrides are intentional, but prefix conflicts can disable other sequences.
    if (level != XKB_LOG_LEVEL_WARNING || !message.trimmed().endsWith("this compose sequence already exists; overriding"))
        *diagnostic += message;
}
}

QString userComposePath()
{
    const auto configFile = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/XCompose";
    const auto explicitFile = qEnvironmentVariable("XCOMPOSEFILE");
    const auto path = !explicitFile.isEmpty() ? explicitFile
        : QFileInfo::exists(configFile) ? configFile : QDir::homePath() + "/.XCompose";
    const QFileInfo target(path);
    return target.isSymLink() ? target.symLinkTarget() : target.absoluteFilePath();
}

QString readComposeRules(const QString &path, QString &rules)
{
    ComposeFile source;
    const auto error = readComposeFile(path, source);
    if (error.isEmpty())
        rules = source.rules;
    return error;
}

ComposeTable applyComposeRules(const QString &path, const QString &rules, const QByteArray &locale,
                               bool save, QString &error)
{
    ComposeTable empty(nullptr, xkb_compose_table_unref);
    error.clear();
    const auto block = rules.trimmed().toUtf8();
    if (block.contains(beginMarker) || block.contains(endMarker)
        || rules.contains(QRegularExpression("^\\s*include\\b", QRegularExpression::MultilineOption))) {
        error = QStringLiteral("Zadej sekvence Compose. Direktivu include nebo značky bloku sem nevkládej.");
        return empty;
    }

    QLockFile lock(path + ".cachy-keyboard.lock");
    if (save && (!QDir().mkpath(QFileInfo(path).absolutePath()) || !lock.tryLock())) {
        error = QStringLiteral("Soubor Compose nelze zamknout pro zápis.");
        return empty;
    }
    ComposeFile source;
    error = readComposeFile(path, source);
    if (!error.isEmpty())
        return empty;
    auto text = source.prefix + source.suffix;
    if (!block.isEmpty()) {
        if (!text.isEmpty() && !text.endsWith('\n'))
            text += '\n';
        text += beginMarker + '\n' + block + '\n' + endMarker + '\n';
    }

    const std::unique_ptr<xkb_context, decltype(&xkb_context_unref)> context(
        xkb_context_new(XKB_CONTEXT_NO_FLAGS), xkb_context_unref);
    if (!context) {
        error = QStringLiteral("Nelze načíst podporu Compose.");
        return empty;
    }
    QString diagnostics;
    xkb_context_set_log_level(context.get(), XKB_LOG_LEVEL_WARNING);
    xkb_context_set_user_data(context.get(), &diagnostics);
    xkb_context_set_log_fn(context.get(), captureDiagnostic);
    ComposeTable table(xkb_compose_table_new_from_buffer(context.get(), text.constData(), text.size(),
        locale.constData(), XKB_COMPOSE_FORMAT_TEXT_V1, XKB_COMPOSE_COMPILE_NO_FLAGS), xkb_compose_table_unref);
    xkb_context_set_log_fn(context.get(), nullptr);
    xkb_context_set_user_data(context.get(), nullptr);
    if (!table || !diagnostics.isEmpty()) {
        error = diagnostics.isEmpty() ? QStringLiteral("Pravidla Compose nelze načíst.") : diagnostics.trimmed();
        return empty;
    }
    if (save) {
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size() || !file.commit()) {
            error = file.errorString();
            return empty;
        }
    }
    return table;
}
