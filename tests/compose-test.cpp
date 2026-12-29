#include "../src/composerules.h"

#include <QFile>
#include <QTemporaryDir>

#include <cstdlib>
#include <iostream>

#define CHECK(condition) do { \
    if (!(condition)) { \
        std::cerr << "Failed at line " << __LINE__ << ": " #condition << '\n'; \
        return EXIT_FAILURE; \
    } \
} while (false)

namespace {
QString compose(xkb_compose_table *table, std::initializer_list<xkb_keysym_t> sequence)
{
    if (!table)
        return {};
    const std::unique_ptr<xkb_compose_state, decltype(&xkb_compose_state_unref)> state(
        xkb_compose_state_new(table, XKB_COMPOSE_STATE_NO_FLAGS), xkb_compose_state_unref);
    for (auto symbol : sequence)
        xkb_compose_state_feed(state.get(), symbol);
    char text[64]{};
    xkb_compose_state_get_utf8(state.get(), text, sizeof(text));
    return QString::fromUtf8(text);
}

QByteArray contents(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}
}

int main()
{
    QTemporaryDir directory;
    CHECK(directory.isValid());
    const auto path = directory.filePath("XCompose");
    qputenv("XCOMPOSEFILE", path.toUtf8());
    CHECK(userComposePath() == path);

    const QString rules = QStringLiteral("<dead_caron> <c> : \"vlastní\"\n<Multi_key> <c> <k> : \"✓\"");
    QString error;
    auto table = applyComposeRules(path, rules, "C.UTF-8", false, error);
    if (!error.isEmpty()) std::cerr << error.toStdString() << "\n";
    CHECK(table && error.isEmpty());
    CHECK(!QFile::exists(path));
    CHECK(compose(table.get(), {XKB_KEY_dead_caron, XKB_KEY_c}) == "vlastní");
    CHECK(compose(table.get(), {XKB_KEY_dead_acute, XKB_KEY_e}) == "é");
    CHECK(compose(table.get(), {XKB_KEY_Multi_key, XKB_KEY_c, XKB_KEY_k}) == "✓");

    const QByteArray original = "include \"%L\"\n# vlastní komentář\n<Multi_key> <z> <x> : \"existing\"\n";
    QFile file(path);
    CHECK(file.open(QIODevice::WriteOnly));
    CHECK(file.write(original) == original.size());
    file.close();

    table = applyComposeRules(path, rules, "C.UTF-8", true, error);
    if (!error.isEmpty()) std::cerr << error.toStdString() << "\n";
    CHECK(table && error.isEmpty());
    CHECK(compose(table.get(), {XKB_KEY_Multi_key, XKB_KEY_z, XKB_KEY_x}) == "existing");
    const auto saved = contents(path);
    CHECK(saved.startsWith(original));
    QString loaded;
    CHECK(readComposeRules(path, loaded).isEmpty());
    CHECK(loaded == rules);

    CHECK(!applyComposeRules(path, "<NonexistentKeysym> <c> : \"a\"", "C.UTF-8", true, error));
    CHECK(!error.isEmpty() && contents(path) == saved);
    CHECK(!applyComposeRules(path, "include \"%H/.XCompose\"", "C.UTF-8", true, error));
    CHECK(contents(path) == saved);

    table = applyComposeRules(path, {}, "C.UTF-8", true, error);
    CHECK(table && contents(path) == original);
    CHECK(compose(table.get(), {XKB_KEY_dead_caron, XKB_KEY_c}) == "č");

    CHECK(file.open(QIODevice::Append));
    CHECK(file.write("# BEGIN Cachy Keyboard Compose\n") > 0);
    file.close();
    CHECK(!readComposeRules(path, loaded).isEmpty());
    CHECK(!applyComposeRules(path, rules, "C.UTF-8", true, error));
    return EXIT_SUCCESS;
}
