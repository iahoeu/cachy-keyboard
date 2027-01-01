#include "composerules.h"
#include "keycap.h"
#include "keymap.h"
#include "language.h"
#include "theme.h"
#ifndef Q_OS_WIN
#include "plasmalayout.h"

#include <KConfig>
#include <KConfigGroup>
#include <QDBusInterface>
#include <QDBusReply>
#endif
#include "userlayout.h"
#include "winlayout.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QCollator>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QPair>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QSet>
#include <QSettings>
#include <QSignalBlocker>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>
#include <QTextCursor>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>
#include <xkbcommon/xkbcommon-compose.h>

#include <algorithm>
#include <clocale>
#include <cstdlib>
#include <memory>
#include <optional>
#include <utility>

namespace {
struct Key {
    const char *name;
    int width = 4;
    int height = 1;
};

constexpr int fullKeyboardWidth = 96;
constexpr int tklKeyboardWidth = 76;
constexpr int numpadStart = 80;

const QList<QList<Key>> isoKeyboard{
    {{"ESC"}, {nullptr, 4}, {"FK01"}, {"FK02"}, {"FK03"}, {"FK04"}, {nullptr, 2},
     {"FK05"}, {"FK06"}, {"FK07"}, {"FK08"}, {nullptr, 2}, {"FK09"}, {"FK10"}, {"FK11"}, {"FK12"},
     {nullptr, 4}, {"PRSC"}, {"SCLK"}, {"PAUS"}},
    {{"TLDE"}, {"AE01"}, {"AE02"}, {"AE03"}, {"AE04"}, {"AE05"}, {"AE06"}, {"AE07"},
     {"AE08"}, {"AE09"}, {"AE10"}, {"AE11"}, {"AE12"}, {"BKSP", 8},
     {nullptr, 4}, {"INS"}, {"HOME"}, {"PGUP"}, {nullptr, 4}, {"NMLK"}, {"KPDV"}, {"KPMU"}, {"KPSU"}},
    {{"TAB", 6}, {"AD01"}, {"AD02"}, {"AD03"}, {"AD04"}, {"AD05"}, {"AD06"}, {"AD07"},
     {"AD08"}, {"AD09"}, {"AD10"}, {"AD11"}, {"AD12"}, {"RTRN", 6, 2},
     {nullptr, 4}, {"DELE"}, {"END"}, {"PGDN"}, {nullptr, 4}, {"KP7"}, {"KP8"}, {"KP9"}, {"KPAD", 4, 2}},
    {{"CAPS", 7}, {"AC01"}, {"AC02"}, {"AC03"}, {"AC04"}, {"AC05"}, {"AC06"}, {"AC07"},
     {"AC08"}, {"AC09"}, {"AC10"}, {"AC11"}, {"BKSL"}, {nullptr, 25}, {"KP4"}, {"KP5"}, {"KP6"}},
    {{"LFSH", 5}, {"LSGT"}, {"AB01"}, {"AB02"}, {"AB03"}, {"AB04"}, {"AB05"}, {"AB06"},
     {"AB07"}, {"AB08"}, {"AB09"}, {"AB10"}, {"RTSH", 11},
     {nullptr, 8}, {"UP"}, {nullptr, 8}, {"KP1"}, {"KP2"}, {"KP3"}, {"KPEN", 4, 2}},
    {{"LCTL", 5}, {"LWIN", 5}, {"LALT", 5}, {"SPCE", 25}, {"RALT", 5}, {"RWIN", 5},
     {"COMP", 5}, {"RCTL", 5}, {nullptr, 4}, {"LEFT"}, {"DOWN"}, {"RGHT"},
     {nullptr, 4}, {"KP0", 8}, {"KPDL"}},
};

const QList<QList<Key>> ansiMiddleRows{
    {{"TAB", 6}, {"AD01"}, {"AD02"}, {"AD03"}, {"AD04"}, {"AD05"}, {"AD06"}, {"AD07"},
     {"AD08"}, {"AD09"}, {"AD10"}, {"AD11"}, {"AD12"}, {"BKSL", 6},
     {nullptr, 4}, {"DELE"}, {"END"}, {"PGDN"}, {nullptr, 4}, {"KP7"}, {"KP8"}, {"KP9"}, {"KPAD", 4, 2}},
    {{"CAPS", 7}, {"AC01"}, {"AC02"}, {"AC03"}, {"AC04"}, {"AC05"}, {"AC06"}, {"AC07"},
     {"AC08"}, {"AC09"}, {"AC10"}, {"AC11"}, {"RTRN", 9}, {nullptr, 20}, {"KP4"}, {"KP5"}, {"KP6"}},
    {{"LFSH", 9}, {"AB01"}, {"AB02"}, {"AB03"}, {"AB04"}, {"AB05"}, {"AB06"},
     {"AB07"}, {"AB08"}, {"AB09"}, {"AB10"}, {"RTSH", 11},
     {nullptr, 8}, {"UP"}, {nullptr, 8}, {"KP1"}, {"KP2"}, {"KP3"}, {"KPEN", 4, 2}},
};

bool isModifierOrSystemKey(const QByteArray &name)
{
    static const QSet<QByteArray> keys{
        "ESC",  "FK01", "FK02", "FK03", "FK04", "FK05", "FK06", "FK07", "FK08", "FK09", "FK10", "FK11", "FK12",
        "PRSC", "SCLK", "PAUS", "BKSP", "INS",  "HOME", "PGUP", "TAB",  "RTRN", "DELE", "END",  "PGDN", "CAPS",
        "LFSH", "RTSH", "UP",   "LCTL", "LWIN", "LALT", "SPCE", "RALT", "RWIN", "COMP", "RCTL", "LEFT", "DOWN",
        "RGHT", "NMLK", "KPEN",
    };
    return keys.contains(name);
}

bool isDeadKeysym(xkb_keysym_t symbol)
{
    return symbol >= XKB_KEY_dead_grave && symbol <= XKB_KEY_dead_greek;
}

QString deadKeyGlyph(xkb_keysym_t symbol)
{
    static const QMap<xkb_keysym_t, QString> deadGlyphs{
        {XKB_KEY_dead_grave, QStringLiteral("`")},
        {XKB_KEY_dead_acute, QStringLiteral("´")},
        {XKB_KEY_dead_circumflex, QStringLiteral("^")},
        {XKB_KEY_dead_tilde, QStringLiteral("~")},
        {XKB_KEY_dead_macron, QStringLiteral("¯")},
        {XKB_KEY_dead_breve, QStringLiteral("˘")},
        {XKB_KEY_dead_abovedot, QStringLiteral("˙")},
        {XKB_KEY_dead_diaeresis, QStringLiteral("¨")},
        {XKB_KEY_dead_abovering, QStringLiteral("°")},
        {XKB_KEY_dead_doubleacute, QStringLiteral("˝")},
        {XKB_KEY_dead_caron, QStringLiteral("ˇ")},
        {XKB_KEY_dead_cedilla, QStringLiteral("¸")},
        {XKB_KEY_dead_ogonek, QStringLiteral("˛")},
        {XKB_KEY_dead_iota, QStringLiteral("ͺ")},
        {XKB_KEY_dead_belowdot, QStringLiteral(".")},
        {XKB_KEY_dead_hook, QStringLiteral("̉")},
        {XKB_KEY_dead_horn, QStringLiteral("̛")},
        {XKB_KEY_dead_stroke, QStringLiteral("/")},
        {XKB_KEY_dead_abovecomma, QStringLiteral("ʼ")},
        {XKB_KEY_dead_belowcomma, QStringLiteral(",")},
        {XKB_KEY_dead_currency, QStringLiteral("¤")},
    };
    const auto it = deadGlyphs.constFind(symbol);
    return it == deadGlyphs.cend() ? QStringLiteral("◌") : it.value();
}

QString keyboardLabel(xkb_keysym_t symbol)
{
    if (isDeadKeysym(symbol))
        return deadKeyGlyph(symbol);
    if (symbol == XKB_KEY_space)
        return L("Mezerník", "Space");
    static const QMap<xkb_keysym_t, QString> legends{
        {XKB_KEY_Escape, QStringLiteral("Esc")},
        {XKB_KEY_Insert, QStringLiteral("Ins")},
        {XKB_KEY_Delete, QStringLiteral("Del")},
        {XKB_KEY_Page_Up, QStringLiteral("PgUp")},
        {XKB_KEY_Page_Down, QStringLiteral("PgDn")},
        {XKB_KEY_Left, QStringLiteral("←")},
        {XKB_KEY_Right, QStringLiteral("→")},
        {XKB_KEY_Up, QStringLiteral("↑")},
        {XKB_KEY_Down, QStringLiteral("↓")},
        {XKB_KEY_Return, QStringLiteral("Enter ↵")},
        {XKB_KEY_KP_Enter, QStringLiteral("Enter")},
        {XKB_KEY_BackSpace, QStringLiteral("⌫ Back")},
        {XKB_KEY_Control_L, QStringLiteral("Ctrl")},
        {XKB_KEY_Control_R, QStringLiteral("Ctrl")},
        {XKB_KEY_Alt_L, QStringLiteral("Alt")},
        {XKB_KEY_Alt_R, QStringLiteral("Alt")},
        {XKB_KEY_Meta_L, QStringLiteral("Alt")},
        {XKB_KEY_Meta_R, QStringLiteral("Alt")},
        {XKB_KEY_Super_L, QStringLiteral("Super")},
        {XKB_KEY_Super_R, QStringLiteral("Super")},
        {XKB_KEY_Menu, QStringLiteral("Menu")},
        {XKB_KEY_ISO_Level3_Shift, QStringLiteral("AltGr")},
        {XKB_KEY_Mode_switch, QStringLiteral("AltGr")},
        {XKB_KEY_Shift_L, QStringLiteral("Shift")},
        {XKB_KEY_Shift_R, QStringLiteral("Shift")},
        {XKB_KEY_Caps_Lock, QStringLiteral("Caps")},
        {XKB_KEY_Num_Lock, QStringLiteral("Num")},
        {XKB_KEY_Scroll_Lock, QStringLiteral("ScrLk")},
        {XKB_KEY_Print, QStringLiteral("PrtSc")},
        {XKB_KEY_Pause, QStringLiteral("Pause")},
        {XKB_KEY_Tab, QStringLiteral("Tab")},
        {XKB_KEY_ISO_Left_Tab, QStringLiteral("Tab")},
        {XKB_KEY_Multi_key, QStringLiteral("Compose")},
        {XKB_KEY_KP_Home, QStringLiteral("7")},
        {XKB_KEY_KP_Up, QStringLiteral("8")},
        {XKB_KEY_KP_Page_Up, QStringLiteral("9")},
        {XKB_KEY_KP_Left, QStringLiteral("4")},
        {XKB_KEY_KP_Begin, QStringLiteral("5")},
        {XKB_KEY_KP_Right, QStringLiteral("6")},
        {XKB_KEY_KP_End, QStringLiteral("1")},
        {XKB_KEY_KP_Down, QStringLiteral("2")},
        {XKB_KEY_KP_Page_Down, QStringLiteral("3")},
        {XKB_KEY_KP_Insert, QStringLiteral("0")},
        {XKB_KEY_KP_Delete, QStringLiteral(".")},
    };
    const auto legend = legends.constFind(symbol);
    return legend == legends.cend() ? symbolLabel(symbol) : legend.value();
}

QString compactGlyph(const QList<xkb_keysym_t> &symbols)
{
    if (symbols.isEmpty())
        return {};
    if (symbols.size() == 1)
        return keyboardLabel(symbols.front());
    QStringList parts;
    for (auto sym : symbols)
        parts.append(keyboardLabel(sym));
    return parts.join(' ');
}

QStringList displaySymbols(const QList<xkb_keysym_t> &symbols)
{
    QStringList names;
    for (auto symbol : symbols)
        names.append(QString::fromLatin1(symbolName(symbol)));
    return names;
}

QString friendlyModifierToken(const QString &token)
{
    if (token == L("Bez modifikátoru", "No modifier"))
        return L("Základní", "Base");
    if (token == QStringLiteral("Mod5") || token == QStringLiteral("LevelThree"))
        return QStringLiteral("AltGr");
    if (token == QStringLiteral("Mod1"))
        return QStringLiteral("Alt");
    if (token == QStringLiteral("Mod2"))
        return QStringLiteral("Num");
    if (token == QStringLiteral("Mod4"))
        return QStringLiteral("Super");
    if (token == QStringLiteral("Control"))
        return QStringLiteral("Ctrl");
    if (token == QStringLiteral("Lock"))
        return QStringLiteral("Caps");
    return token;
}

QStringList modifierPillsForLevel(const QString &rawModifiers)
{
    const auto firstVariant = rawModifiers.split(QStringLiteral(" / ")).first().trimmed();
    if (firstVariant == L("Bez modifikátoru", "No modifier"))
        return {L("Základní", "Base")};
    QStringList pills;
    for (const auto &part : firstVariant.split('+'))
        pills.append(friendlyModifierToken(part.trimmed()));
    return pills;
}

QString czechChangesText(int count)
{
    if (count == 1)
        return L("1 změna", "1 change");
    if (count >= 2 && count <= 4)
        return L("%1 změny", "%1 changes").arg(count);
    return L("%1 změn", "%1 changes").arg(count);
}

QSettings appSettings()
{
#ifdef Q_OS_WIN
    return QSettings(QCoreApplication::applicationDirPath() + "/iaho-keyboard-tool.ini", QSettings::IniFormat);
#else
    return QSettings("IahoKeyboardTool", "IahoKeyboardTool");
#endif
}

// Takes over the settings saved before the rename. That version was only in Czech.
void migrateSettings()
{
    auto settings = appSettings();
    if (!settings.allKeys().isEmpty())
        return;
#ifdef Q_OS_WIN
    const QSettings old(QCoreApplication::applicationDirPath() + "/cachy-keyboard.ini", QSettings::IniFormat);
#else
    const QSettings old("CachyKeyboard", "CachyKeyboard");
#endif
    const auto keys = old.allKeys();
    for (const auto &key : keys)
        settings.setValue(key, old.value(key));
    if (!keys.isEmpty())
        settings.setValue("language", "cs");
}

bool useEnglish()
{
    const auto language = appSettings().value("language", "system").toString();
    if (language != "system")
        return language != "cs";
    return !QLocale::system().uiLanguages().value(0).startsWith("cs");
}

// Exit code that opens the window again in the newly selected language.
constexpr int restartCode = 1000;

xkb_keycode_t xkbKeyCode(const QKeyEvent *event)
{
#ifndef Q_OS_WIN
    return event->nativeScanCode();
#else
    const quint32 raw = event->nativeScanCode();
    return windowsScanCodeToXkb(raw & 0xFF, (raw & 0x100) != 0);
#endif
}

QLabel *makeDot(const QColor &color, int size = 7, QWidget *parent = nullptr)
{
    auto *dot = new QLabel(parent);
    dot->setFixedSize(size, size);
    dot->setStyleSheet(QStringLiteral("background-color: %1; border-radius: %2px;")
                           .arg(color.name())
                           .arg(size / 2));
    return dot;
}

class Editor : public QWidget {
    enum class SaveAction { Install, Primary, Replace };
    static constexpr int FileMapRole = Qt::UserRole + 1;
    static constexpr int WindowsDllRole = Qt::UserRole + 2;
    // Windows layout identifier of an entry from the Windows input list.
    static constexpr int KlidRole = Qt::UserRole + 3;
    // The entry was installed by this program and can be replaced or uninstalled.
    static constexpr int CachyLayoutRole = Qt::UserRole + 4;

public:
    Editor()
    {
        setObjectName("editorRoot");
        setWindowTitle("Iaho Keyboard Tool");
        qApp->installEventFilter(this);

        themeMode_ = themeModeFromString(appSettings().value("themeMode", "system").toString());
        theme_ = resolveTheme(themeMode_);

        auto *root = new QVBoxLayout(this);
        root->setContentsMargins(0, 0, 0, 0);
        root->setSpacing(0);

        // --- 1. Unified Top Toolbar ---
        auto *toolbarBar = new QFrame;
        toolbarBar->setObjectName("toolbarBar");
        auto *toolbar = new QHBoxLayout(toolbarBar);
        toolbar->setContentsMargins(14, 10, 14, 10);
        toolbar->setSpacing(8);

        layoutsBox_.setMinimumWidth(240);
        layoutsBox_.setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        layoutsBox_.setToolTip(L("Vybrané rozložení klávesnice", "Selected keyboard layout"));
        toolbar->addWidget(&layoutsBox_, 1);

        dirtyBadge_.setObjectName("dirtyBadge");
        dirtyBadge_.hide();
        toolbar->addWidget(&dirtyBadge_);

        shapeBox_.addItem(L("ISO · plná", "ISO · full"), "iso-full");
        shapeBox_.addItem("ISO · TKL", "iso-tkl");
        shapeBox_.addItem(L("ANSI · plná", "ANSI · full"), "ansi-full");
        shapeBox_.addItem("ANSI · TKL", "ansi-tkl");
        const auto preferredShape = appSettings().value("keyboardShape", "iso-full");
        shapeBox_.setCurrentIndex(qMax(0, shapeBox_.findData(preferredShape)));
        shapeBox_.setToolTip(L("Fyzický tvar klávesnice", "Physical keyboard shape"));
        toolbar->addWidget(&shapeBox_);

        auto *fileButton = new QToolButton;
        fileButton->setText(L("Soubor ▾", "File ▾"));
        fileButton->setPopupMode(QToolButton::InstantPopup);
        auto *fileMenu = new QMenu(fileButton);
        auto *openAction = fileMenu->addAction(L("Otevřít mapu XKB…", "Open XKB keymap…"));
        auto *exportXkbAction = fileMenu->addAction(L("Exportovat mapu XKB…", "Export XKB keymap…"));
        auto *exportKlcAction = fileMenu->addAction(L("Exportovat pro Windows (.klc)…", "Export for Windows (.klc)…"));
        fileButton->setMenu(fileMenu);
        toolbar->addWidget(fileButton);

#ifdef Q_OS_WIN
        winActivateButton_.setObjectName("portableButton");
        winActivateButton_.setToolTip(L("Dočasně aktivovat upravené rozložení v celém systému Windows",
            "Temporarily use the edited layout in all of Windows"));
        toolbar->addWidget(&winActivateButton_);

        winInstallButton_.setObjectName("primaryButton");
        toolbar->addWidget(&winInstallButton_);
#else
        activateButton_.setObjectName("primaryButton");
        activateButton_.setText(L("Nastavit v KDE…", "Set in KDE…"));
        toolbar->addWidget(&activateButton_);
#endif

        auto *moreButton = new QToolButton;
        moreButton->setObjectName("ghostButton");
        moreButton->setText("⋯");
        moreButton->setToolTip(L("Další akce a nastavení motivu", "More actions and appearance"));
        moreButton->setPopupMode(QToolButton::InstantPopup);
        auto *moreMenu = new QMenu(moreButton);
#ifdef Q_OS_WIN
        winUninstallAction_ = moreMenu->addAction(L("Odinstalovat z Windows", "Uninstall from Windows"));
        connect(winUninstallAction_, &QAction::triggered, this, [this] { uninstallFromWindows(); });
#else
        installAction_ = moreMenu->addAction(L("Uložit nové rozložení…", "Save as new layout…"));
        replaceAction_ = moreMenu->addAction(L("Nahradit vybrané rozložení v KDE…",
            "Replace selected layout in KDE…"));
        connect(installAction_, &QAction::triggered, this, [this] { saveLayout(SaveAction::Install); });
        connect(replaceAction_, &QAction::triggered, this, [this] { saveLayout(SaveAction::Replace); });
#endif
        moreMenu->addSeparator();
        resetAllAction_ = moreMenu->addAction(L("Vrátit všechny změny", "Revert all changes"));
        resetAllAction_->setEnabled(false);
        connect(resetAllAction_, &QAction::triggered, this, [this] { resetAllChanges(); });

        moreMenu->addSeparator();
        auto *themeMenu = moreMenu->addMenu(L("Motiv vzhledu", "Theme"));
        auto *themeGroup = new QActionGroup(themeMenu);
        themeGroup->setExclusive(true);
        const QList<QPair<QString, ThemeMode>> themeOptions{
            {L("Podle systému", "Follow system"), ThemeMode::System},
            {L("Tmavý (Iaho)", "Dark (Iaho)"), ThemeMode::Dark},
            {L("Světlý (Iaho)", "Light (Iaho)"), ThemeMode::Light},
        };
        for (const auto &opt : themeOptions) {
            auto *act = themeMenu->addAction(opt.first);
            act->setCheckable(true);
            act->setChecked(themeMode_ == opt.second);
            themeGroup->addAction(act);
            connect(act, &QAction::triggered, this, [this, mode = opt.second] { setThemeMode(mode); });
        }

        auto *languageMenu = moreMenu->addMenu("Jazyk / Language");
        auto *languageGroup = new QActionGroup(languageMenu);
        const auto language = appSettings().value("language", "system").toString();
        const QList<QPair<QString, QString>> languageOptions{
            {L("Podle systému", "Follow system"), "system"}, {"Čeština", "cs"}, {"English", "en"}};
        for (const auto &opt : languageOptions) {
            auto *act = languageMenu->addAction(opt.first);
            act->setCheckable(true);
            act->setChecked(language == opt.second);
            act->setData(opt.second);
            languageGroup->addAction(act);
        }
        connect(languageGroup, &QActionGroup::triggered, this, [this, languageGroup, language](QAction *chosen) {
            if (chosen->data() == language)
                return;
            if (!changes_.isEmpty()
                && QMessageBox::question(this, L("Rozpracované úpravy", "Unsaved edits"),
                       L("Změnit jazyk a zahodit rozpracované úpravy?", "Change the language and discard the unsaved edits?"),
                       QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
                for (auto *act : languageGroup->actions())
                    act->setChecked(act->data() == language);
                return;
            }
            appSettings().setValue("language", chosen->data());
            QCoreApplication::exit(restartCode);
        });
        moreButton->setMenu(moreMenu);
        toolbar->addWidget(moreButton);

        root->addWidget(toolbarBar);

        // --- 2. Interactive Keyboard Stage ---
        auto *stageFrame = new QFrame;
        stageFrame->setObjectName("stageFrame");
        auto *stageLayout = new QVBoxLayout(stageFrame);
        stageLayout->setContentsMargins(14, 10, 14, 12);
        stageLayout->setSpacing(8);

        auto *stageBar = new QHBoxLayout;
        stageBar->setContentsMargins(0, 0, 0, 0);
        stageBar->setSpacing(10);

        auto *layerBox = new QFrame;
        layerBox->setObjectName("segmentedBox");
        auto *layerLayout = new QHBoxLayout(layerBox);
        layerLayout->setContentsMargins(3, 3, 3, 3);
        layerLayout->setSpacing(2);
        auto *layerGroup = new QButtonGroup(this);
        layerGroup->setExclusive(true);
        const QStringList layerNames{L("Základní", "Base"), "Shift", "AltGr", "Shift + AltGr"};
        for (int i = 0; i < layerNames.size(); ++i) {
            auto *btn = new QPushButton(layerNames[i]);
            btn->setObjectName("layerTab");
            btn->setCheckable(true);
            btn->setChecked(i == 0);
            btn->setCursor(Qt::PointingHandCursor);
            layerGroup->addButton(btn, i);
            layerLayout->addWidget(btn);
            layerButtons_.append(btn);
        }
        connect(layerGroup, &QButtonGroup::idClicked, this, [this](int id) {
            previewLayer_ = id;
            refreshKeyLabels();
            showLevels();
        });
        stageBar->addWidget(layerBox);
        stageBar->addStretch();

        // Compact legend
        auto *legendLayout = new QHBoxLayout;
        legendLayout->setSpacing(12);
        legendSelectedSwatch_ = new QLabel;
        legendSelectedSwatch_->setFixedSize(10, 10);
        legendDirtyDot_ = makeDot(theme_.dirty, 7);
        legendDeadDot_ = makeDot(theme_.dead, 7);
        const auto addLegend = [&](QWidget *marker, const QString &text) {
            auto *item = new QHBoxLayout;
            item->setSpacing(5);
            item->addWidget(marker);
            auto *lbl = new QLabel(text);
            lbl->setObjectName("mutedLabel");
            item->addWidget(lbl);
            legendLayout->addLayout(item);
        };
        addLegend(legendSelectedSwatch_, L("Vybraná", "Selected"));
        addLegend(legendDirtyDot_, L("Upravená", "Edited"));
        addLegend(legendDeadDot_, L("Mrtvá", "Dead"));
        stageBar->addLayout(legendLayout);

        stageLayout->addLayout(stageBar);

        kbChassis_.setObjectName("kbChassis");
        stageLayout->addWidget(&kbChassis_);
        root->addWidget(stageFrame);

        // --- 3. Lower 2-Column Workspace (Inspector + Live Playground) ---
        auto *workspaceFrame = new QFrame;
        workspaceFrame->setObjectName("workspaceFrame");
        auto *workspace = new QHBoxLayout(workspaceFrame);
        workspace->setContentsMargins(14, 12, 14, 12);
        workspace->setSpacing(12);

        // Left: Key Inspector Card
        auto *inspectorCard = new QFrame;
        inspectorCard->setObjectName("cardPanel");
        auto *inspLayout = new QVBoxLayout(inspectorCard);
        inspLayout->setContentsMargins(12, 12, 12, 12);
        inspLayout->setSpacing(10);

        auto *inspHeader = new QHBoxLayout;
        inspHeader->setSpacing(10);
        miniKeycap_.setObjectName("miniKeycap");
        miniKeycap_.setFixedSize(38, 38);
        miniKeycap_.setAlignment(Qt::AlignCenter);
        inspHeader->addWidget(&miniKeycap_);

        auto *inspTitleCol = new QVBoxLayout;
        inspTitleCol->setSpacing(2);
        auto *inspTitleRow = new QHBoxLayout;
        inspTitleRow->setSpacing(6);
        auto *keyTitle = new QLabel(L("Klávesa", "Key"));
        keyTitle->setObjectName("panelTitle");
        keysBox_.setMinimumWidth(88);
        keysBox_.setMaximumWidth(116);
        keysBox_.setToolTip(L("Vybrat libovolnou klávesu podle kódu XKB",
            "Select any key by its XKB code"));
        inspTitleRow->addWidget(keyTitle);
        inspTitleRow->addWidget(&keysBox_);
        inspTitleRow->addStretch();
        inspTitleCol->addLayout(inspTitleRow);

        keyMetaLabel_.setObjectName("mutedLabel");
        inspTitleCol->addWidget(&keyMetaLabel_);
        inspHeader->addLayout(inspTitleCol, 1);

        auto *roleButton = new QPushButton("Role…");
        roleButton->setObjectName("smallButton");
        roleButton->setToolTip(L("Nastavit roli modifikátoru pro tuto klávesu",
            "Set the modifier role of this key"));
        auto *comboButton = new QPushButton(L("+ Kombinace", "+ Combination"));
        comboButton->setObjectName("smallButton");
        comboButton->setToolTip(L("Přidat vlastní kombinaci modifikátorů",
            "Add a custom modifier combination"));
        resetKeyButton_.setObjectName("ghostButton");
        resetKeyButton_.setText("↺");
        resetKeyButton_.setFixedSize(28, 28);
        resetKeyButton_.setToolTip(L("Vrátit tuto klávesu na výchozí mapování",
            "Restore the default mapping of this key"));
        resetKeyButton_.hide();
        inspHeader->addWidget(roleButton);
        inspHeader->addWidget(comboButton);
        inspHeader->addWidget(&resetKeyButton_);
        inspLayout->addLayout(inspHeader);

        levelsScroll_.setObjectName("levelsScroll");
        levelsScroll_.setWidgetResizable(true);
        levelsScroll_.setFrameShape(QFrame::NoFrame);
        levelsContainer_ = new QWidget;
        levelsLayout_ = new QVBoxLayout(levelsContainer_);
        levelsLayout_->setContentsMargins(0, 0, 2, 0);
        levelsLayout_->setSpacing(6);
        levelsLayout_->addStretch();
        levelsScroll_.setWidget(levelsContainer_);
        inspLayout->addWidget(&levelsScroll_, 1);

        workspace->addWidget(inspectorCard, 14);

        // Right: Live Playground Card
        auto *playgroundCard = new QFrame;
        playgroundCard->setObjectName("cardPanel");
        auto *pgLayout = new QVBoxLayout(playgroundCard);
        pgLayout->setContentsMargins(12, 12, 12, 12);
        pgLayout->setSpacing(10);

        auto *pgHeader = new QHBoxLayout;
        pgHeader->setSpacing(8);
        auto *pgTitleCol = new QVBoxLayout;
        pgTitleCol->setSpacing(2);
        auto *pgTitle = new QLabel(L("Zkouška rozložení", "Layout test"));
        pgTitle->setObjectName("panelTitle");
        auto *pgSub = new QLabel(L("Piš fyzickou klávesnicí nebo klikni ▶ u úrovně",
            "Type on your keyboard or click ▶ next to a level"));
        pgSub->setObjectName("mutedLabel");
        pgTitleCol->addWidget(pgTitle);
        pgTitleCol->addWidget(pgSub);
        pgHeader->addLayout(pgTitleCol, 1);

        auto *clearButton = new QPushButton(L("Vymazat", "Clear"));
        clearButton->setObjectName("ghostButton");
        pgHeader->addWidget(clearButton, 0, Qt::AlignTop);
        pgLayout->addLayout(pgHeader);

        preview_.setPlaceholderText(L("Piš sem fyzickou klávesnicí a vyzkoušej upravené znaky i Compose…",
            "Type here to try the edited characters and Compose…"));
        preview_.setAttribute(Qt::WA_InputMethodEnabled, false);
        preview_.setMinimumHeight(96);
        pgLayout->addWidget(&preview_, 1);

        auto *traceCard = new QFrame;
        traceCard->setObjectName("traceCard");
        auto *traceLayout = new QHBoxLayout(traceCard);
        traceLayout->setContentsMargins(10, 7, 10, 7);
        auto *traceTitle = new QLabel(L("Poslední vstup", "Last input"));
        traceTitle->setObjectName("mutedLabel");
        lastTraceLabel_.setObjectName("traceMono");
        lastTraceLabel_.setText("—");
        lastTraceLabel_.setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        traceLayout->addWidget(traceTitle);
        traceLayout->addWidget(&lastTraceLabel_, 1);
        pgLayout->addWidget(traceCard);

        auto *composeRow = new QHBoxLayout;
        composeStatusLabel_.setObjectName("mutedLabel");
        composeStatusLabel_.setText(L("Compose: připraveno", "Compose: ready"));
        auto *composeButton = new QPushButton(L("Pravidla Compose…", "Compose rules…"));
        composeButton->setObjectName("smallButton");
        composeRow->addWidget(&composeStatusLabel_, 1);
        composeRow->addWidget(composeButton);
        pgLayout->addLayout(composeRow);

        workspace->addWidget(playgroundCard, 10);
        root->addWidget(workspaceFrame, 1);

        // --- 4. Native Status Bar ---
        auto *statusBarFrame = new QFrame;
        statusBarFrame->setObjectName("statusBarFrame");
        auto *statusLayout = new QHBoxLayout(statusBarFrame);
        statusLayout->setContentsMargins(14, 6, 14, 6);
        statusLayout->setSpacing(8);
        statusDot_ = makeDot(theme_.activeDot, 7);
        status_.setObjectName("mutedLabel");
        contextInfoLabel_.setObjectName("mutedLabel");
        statusLayout->addWidget(statusDot_);
        statusLayout->addWidget(&status_, 1);
        statusLayout->addWidget(&contextInfoLabel_);
        root->addWidget(statusBarFrame);

        // --- Setup Compose ---
#ifdef Q_OS_WIN
        const auto bcp47 = QLocale::system().name(); // e.g. "cs_CZ"
        composeLocale_ = (bcp47.isEmpty() ? QStringLiteral("en_US") : bcp47).toUtf8() + ".UTF-8";
        contextInfoLabel_.setText("Windows DLL · " + QString::fromUtf8(composeLocale_));
#else
        const char *locale = std::setlocale(LC_CTYPE, "");
        composeLocale_ = locale ? locale : "C";
        contextInfoLabel_.setText("KDE Plasma · XKB · " + QString::fromUtf8(composeLocale_));
#endif
        if (map_.context()) {
            ComposeTable table(xkb_compose_table_new_from_locale(map_.context(), composeLocale_.constData(),
                                                                 XKB_COMPOSE_COMPILE_NO_FLAGS),
                               xkb_compose_table_unref);
#ifdef Q_OS_WIN
            if (!table) {
                composeLocale_ = "en_US.UTF-8";
                table.reset(xkb_compose_table_new_from_locale(map_.context(), composeLocale_.constData(),
                                                              XKB_COMPOSE_COMPILE_NO_FLAGS));
            }
#endif
            if (table)
                compose_.reset(xkb_compose_state_new(table.get(), XKB_COMPOSE_STATE_NO_FLAGS));
        }

        buildKeyboard();
        applyTheme();

#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
        if (auto *hints = QApplication::styleHints()) {
            connect(hints, &QStyleHints::colorSchemeChanged, this, [this] {
                if (themeMode_ == ThemeMode::System)
                    applyTheme();
            });
        }
#endif

        // --- Signal Connections ---
        connect(&shapeBox_, &QComboBox::currentIndexChanged, this, [this] {
            appSettings().setValue("keyboardShape", shapeBox_.currentData());
            buildKeyboard();
            refreshKeyLabels();
        });
        connect(openAction, &QAction::triggered, this, [this] { openMap(); });
        connect(exportXkbAction, &QAction::triggered, this, [this] { exportMap(); });
        connect(exportKlcAction, &QAction::triggered, this, [this] { exportKlc(); });
        connect(roleButton, &QPushButton::clicked, this, [this] { editModifier(); });
        connect(comboButton, &QPushButton::clicked, this, [this] { editCombination(); });
        connect(&resetKeyButton_, &QPushButton::clicked, this, [this] { resetSelectedKey(); });
        connect(clearButton, &QPushButton::clicked, this, [this] { resetPreview(); });
        connect(composeButton, &QPushButton::clicked, this, [this] { editComposeRules(); });

#ifdef Q_OS_WIN
        connect(&winActivateButton_, &QPushButton::clicked, this, [this] { toggleWindowsLayout(); });
        connect(&winInstallButton_, &QPushButton::clicked, this, [this] { installInWindows(); });
#else
        connect(&activateButton_, &QPushButton::clicked, this, [this] { saveLayout(SaveAction::Primary); });
#endif

        populateLayouts();
        connect(&layoutsBox_, &QComboBox::currentIndexChanged, this, [this](int index) {
            if (index < 0 || index == loadedIndex_)
                return;
            if (!canDiscardChanges()) {
                layoutsBox_.setCurrentIndex(loadedIndex_);
                return;
            }
            load(index);
        });
        connect(&keysBox_, &QComboBox::currentIndexChanged, this, [this] {
            refreshKeyLabels();
            showLevels();
        });

        load(layoutsBox_.currentIndex());
    }

    bool loaded() const { return bool(currentMap()); }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == this && event->type() == QEvent::WindowDeactivate) {
            pressedKeys_.clear();
            syncPreviewState();
            refreshKeyLabels();
        }
        if (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease)
            return false;
        const auto *widget = qobject_cast<QWidget *>(watched);
        if (!widget || widget->window() != this || !previewState_)
            return false;

        const bool inPreview = (widget == &preview_ || widget == preview_.viewport());
        const auto *key = static_cast<QKeyEvent *>(event);
        const auto code = xkbKeyCode(key);
        if (!code)
            return false;
        if (!xkb_keymap_key_get_name(currentMap(), code))
            return inPreview;
        if (key->isAutoRepeat())
            return inPreview && event->type() == QEvent::KeyPress && typeInPreview(code);

        if (event->type() == QEvent::KeyPress && !pressedKeys_.contains(code)) {
            pressedKeys_.append(code);
            xkb_state_update_key(previewState_.get(), code, XKB_KEY_DOWN);
            refreshKeyLabels();
        } else if (event->type() == QEvent::KeyRelease && pressedKeys_.removeOne(code)) {
            xkb_state_update_key(previewState_.get(), code, XKB_KEY_UP);
            refreshKeyLabels();
        }
        return inPreview && event->type() == QEvent::KeyPress && typeInPreview(code);
    }

private:
    void setThemeMode(ThemeMode mode)
    {
        themeMode_ = mode;
        appSettings().setValue("themeMode", themeModeToString(mode));
        applyTheme();
    }

    void applyTheme()
    {
        theme_ = resolveTheme(themeMode_);
        qApp->setPalette(buildThemePalette(theme_));
        qApp->setStyleSheet(buildThemeStyleSheet(theme_));

        if (legendSelectedSwatch_) {
            legendSelectedSwatch_->setStyleSheet(
                QStringLiteral("background-color: %1; border: 1.5px solid %2; border-radius: 2px;")
                    .arg(theme_.primarySoft.name(), theme_.primaryBorder.name()));
        }
        if (legendDirtyDot_) {
            legendDirtyDot_->setStyleSheet(
                QStringLiteral("background-color: %1; border-radius: 3px;").arg(theme_.dirty.name()));
        }
        if (legendDeadDot_) {
            legendDeadDot_->setStyleSheet(
                QStringLiteral("background-color: %1; border-radius: 3px;").arg(theme_.dead.name()));
        }
        if (statusDot_) {
            statusDot_->setStyleSheet(
                QStringLiteral("background-color: %1; border-radius: 3px;")
                    .arg((ready_ ? theme_.activeDot : theme_.dirty).name()));
        }
        for (auto *btn : std::as_const(buttons_))
            btn->setTheme(&theme_);
        update();
    }

    void buildKeyboard()
    {
        qDeleteAll(buttons_);
        buttons_.clear();
        delete kbChassis_.layout();

        const auto shape = shapeBox_.currentData().toString();
        const bool ansi = shape.startsWith("ansi-");
        const bool tkl = shape.endsWith("-tkl");
        auto *grid = new QGridLayout(&kbChassis_);
        grid->setContentsMargins(8, 8, 8, 8);
        grid->setHorizontalSpacing(3);
        grid->setVerticalSpacing(4);
        for (int unit = 0; unit < (tkl ? tklKeyboardWidth : fullKeyboardWidth); ++unit) {
            grid->setColumnMinimumWidth(unit, 6);
            grid->setColumnStretch(unit, 1);
        }
        for (int row = 0; row < isoKeyboard.size(); ++row) {
            const auto &keys = ansi && row >= 2 && row <= 4 ? ansiMiddleRows[row - 2] : isoKeyboard[row];
            int column = 0;
            for (const auto &key : keys) {
                if (tkl && column >= numpadStart)
                    break;
                if (key.name) {
                    const QByteArray name(key.name);
                    const bool isIsoEnter = !ansi && name == "RTRN";
                    const bool isMod = isModifierOrSystemKey(name);
                    auto *button = new KeycapButton(isIsoEnter, isMod, row == 0);
                    button->setTheme(&theme_);
                    const bool isShift = (name == "LFSH" || name == "RTSH");
                    const bool isAltGr = (name == "RALT");
                    if (name == "CAPS") {
                        button->setToolTip(L("CAPS — klik: přepnout Caps Lock · pravý klik: upravit klávesu",
                            "CAPS — click: toggle Caps Lock · right click: edit key"));
                    } else if (isShift || isAltGr) {
                        button->setToolTip(QString::fromLatin1(name)
                                           + L(" — klik: přepnout vrstvu · pravý klik: upravit klávesu",
                                               " — click: switch layer · right click: edit key"));
                    } else {
                        button->setToolTip(QString::fromLatin1(name));
                    }
                    grid->addWidget(button, row, column, key.height, key.width);
                    buttons_.insert(name, button);

                    connect(button, &QAbstractButton::clicked, this, [this, button, name, isShift, isAltGr] {
                        if (isShift) {
                            setPreviewLayer(previewLayer_ ^ 1);
                            showSelectHint(button);
                            return;
                        }
                        if (isAltGr) {
                            setPreviewLayer(previewLayer_ ^ 2);
                            showSelectHint(button);
                            return;
                        }
                        if (name == "CAPS" && previewState_
                            && isCapsLockKey(currentMap(), xkb_keymap_key_by_name(currentMap(), "CAPS"))) {
                            toggleCapsLock(previewState_.get());
                            refreshKeyLabels();
                            showSelectHint(button);
                            return;
                        }
                        selectKeyByName(name);
                    });
                    button->setRightClickHandler([this, name] { selectKeyByName(name); });
                }
                column += key.width;
            }
        }
    }

    // Left click only toggles these keys, so tell the user how to select them.
    static void showSelectHint(QWidget *button)
    {
        QToolTip::showText(button->mapToGlobal(QPoint(0, button->height() / 2)),
                           L("Pro výběr klávesy klikni pravým tlačítkem",
                               "Right-click to select this key"), button, button->rect(), 3000);
    }

    void selectKeyByName(const QByteArray &name)
    {
        const int idx = keysBox_.findData(name);
        if (idx >= 0)
            keysBox_.setCurrentIndex(idx);
    }

    void setPreviewLayer(int layer)
    {
        previewLayer_ = qBound(0, layer, 3);
        if (previewLayer_ < layerButtons_.size()) {
            const QSignalBlocker blocker(layerButtons_[previewLayer_]);
            layerButtons_[previewLayer_]->setChecked(true);
        }
        refreshKeyLabels();
        showLevels();
    }

    void populateLayouts(const QString &preferred = {})
    {
        const QSignalBlocker blocker(&layoutsBox_);
        layouts_.clear();
        layoutsBox_.clear();
        int selected = -1;
        auto catalog = installedLayouts();
        QCollator collator(QLocale::system());
        std::stable_sort(catalog.begin(), catalog.end(), [&collator](const Layout &a, const Layout &b) {
            return collator.compare(a.description, b.description) < 0;
        });
#ifndef Q_OS_WIN
        KConfig config("kxkbrc", KConfig::NoGlobals);
        const auto settings = config.group("Layout");
        const auto names = settings.readEntry("LayoutList", QStringList{});
        const auto variants = settings.readEntry("VariantList", QStringList{});
        options_ = settings.readEntry("ResetOldOptions", false)
            ? settings.readEntry("Options", QString()) : qEnvironmentVariable("XKB_DEFAULT_OPTIONS");
        model_ = settings.readEntry("Model", QStringLiteral("pc104"));
        QDBusInterface plasma("org.kde.keyboard", "/Layouts", "org.kde.KeyboardLayouts");
        uint activeIndex = 0;
        if (plasma.isValid()) {
            const QDBusReply<uint> active = plasma.call("getLayout");
            if (active.isValid())
                activeIndex = active.value();
        }

        const auto configuredCount = settings.readEntry("Use", false) ? names.size() : 0;
        for (int i = 0; i < configuredCount; ++i) {
            if (names[i].isEmpty())
                continue;
            const auto variant = variants.value(i);
            Layout configured{names[i], variant, names[i]};
            for (const auto &candidate : catalog) {
                if (candidate.name == configured.name && candidate.variant == variant) {
                    configured = candidate;
                    break;
                }
            }
            layouts_.append(configured);
            const auto prefix = uint(i) == activeIndex ? L("Aktivní · ", "Active · ") : L("V KDE · ", "In KDE · ");
            layoutsBox_.addItem(prefix + layoutLabel(configured), i);
            if (configured.name == preferred || (preferred.isEmpty() && uint(i) == activeIndex))
                selected = layoutsBox_.count() - 1;
        }
#else
        options_ = qEnvironmentVariable("XKB_DEFAULT_OPTIONS");
        model_ = QStringLiteral("pc104");
        int activeIndex = -1;
        const auto configured = windowsLayouts(activeIndex);
        for (int i = 0; i < configured.size(); ++i) {
            auto layout = configured[i].xkb;
            layout.description = layout.name;
            for (const auto &candidate : catalog) {
                if (candidate.name == layout.name && candidate.variant == layout.variant) {
                    layout.description = candidate.description;
                    break;
                }
            }
            const auto prefix = i == activeIndex ? L("Aktivní · ", "Active · ") : L("Ve Windows · ", "In Windows · ");
            const auto selectable = preferred.isEmpty() ? i == activeIndex : preferred == configured[i].klid;
            if (!configured[i].exact) {
                // A custom layout DLL has no XKB counterpart: read its own tables.
                QString error;
                const auto keymap = windowsLayoutKeymap(configured[i].klid, error);
                if (!keymap.isEmpty()) {
                    layouts_.append(Layout{});
                    layoutsBox_.addItem(prefix + configured[i].windowsName + "  [" + configured[i].klid + "]");
                    layoutsBox_.setItemData(layoutsBox_.count() - 1, keymap, FileMapRole);
                    layoutsBox_.setItemData(layoutsBox_.count() - 1, true, WindowsDllRole);
                    layoutsBox_.setItemData(layoutsBox_.count() - 1, configured[i].klid, KlidRole);
                    layoutsBox_.setItemData(layoutsBox_.count() - 1, configured[i].cachy, CachyLayoutRole);
                    if (selectable)
                        selected = layoutsBox_.count() - 1;
                    continue;
                }
                qWarning("%s", qPrintable(error));
            }
            const auto label = configured[i].exact ? layoutLabel(layout)
                : configured[i].windowsName + L(" (vlastní rozložení Windows, otevře se ",
                    " (custom Windows layout, opens as ") + layoutLabel(layout) + ")";
            layouts_.append(layout);
            layoutsBox_.addItem(prefix + label);
            layoutsBox_.setItemData(layoutsBox_.count() - 1, configured[i].klid, KlidRole);
            if (layout.name == preferred || selectable)
                selected = layoutsBox_.count() - 1;
        }
#endif
        layouts_.append(catalog);
        for (const auto &layout : catalog) {
            layoutsBox_.addItem(layoutLabel(layout));
            if (selected < 0 && layout.variant.isEmpty()
                && layout.name == (preferred.isEmpty() ? QStringLiteral("us") : preferred))
                selected = layoutsBox_.count() - 1;
        }
        if (selected < 0 && layoutsBox_.count() > 0)
            selected = 0;
        if (selected >= 0)
            layoutsBox_.setCurrentIndex(selected);
    }

    static QString layoutLabel(const Layout &layout)
    {
        const auto id = layout.variant.isEmpty() ? layout.name : layout.name + ":" + layout.variant;
        return layout.description + "  [" + id + "]";
    }

    bool canDiscardChanges()
    {
        return changes_.isEmpty() || QMessageBox::question(this, L("Rozpracované úpravy", "Unsaved edits"),
            L("Otevřít jiné rozložení a zahodit rozpracované úpravy?",
                "Open another layout and discard the unsaved edits?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
    }

    void openMap()
    {
        const auto path = QFileDialog::getOpenFileName(this, L("Otevřít mapu XKB", "Open XKB keymap"), {}, L("Mapa XKB (*.xkb)", "XKB keymap (*.xkb)"));
        if (path.isEmpty())
            return;
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            QMessageBox::warning(this, L("Otevření mapy XKB", "Open XKB keymap"), file.errorString());
            return;
        }
        const auto text = file.readAll();
        KeyboardMap candidate;
        if (file.error() != QFileDevice::NoError || !candidate.loadFile(text)) {
            QMessageBox::warning(this, L("Otevření mapy XKB", "Open XKB keymap"),
                                 L("Soubor musí obsahovat úplnou mapu XKB s jedním rozložením.",
                                     "The file must contain a complete XKB keymap with a single layout."));
            return;
        }
        if (!canDiscardChanges())
            return;

        int index = 0;
        while (index < layoutsBox_.count() && (!layoutsBox_.itemData(index, FileMapRole).isValid()
                                               || layoutsBox_.itemData(index, WindowsDllRole).toBool()))
            ++index;
        const auto name = QFileInfo(path).fileName();
        {
            const QSignalBlocker blocker(&layoutsBox_);
            if (index == layoutsBox_.count()) {
                layouts_.append(Layout{});
                layoutsBox_.addItem(name);
            }
            layoutsBox_.setItemText(index, name);
            layoutsBox_.setItemData(index, text, FileMapRole);
            layoutsBox_.setCurrentIndex(index);
        }
        load(index);
    }

    void load(int index)
    {
        {
            const QSignalBlocker blocker(&keysBox_);
            keysBox_.clear();
        }
        changes_.clear();
        edited_.reset();
        resetPreview();
        loadedIndex_ = index;
        const auto fileMap = layoutsBox_.itemData(index, FileMapRole);
        ready_ = index >= 0 && (fileMap.isValid() ? map_.loadFile(fileMap.toByteArray())
                                                 : map_.load(layouts_.at(index), model_, options_));
#ifdef Q_OS_WIN
        const bool isCachy = layoutsBox_.itemData(index, CachyLayoutRole).toBool();
        winInstallButton_.setEnabled(ready_);
        winInstallButton_.setText(isCachy ? L("Aktualizovat ve Windows", "Update in Windows") : L("Nainstalovat do Windows…", "Install to Windows…"));
        winActivateButton_.setEnabled(ready_);
        if (winUninstallAction_)
            winUninstallAction_->setEnabled(isCachy);
#else
        activateButton_.setEnabled(ready_);
        if (installAction_)
            installAction_->setEnabled(ready_);
        if (replaceAction_)
            replaceAction_->setEnabled(ready_ && layoutsBox_.itemData(index).isValid());
#endif
        updateDirtyIndicators();
        if (statusDot_) {
            statusDot_->setStyleSheet(
                QStringLiteral("background-color: %1; border-radius: 3px;")
                    .arg((ready_ ? theme_.activeDot : theme_.dirty).name()));
        }
        if (!ready_) {
            status_.setText(L("Rozložení XKB se nepodařilo načíst.",
                "The XKB layout could not be loaded."));
            refreshKeys();
            return;
        }

        QStringList names;
        auto *map = map_.base();
        for (auto code = xkb_keymap_min_keycode(map); code <= xkb_keymap_max_keycode(map); ++code) {
            if (xkb_keymap_num_levels_for_key(map, code, 0) > 0) {
                if (const char *name = xkb_keymap_key_get_name(map, code))
                    names.append(QString::fromLatin1(name));
            }
        }
        names.sort();
        {
            const QSignalBlocker blocker(&keysBox_);
            for (const auto &name : names)
                keysBox_.addItem(name, name.toLatin1());
            const int defaultIdx = keysBox_.findData(QByteArray("AE03"));
            keysBox_.setCurrentIndex(defaultIdx >= 0 ? defaultIdx : qMax(0, keysBox_.findData(QByteArray("AC01"))));
        }
        status_.setText(L("Rozložení načteno.", "Layout loaded."));
        refreshKeys();
    }

    xkb_keymap *currentMap() const
    {
        return ready_ ? (edited_ ? edited_.get() : map_.base()) : nullptr;
    }

    void updateDirtyIndicators()
    {
        const int count = changes_.size();
        dirtyBadge_.setVisible(count > 0);
        if (count > 0)
            dirtyBadge_.setText(czechChangesText(count));
        if (resetAllAction_)
            resetAllAction_->setEnabled(count > 0);
        const auto key = keysBox_.currentData().toByteArray();
        resetKeyButton_.setVisible(!key.isEmpty() && changes_.contains(key));
    }

    void syncPreviewState()
    {
        const bool capsLock = previewState_ && capsLockActive(previewState_.get());
        previewState_.reset(currentMap() ? xkb_state_new(currentMap()) : nullptr);
        if (previewState_) {
            if (capsLock)
                toggleCapsLock(previewState_.get());
            for (const auto code : pressedKeys_)
                xkb_state_update_key(previewState_.get(), code, XKB_KEY_DOWN);
        }
    }

    int effectiveDisplayLayer() const
    {
        if (previewState_ && currentMap() && !pressedKeys_.isEmpty()) {
            const auto mods = xkb_state_serialize_mods(previewState_.get(), XKB_STATE_MODS_EFFECTIVE);
            const auto shiftIdx = xkb_keymap_mod_get_index(currentMap(), XKB_MOD_NAME_SHIFT);
            const auto altGrIdx = xkb_keymap_mod_get_index(currentMap(), "Mod5");
            const bool physShift = shiftIdx != XKB_MOD_INVALID && (mods & (xkb_mod_mask_t{1} << shiftIdx));
            const bool physAltGr = altGrIdx != XKB_MOD_INVALID && (mods & (xkb_mod_mask_t{1} << altGrIdx));
            if (physShift || physAltGr)
                return (physShift ? 1 : 0) | (physAltGr ? 2 : 0);
        }
        return previewLayer_;
    }

    QString levelGlyphForDisplay(xkb_keymap *map, xkb_keycode_t code, xkb_level_index_t level, bool *isDeadOut = nullptr) const
    {
        if (isDeadOut)
            *isDeadOut = false;
        if (!map || code == XKB_KEYCODE_INVALID)
            return {};
        if (level >= xkb_keymap_num_levels_for_key(map, code, 0))
            return {};
        const xkb_keysym_t *symbols = nullptr;
        const int count = xkb_keymap_key_get_syms_by_level(map, code, 0, level, &symbols);
        if (count <= 0)
            return {};
        if (isDeadOut && count == 1 && isDeadKeysym(symbols[0]))
            *isDeadOut = true;
        QStringList labels;
        for (int i = 0; i < count; ++i)
            labels.append(keyboardLabel(symbols[i]));
        return labels.join(' ');
    }

    void refreshKeyLabels()
    {
        auto *map = currentMap();
        const auto selectedKey = keysBox_.currentData().toByteArray();
        const int layer = effectiveDisplayLayer();
        const bool layerShift = (layer & 1) != 0;
        const bool layerAltGr = (layer & 2) != 0;

        const bool capsLock = previewState_ && capsLockActive(previewState_.get());

        // Build a display state reflecting Caps Lock and physical keys or the selected preview layer.
        std::unique_ptr<xkb_state, decltype(&xkb_state_unref)> displayState(
            map ? xkb_state_new(map) : nullptr, xkb_state_unref);
        if (displayState) {
            const auto capsIdx = xkb_keymap_mod_get_index(map, XKB_MOD_NAME_CAPS);
            const xkb_mod_mask_t locked = capsLock ? xkb_mod_mask_t{1} << capsIdx : 0;
            if (!pressedKeys_.isEmpty()) {
                const auto held = xkb_state_serialize_mods(previewState_.get(), XKB_STATE_MODS_DEPRESSED);
                const auto latched = xkb_state_serialize_mods(previewState_.get(), XKB_STATE_MODS_LATCHED);
                xkb_state_update_mask(displayState.get(), held, latched, locked, 0, 0, 0);
            } else {
                xkb_mod_mask_t mask = 0;
                const auto shiftIdx = xkb_keymap_mod_get_index(map, XKB_MOD_NAME_SHIFT);
                const auto altGrIdx = xkb_keymap_mod_get_index(map, "Mod5");
                if (layerShift && shiftIdx != XKB_MOD_INVALID)
                    mask |= xkb_mod_mask_t{1} << shiftIdx;
                if (layerAltGr && altGrIdx != XKB_MOD_INVALID)
                    mask |= xkb_mod_mask_t{1} << altGrIdx;
                xkb_state_update_mask(displayState.get(), mask, 0, locked, 0, 0, 0);
            }
        }

        for (auto item = buttons_.cbegin(); item != buttons_.cend(); ++item) {
            auto *button = item.value();
            const auto &keyName = item.key();
            const auto code = map ? xkb_keymap_key_by_name(map, keyName.constData()) : XKB_KEYCODE_INVALID;
            const bool enabled = code != XKB_KEYCODE_INVALID && xkb_keymap_num_levels_for_key(map, code, 0) > 0;
            button->setEnabled(enabled);

            const xkb_keysym_t *symbols = nullptr;
            const int count = displayState && enabled
                ? xkb_state_key_get_syms(displayState.get(), code, &symbols) : 0;
            QStringList labels;
            bool isDead = false;
            for (int i = 0; i < count; ++i) {
                if (isDeadKeysym(symbols[i]))
                    isDead = true;
                labels.append(keyboardLabel(symbols[i]));
            }
            const QString primary = labels.isEmpty() ? QString::fromLatin1(keyName) : labels.join(' ');

            QString subTopLeft;
            QString subBottomRight;
            if (enabled && !isModifierOrSystemKey(keyName)) {
                const auto numLevels = xkb_keymap_num_levels_for_key(map, code, 0);
                if (numLevels >= 2) {
                    const QString opp = levelGlyphForDisplay(map, code, layer == 0 ? 1 : 0);
                    if (!opp.isEmpty() && opp != primary)
                        subTopLeft = opp;
                }
                if (numLevels >= 3 && layer != 2) {
                    const QString altGr = levelGlyphForDisplay(map, code, 2);
                    if (!altGr.isEmpty() && altGr != primary && altGr != subTopLeft)
                        subBottomRight = altGr;
                }
            }

            const bool isShiftKey = (keyName == "LFSH" || keyName == "RTSH");
            const bool isAltGrKey = (keyName == "RALT");
            const bool held = (enabled && isCapsLockKey(map, code)) ? capsLock : pressedKeys_.contains(code)
                || (pressedKeys_.isEmpty() && ((isShiftKey && layerShift) || (isAltGrKey && layerAltGr)));
            const bool selected = (keyName == selectedKey);
            const bool dirty = changes_.contains(keyName);

            button->setLabels(primary, subTopLeft, subBottomRight, isDead);
            button->setStates(selected, held, dirty);
        }

        // Keep inspector mini-keycap synchronized with the active layer.
        if (map && !selectedKey.isEmpty()) {
            const auto code = xkb_keymap_key_by_name(map, selectedKey.constData());
            const xkb_keysym_t *symbols = nullptr;
            const int count = displayState && code != XKB_KEYCODE_INVALID
                ? xkb_state_key_get_syms(displayState.get(), code, &symbols) : 0;
            QString glyph;
            if (count > 0) {
                glyph = keyboardLabel(symbols[0]);
            }
            miniKeycap_.setText(glyph.isEmpty() ? QStringLiteral("—") : glyph);
        } else {
            miniKeycap_.setText(QStringLiteral("—"));
        }
    }

    void refreshKeys()
    {
        syncPreviewState();
        updateDirtyIndicators();
        refreshKeyLabels();
        showLevels();
    }

    void clearLevelRows()
    {
        while (levelsLayout_->count() > 1) {
            auto *item = levelsLayout_->takeAt(0);
            if (auto *w = item->widget()) {
                w->hide();
                w->deleteLater();
            }
            delete item;
        }
    }

    void showLevels()
    {
        clearLevelRows();
        const auto key = keysBox_.currentData().toByteArray();
        const auto levels = keyLevels(currentMap(), key);
        const int activeLayer = effectiveDisplayLayer();
        updateDirtyIndicators();

        int filled = 0;
        for (const auto &lvl : levels) {
            if (!lvl.symbols.isEmpty())
                ++filled;
        }
        const QString kind = isModifierOrSystemKey(key) ? L("Systémová / modifikátor", "System / modifier")
                                                        : L("Běžná klávesa", "Regular key");
        keyMetaLabel_.setText(L("%1 · %2 z %3 úrovní", "%1 · %2 of %3 levels").arg(kind).arg(filled).arg(levels.size()));

        const auto customIndices = changes_.value(key).combinations.values();

        for (int i = 0; i < levels.size(); ++i) {
            const auto &level = levels[i];
            auto *rowFrame = new QFrame;
            rowFrame->setObjectName("levelRow");
            rowFrame->setProperty("activeLayer", i == activeLayer);

            auto *rowLayout = new QHBoxLayout(rowFrame);
            rowLayout->setContentsMargins(8, 5, 6, 5);
            rowLayout->setSpacing(8);

            // 1. Modifier pill(s)
            auto *modContainer = new QWidget;
            modContainer->setFixedWidth(124);
            auto *modLayout = new QHBoxLayout(modContainer);
            modLayout->setContentsMargins(0, 0, 0, 0);
            modLayout->setSpacing(4);
            const auto pills = modifierPillsForLevel(level.modifiers);
            for (int p = 0; p < pills.size(); ++p) {
                if (p > 0) {
                    auto *plus = new QLabel("+");
                    plus->setObjectName("mutedLabel");
                    modLayout->addWidget(plus);
                }
                auto *pill = new QLabel(pills[p]);
                pill->setObjectName("modPill");
                pill->setProperty("plain", pills.size() == 1 && pills[0] == L("Základní", "Base"));
                modLayout->addWidget(pill);
            }
            modLayout->addStretch();
            modContainer->setToolTip(level.modifiers);
            rowLayout->addWidget(modContainer);

            // 2. Rendered glyph preview
            const QString glyph = compactGlyph(level.symbols);
            auto *glyphBox = new QLabel(glyph.isEmpty() ? QStringLiteral("—") : glyph);
            glyphBox->setObjectName("glyphBox");
            glyphBox->setProperty("empty", glyph.isEmpty());
            glyphBox->setFixedSize(34, 28);
            glyphBox->setAlignment(Qt::AlignCenter);
            rowLayout->addWidget(glyphBox);

            // 3. Inline editable symbol input (applied on Enter or focus leave)
            const QString initialText = displaySymbols(level.symbols).join(", ");
            auto *input = new QLineEdit(initialText);
            input->setObjectName("levelInput");
            input->setPlaceholderText(L("znak nebo XKB symbol (např. č, dead_caron)",
                "character or XKB symbol (e.g. č, dead_caron)"));
            rowLayout->addWidget(input, 1);

            // Live glyph preview while typing (without compiling XKB on every keystroke)
            connect(input, &QLineEdit::textEdited, this, [glyphBox](const QString &text) {
                QList<xkb_keysym_t> parsed;
                if (parseSymbols(text, parsed)) {
                    const QString preview = compactGlyph(parsed);
                    glyphBox->setText(preview.isEmpty() ? QStringLiteral("—") : preview);
                    glyphBox->setProperty("empty", preview.isEmpty());
                    glyphBox->style()->unpolish(glyphBox);
                    glyphBox->style()->polish(glyphBox);
                }
            });

            auto committed = std::make_shared<QString>(initialText);
            QPointer<QLineEdit> safeInput(input);
            connect(input, &QLineEdit::editingFinished, this, [this, i, safeInput, committed] {
                if (!safeInput)
                    return;
                const QString currentText = safeInput->text();
                if (currentText == *committed)
                    return;
                *committed = currentText;
                editLevelAt(i, currentText);
            });

            // 4. Test level button
            auto *testBtn = new QPushButton("▶");
            testBtn->setObjectName("ghostButton");
            testBtn->setFixedSize(26, 26);
            testBtn->setToolTip(L("Vložit výstup této úrovně do zkoušky rozložení",
                "Insert the output of this level into the layout test"));
            connect(testBtn, &QPushButton::clicked, this, [this, i] { previewLevelAt(i); });
            rowLayout->addWidget(testBtn);

            // 5. Remove button for user-added custom combinations
            if (customIndices.contains(i)) {
                auto *removeBtn = new QPushButton("×");
                removeBtn->setObjectName("ghostButton");
                removeBtn->setFixedSize(26, 26);
                removeBtn->setToolTip(L("Odebrat tuto vlastní kombinaci", "Remove this custom combination"));
                connect(removeBtn, &QPushButton::clicked, this, [this, i] { removeCombinationAt(i); });
                rowLayout->addWidget(removeBtn);
            }

            levelsLayout_->insertWidget(levelsLayout_->count() - 1, rowFrame);
        }
    }

    void editLevelAt(int row, const QString &text)
    {
        const auto key = keysBox_.currentData().toByteArray();
        auto levels = keyLevels(currentMap(), key);
        if (row < 0 || row >= levels.size())
            return;

        QList<xkb_keysym_t> symbols;
        if (!parseSymbols(text, symbols)) {
            status_.setText(L("Zadej jeden znak, název symbolu XKB nebo prázdnou hodnotu.",
                "Enter one character, an XKB symbol name or nothing."));
            QTimer::singleShot(0, this, [this] { showLevels(); });
            return;
        }
        auto candidate = changes_;
        levels[row].symbols = symbols;
        candidate[key].levels = levels;
        applyEdits(std::move(candidate));
    }

    void resetSelectedKey()
    {
        const auto key = keysBox_.currentData().toByteArray();
        if (key.isEmpty() || !changes_.contains(key))
            return;
        auto candidate = changes_;
        candidate.remove(key);
        if (candidate.isEmpty()) {
            changes_.clear();
            edited_.reset();
            status_.setText(L("Klávesa %1 obnovena.", "Key %1 restored.").arg(QString::fromLatin1(key)));
            refreshKeys();
            return;
        }
        applyEdits(std::move(candidate), L("Klávesa %1 obnovena.", "Key %1 restored.").arg(QString::fromLatin1(key)));
    }

    void resetAllChanges()
    {
        if (changes_.isEmpty())
            return;
        if (QMessageBox::question(this, L("Vrátit všechny změny", "Revert all changes"),
                                  L("Zahodit všechny neuložené úpravy v aktuálním rozložení?",
                                      "Discard all unsaved edits of the current layout?"),
                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
            return;
        }
        changes_.clear();
        edited_.reset();
        status_.setText(L("Všechny změny vráceny na výchozí rozložení.",
            "All changes reverted to the original layout."));
        refreshKeys();
    }

    void editCombination()
    {
        const auto key = keysBox_.currentData().toByteArray();
        if (!currentMap() || key.isEmpty())
            return;
        QDialog dialog(this);
        dialog.setWindowTitle(L("Vlastní kombinace", "Custom combination"));
        QVBoxLayout layout(&dialog);
        QGridLayout modifiers;
        layout.addLayout(&modifiers);
        const QStringList names{"Shift", "Caps Lock", "Ctrl", "Alt (Mod1)",
                                "Num Lock (Mod2)", "Mod3", "Meta (Mod4)", "AltGr (Mod5)"};
        QList<QCheckBox *> boxes;
        for (int i = 0; i < names.size(); ++i) {
            auto *box = new QCheckBox(names[i], &dialog);
            modifiers.addWidget(box, i / 2, i % 2);
            boxes.append(box);
        }
        QLineEdit output;
        output.setPlaceholderText(L("Výstup – znak nebo název symbolu XKB",
            "Output – character or XKB symbol name"));
        layout.addWidget(&output);
        QDialogButtonBox buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        layout.addWidget(&buttons);
        connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        if (dialog.exec() != QDialog::Accepted)
            return;
        xkb_mod_mask_t mask = 0;
        for (int i = 0; i < boxes.size(); ++i) {
            if (boxes[i]->isChecked())
                mask |= xkb_mod_mask_t{1} << i;
        }
        QList<xkb_keysym_t> symbols;
        auto candidate = changes_;
        if (!parseSymbols(output.text(), symbols) || !map_.assignCombination(candidate, key, mask, symbols)) {
            status_.setText(L("Vyber aspoň jeden modifikátor a platný výstup pro běžnou klávesu.",
                "Select at least one modifier and a valid output for a regular key."));
            return;
        }
        applyEdits(std::move(candidate));
    }

    void removeCombinationAt(int row)
    {
        const auto key = keysBox_.currentData().toByteArray();
        auto candidate = changes_;
        if (!currentMap() || !map_.removeCombination(candidate, key, row)) {
            status_.setText(L("Tuto kombinaci nelze odebrat.",
                "This combination cannot be removed."));
            return;
        }
        applyEdits(std::move(candidate), L("Vlastní kombinace odebrána.", "Custom combination removed."));
    }

    void editModifier()
    {
        const auto key = keysBox_.currentData().toByteArray();
        if (!currentMap() || key.isEmpty())
            return;
        bool accepted = false;
        const auto role = QInputDialog::getItem(this, L("Role modifikátoru", "Modifier role"),
            L("Nová role nahradí dosavadní výstupy této klávesy.",
                "The new role replaces the current outputs of this key."),
            {"Shift", "Control", "Alt", "AltGr", "Super", "Caps Lock", "Num Lock"}, 0, false, &accepted);
        if (!accepted)
            return;
        auto candidate = changes_;
        if (map_.assignModifier(candidate, key, role.toLatin1()))
            applyEdits(std::move(candidate));
    }

    void applyEdits(KeyboardMap::Changes candidate, const QString &message = L("Rozložení upraveno.", "Layout edited."))
    {
        auto compiled = map_.compile(candidate);
        if (!compiled) {
            status_.setText(L("Tuto změnu nelze zkompilovat pro vybrané rozložení.",
                "This change cannot be compiled for the selected layout."));
            QTimer::singleShot(0, this, [this] { showLevels(); });
            return;
        }
        changes_ = std::move(candidate);
        edited_ = std::move(compiled);
        status_.setText(message);
        // Defer level widget rebuild cleanly outside any QLineEdit::editingFinished callback.
        syncPreviewState();
        updateDirtyIndicators();
        refreshKeyLabels();
        QTimer::singleShot(0, this, [this] { showLevels(); });
    }

    void editComposeRules()
    {
        const auto path = userComposePath();
        QString savedRules;
        const auto readError = readComposeRules(path, savedRules);
        if (!readError.isEmpty()) {
            QMessageBox::warning(this, L("Pravidla Compose", "Compose rules"), readError);
            return;
        }
        QDialog dialog(this);
        dialog.setWindowTitle(L("Vlastní pravidla Compose", "Custom Compose rules"));
        QVBoxLayout layout(&dialog);
        QLabel help(L("Každé pravidlo zadej na samostatný řádek, například <Multi_key> <c> <k> : \"✓\".",
            "Enter each rule on its own line, for example <Multi_key> <c> <k> : \"✓\"."));
        help.setWordWrap(true);
        layout.addWidget(&help);
        QPlainTextEdit rules(composeDraft_.value_or(savedRules));
        layout.addWidget(&rules);
        QDialogButtonBox buttons(QDialogButtonBox::Cancel);
        auto *preview = buttons.addButton(L("Vyzkoušet v editoru", "Try in the editor"), QDialogButtonBox::ActionRole);
        auto *save = buttons.addButton(L("Uložit pro uživatele…", "Save for this user…"), QDialogButtonBox::ActionRole);
        layout.addWidget(&buttons);
        connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        const auto apply = [&](bool persist) {
            if (persist && QMessageBox::question(&dialog, L("Uložit pravidla Compose", "Save Compose rules"),
                L("Zapsat vlastní pravidla do uživatelského souboru?\n",
                    "Write the custom rules to the user file?\n") + path,
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
                return;
            QString error;
            const auto draft = rules.toPlainText();
            const auto table = applyComposeRules(path, draft, composeLocale_, persist, error);
            if (!table) {
                QMessageBox::warning(&dialog, L("Pravidla Compose", "Compose rules"), error);
                return;
            }
            compose_.reset(xkb_compose_state_new(table.get(), XKB_COMPOSE_STATE_NO_FLAGS));
            composeDraft_ = persist ? std::nullopt : std::optional<QString>(draft);
            dialog.accept();
            preview_.setFocus();
            composeStatusLabel_.setText(persist ? L("Compose: uloženo", "Compose: saved") : L("Compose: zkušební pravidla", "Compose: trial rules"));
            status_.setText(persist ? L("Pravidla Compose byla uložena. Ostatní aplikace může být potřeba spustit znovu.",
                "Compose rules saved. Other applications may need a restart.")
                                    : L("Zkušební pravidla Compose jsou připravena v editoru.",
                                        "The trial Compose rules are ready in the editor."));
        };
        connect(preview, &QPushButton::clicked, &dialog, [&] { apply(false); });
        connect(save, &QPushButton::clicked, &dialog, [&] { apply(true); });
        dialog.resize(640, 380);
        dialog.exec();
    }

    void resetPreview()
    {
        if (compose_)
            xkb_compose_state_reset(compose_.get());
        preview_.clear();
        lastTraceLabel_.setText("—");
        composeStatusLabel_.setText(L("Compose: připraveno", "Compose: ready"));
    }

    void previewLevelAt(int row)
    {
        const auto key = keysBox_.currentData().toByteArray();
        const auto levels = keyLevels(currentMap(), key);
        if (row < 0 || row >= levels.size())
            return;
        const auto &level = levels[row];
        for (const auto symbol : level.symbols)
            feedPreview(symbol);
        if (!level.symbols.isEmpty()) {
            const QString mod = modifierPillsForLevel(level.modifiers).join('+');
            const QString out = compactGlyph(level.symbols);
            const QString raw = displaySymbols(level.symbols).join(", ");
            lastTraceLabel_.setText(QStringLiteral("%1 (%2) → %3 (%4)")
                                        .arg(QString::fromLatin1(key), mod, out, raw));
        }
    }

    bool typeInPreview(xkb_keycode_t code)
    {
        const auto active = xkb_state_serialize_mods(previewState_.get(), XKB_STATE_MODS_EFFECTIVE);
        const auto freeMods = xkb_state_mod_mask_remove_consumed(previewState_.get(), code, active);
        // Keep editing shortcuts when the keyboard map did not use their modifiers.
        for (const char *name : {"Control", "Mod1", "Mod4"}) {
            const auto mod = xkb_keymap_mod_get_index(currentMap(), name);
            if (mod != XKB_MOD_INVALID && (freeMods & (xkb_mod_mask_t{1} << mod)))
                return false;
        }

        const xkb_keysym_t *symbols = nullptr;
        const int count = xkb_state_key_get_syms(previewState_.get(), code, &symbols);
        if (count == 1) {
            switch (symbols[0]) {
            case XKB_KEY_Escape:
            case XKB_KEY_BackSpace:
                if (compose_ && xkb_compose_state_get_status(compose_.get()) == XKB_COMPOSE_COMPOSING) {
                    xkb_compose_state_reset(compose_.get());
                    composeStatusLabel_.setText(L("Compose: zrušeno", "Compose: cancelled"));
                    status_.setText(L("Sekvence Compose zrušena.", "Compose sequence cancelled."));
                    return true;
                }
                if (symbols[0] == XKB_KEY_BackSpace) {
                    auto cursor = preview_.textCursor();
                    cursor.deletePreviousChar();
                    preview_.setTextCursor(cursor);
                    return true;
                }
                return false;
            case XKB_KEY_Delete: {
                auto cursor = preview_.textCursor();
                cursor.deleteChar();
                preview_.setTextCursor(cursor);
                return true;
            }
            case XKB_KEY_Return:
            case XKB_KEY_KP_Enter:
                preview_.insertPlainText("\n");
                return true;
            case XKB_KEY_Left:
            case XKB_KEY_Right:
            case XKB_KEY_Up:
            case XKB_KEY_Down:
            case XKB_KEY_Home:
            case XKB_KEY_End:
            case XKB_KEY_Tab:
            case XKB_KEY_ISO_Left_Tab:
                return false;
            default:
                break;
            }
        }

        if (count > 0) {
            const char *keyName = xkb_keymap_key_get_name(currentMap(), code);
            QStringList symsText;
            QStringList glyphs;
            for (int i = 0; i < count; ++i) {
                glyphs.append(keyboardLabel(symbols[i]));
                symsText.append(QString::fromLatin1(symbolName(symbols[i])));
            }
            lastTraceLabel_.setText(QStringLiteral("%1 → %2 (%3)")
                                        .arg(keyName ? QString::fromLatin1(keyName) : QStringLiteral("?"),
                                             glyphs.join(' '), symsText.join(", ")));
        }

        for (int i = 0; i < count; ++i)
            feedPreview(symbols[i]);
        return true;
    }

    void feedPreview(xkb_keysym_t symbol)
    {
        if (compose_) {
            if (xkb_compose_state_feed(compose_.get(), symbol) == XKB_COMPOSE_FEED_IGNORED)
                return;
            switch (xkb_compose_state_get_status(compose_.get())) {
            case XKB_COMPOSE_COMPOSING:
                composeStatusLabel_.setText(L("Compose: čeká na další klávesu…",
                    "Compose: waiting for the next key…"));
                status_.setText(L("Compose čeká na další klávesu. Esc sekvenci zruší.",
                    "Compose is waiting for the next key. Esc cancels the sequence."));
                return;
            case XKB_COMPOSE_COMPOSED: {
                QByteArray result(xkb_compose_state_get_utf8(compose_.get(), nullptr, 0) + 1, '\0');
                xkb_compose_state_get_utf8(compose_.get(), result.data(), result.size());
                preview_.insertPlainText(QString::fromUtf8(result.constData()));
                xkb_compose_state_reset(compose_.get());
                composeStatusLabel_.setText(L("Compose: připraveno", "Compose: ready"));
                status_.setText(L("Sekvence Compose dokončena.", "Compose sequence finished."));
                return;
            }
            case XKB_COMPOSE_CANCELLED:
                composeStatusLabel_.setText(L("Compose: bez pravidla", "Compose: no rule"));
                status_.setText(L("Sekvence nemá pravidlo Compose.",
                    "The sequence has no Compose rule."));
                xkb_compose_state_reset(compose_.get());
                break;
            case XKB_COMPOSE_NOTHING:
                composeStatusLabel_.setText(L("Compose: připraveno", "Compose: ready"));
                break;
            }
        }
        const auto character = char32_t(xkb_keysym_to_utf32(symbol));
        if (character >= U' ' && character != U'\x7f')
            preview_.insertPlainText(QString::fromUcs4(&character, 1));
    }

    void saveLayout(SaveAction action)
    {
#ifdef Q_OS_WIN
        Q_UNUSED(action);
#else
        if (!currentMap())
            return;
        const auto base = layouts_.at(loadedIndex_);
        const bool replacing = action == SaveAction::Replace;
        std::optional<int> replaceIndex;
        if (replacing) {
            const auto slot = layoutsBox_.itemData(loadedIndex_);
            if (!slot.isValid())
                return;
            replaceIndex = slot.toInt();
        }
        const auto suggestedName = map_.imported()
            ? QString::fromUtf8(xkb_keymap_layout_get_name(map_.base(), 0)) : base.description + L(" – vlastní", " – custom");
        bool accepted = false;
        const auto name = QInputDialog::getText(this, replacing ? L("Nahradit rozložení v KDE", "Replace layout in KDE") : L("Uložit nové rozložení", "Save as new layout"),
                                                L("Název rozložení", "Layout name"),
                                                QLineEdit::Normal, suggestedName, &accepted);
        if (!accepted)
            return;
        Layout saved;
        QStringList systemKeys;
        const auto error = saveUserLayout(map_, changes_, base, name, model_, options_, saved, &systemKeys);
        if (!error.isEmpty()) {
            QMessageBox::warning(this, L("Uložení rozložení", "Save layout"), error);
            return;
        }
        if (!systemKeys.isEmpty())
            QMessageBox::information(this, L("Uložení rozložení", "Save layout"),
                L("Rozložení je uložené. Tyto klávesy se liší od souboru, protože je určuje systém: ",
                    "The layout is saved. These keys differ from the file because the system defines them: ")
                    + systemKeys.join(", "));

        changes_.clear();
        layouts_.append(saved);
        layoutsBox_.addItem(layoutLabel(saved));
        layoutsBox_.setCurrentIndex(layouts_.size() - 1);
        updateDirtyIndicators();
        status_.setText(L("Nové rozložení je v uživatelském katalogu XKB.",
            "The new layout is in the user XKB catalog."));
        if (action == SaveAction::Install)
            return;
        QString activationError;
        const auto result = applyPlasmaLayout(saved, base, replaceIndex, [this, replacing] {
            QMessageBox box(QMessageBox::Question, replacing ? L("Nahrazení rozložení", "Replace layout") : L("Hlavní rozložení", "Main layout"),
                            L("Ponechat nové rozložení? Původní rozložení se obnoví za 15 sekund.",
                                "Keep the new layout? The previous layout returns in 15 seconds."),
                            QMessageBox::Yes | QMessageBox::No, this);
            box.button(QMessageBox::Yes)->setText(L("Ponechat", "Keep"));
            box.button(QMessageBox::No)->setText(L("Vrátit", "Revert"));
            box.setDefaultButton(QMessageBox::No);
            QTimer::singleShot(15000, &box, [&box] { box.done(QMessageBox::No); });
            return box.exec() == QMessageBox::Yes;
        }, [this, replacing] {
            return QMessageBox::question(this, L("Použít po přihlášení", "Apply after login"),
                replacing ? L("KDE nové rozložení v této relaci nenačetlo. Nahradit položku od příštího přihlášení?",
                    "KDE did not load the new layout in this session. Replace the entry from the next login?")
                          : L("KDE nové rozložení v této relaci nenačetlo. Nastavit ho jako hlavní od příštího přihlášení?",
                              "KDE did not load the new layout in this session. Make it the main layout from the next login?"),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
        }, activationError);
        populateLayouts(saved.name);
        load(layoutsBox_.currentIndex());
        switch (result) {
        case PlasmaLayoutResult::Active:
            status_.setText(replacing ? L("Vybraná položka v KDE byla nahrazena.",
                "The selected entry in KDE has been replaced.")
                                      : L("Rozložení je aktivní a nastavené jako hlavní v KDE.",
                                          "The layout is active and set as the main layout in KDE."));
            break;
        case PlasmaLayoutResult::Deferred:
            status_.setText(replacing ? L("Nahrazení se použije po příštím přihlášení.",
                "The replacement takes effect after the next login.")
                                      : L("Hlavní rozložení se použije po příštím přihlášení.",
                                          "The main layout takes effect after the next login."));
            break;
        case PlasmaLayoutResult::Restored:
            status_.setText(L("Původní nastavení KDE bylo obnoveno. Nové rozložení je uložené.",
                "The previous KDE settings were restored. The new layout is saved."));
            break;
        case PlasmaLayoutResult::Failed:
            QMessageBox::warning(this, L("Nastavení rozložení", "Layout settings"), activationError);
            break;
        }
#endif
    }

    void exportMap()
    {
        if (!currentMap())
            return;
        const auto path = QFileDialog::getSaveFileName(this, L("Exportovat mapu XKB", "Export XKB keymap"), {}, L("Mapa XKB (*.xkb)", "XKB keymap (*.xkb)"));
        if (path.isEmpty())
            return;
        const std::unique_ptr<char, decltype(&std::free)> data(
            xkb_keymap_get_as_string(currentMap(), XKB_KEYMAP_FORMAT_TEXT_V1), std::free);
        QSaveFile file(path);
        if (!data || !file.open(QIODevice::WriteOnly)
            || file.write(data.get()) != qint64(qstrlen(data.get())) || !file.commit()) {
            status_.setText(L("Mapu se nepodařilo uložit.", "The keymap could not be saved."));
            return;
        }
        status_.setText(L("Mapa XKB uložena.", "XKB keymap saved."));
    }

    void exportKlc()
    {
        if (!currentMap())
            return;
        const auto path = QFileDialog::getSaveFileName(this, L("Exportovat pro Windows (.klc)", "Export for Windows (.klc)"), {},
                                                       "Windows Keyboard Layout (*.klc)");
        if (path.isEmpty())
            return;
        const auto layoutName = map_.imported()
            ? QString::fromUtf8(xkb_keymap_layout_get_name(map_.base(), 0))
            : layouts_.value(loadedIndex_).description;
        QString error;
        if (!exportKlcFile(currentMap(), path, layoutName, error)) {
            QMessageBox::warning(this, "Export .klc", error);
            return;
        }
        status_.setText(L("Rozložení uloženo do souboru .klc pro Windows.",
            "Layout saved to a .klc file for Windows."));
    }

#ifdef Q_OS_WIN
    void toggleWindowsLayout()
    {
        if (winHook_.isActive()) {
            winHook_.stop();
            winActivateButton_.setText("Portable");
            winActivateButton_.setProperty("active", false);
            winActivateButton_.style()->unpolish(&winActivateButton_);
            winActivateButton_.style()->polish(&winActivateButton_);
            status_.setText(L("Portable rozložení ve Windows zastaveno.",
                "The portable layout in Windows is stopped."));
            return;
        }
        if (!currentMap())
            return;
        QString error;
        auto *composeTable = compose_ ? xkb_compose_state_get_compose_table(compose_.get()) : nullptr;
        if (!winHook_.start(currentMap(), composeTable, error)) {
            QMessageBox::warning(this, L("Aktivace ve Windows", "Activate in Windows"), error);
            return;
        }
        winActivateButton_.setText(L("● Portable aktivní", "● Portable active"));
        winActivateButton_.setProperty("active", true);
        winActivateButton_.style()->unpolish(&winActivateButton_);
        winActivateButton_.style()->polish(&winActivateButton_);
        status_.setText(L("Portable rozložení je aktivní v celém systému Windows (dokud okno běží).",
            "The portable layout is active in all of Windows (while this window runs)."));
    }

    void installInWindows()
    {
        if (!currentMap())
            return;
        // An entry installed by this program is replaced in place, so a fix keeps its place in Windows.
        const bool replacing = layoutsBox_.itemData(loadedIndex_, CachyLayoutRole).toBool();
        auto klid = replacing ? layoutsBox_.itemData(loadedIndex_, KlidRole).toString() : QString();
        auto name = QString::fromUtf8(xkb_keymap_layout_get_name(currentMap(), 0));
        if (!replacing) {
            if (!map_.imported())
                name = layouts_.value(loadedIndex_).description + " (Iaho)";
            bool accepted = false;
            name = QInputDialog::getText(this, L("Nainstalovat do Windows", "Install to Windows"), L("Název rozložení ve Windows", "Layout name in Windows"),
                                         QLineEdit::Normal, name, &accepted).simplified();
            if (!accepted || name.isEmpty())
                return;
        } else if (QMessageBox::question(this, L("Nainstalovat do Windows", "Install to Windows"),
                       L("Nahradit nainstalované rozložení „",
                           "Replace the installed layout “") + name + L("“ upravenou verzí?", "” with the edited version?"))
                   != QMessageBox::Yes) {
            return;
        }
        const auto windowsKlid = layoutsBox_.itemData(loadedIndex_, KlidRole).toString();
        const auto language = windowsKlid.size() == 8 ? quint16(windowsKlid.right(4).toUShort(nullptr, 16))
                                                      : windowsLanguage(layouts_.value(loadedIndex_).name);
        LayoutDlls dlls;
        QString error;
        auto *composeTable = compose_ ? xkb_compose_state_get_compose_table(compose_.get()) : nullptr;
        if (!buildLayoutDlls(currentMap(), composeTable, "cachy.dll", dlls, error)
            || !installWindowsLayout(dlls, name, language, klid, error)) {
            QMessageBox::warning(this, L("Nainstalovat do Windows", "Install to Windows"), error);
            return;
        }
        changes_.clear();
        populateLayouts(klid);
        load(layoutsBox_.currentIndex());
        status_.setText(replacing ? L("Rozložení je ve Windows nahrazené. Programy, které ho už používají, uvidí změnu po přepnutí "
            "rozložení nebo po odhlášení.",
            "The layout in Windows has been replaced. Programs already using it see the change after you "
            "switch layouts or sign out.")
                                  : L("Rozložení je nainstalované a přidané do seznamu rozložení Windows.",
                                      "The layout is installed and added to the Windows layout list."));
    }

    void uninstallFromWindows()
    {
        const auto klid = layoutsBox_.itemData(loadedIndex_, KlidRole).toString();
        if (!layoutsBox_.itemData(loadedIndex_, CachyLayoutRole).toBool() || klid.isEmpty()
            || QMessageBox::question(this, L("Odinstalovat z Windows", "Uninstall from Windows"),
                   L("Odebrat rozložení ", "Remove the layout ") + layoutsBox_.itemText(loadedIndex_) + L(" ze systému Windows?", " from Windows?"))
                   != QMessageBox::Yes)
            return;
        QString error;
        if (!uninstallWindowsLayout(klid, error)) {
            QMessageBox::warning(this, L("Odinstalovat z Windows", "Uninstall from Windows"), error);
            return;
        }
        populateLayouts();
        load(layoutsBox_.currentIndex());
        status_.setText(L("Rozložení je odinstalované. Soubor DLL se smaže nejpozději po restartu.",
            "The layout is uninstalled. Its DLL file is deleted at the latest after a restart."));
    }
#endif

    ThemeMode themeMode_ = ThemeMode::System;
    ThemeColors theme_;
    KeyboardMap map_;
    QList<xkb_keycode_t> pressedKeys_;
    std::unique_ptr<xkb_state, decltype(&xkb_state_unref)> previewState_{nullptr, xkb_state_unref};
    KeymapPtr edited_;
    KeyboardMap::Changes changes_;
    QList<Layout> layouts_;
    QString options_;
    QString model_;
    int previewLayer_ = 0;
    QMap<QByteArray, KeycapButton *> buttons_;
    QList<QPushButton *> layerButtons_;

    QComboBox layoutsBox_;
    QLabel dirtyBadge_;
    QComboBox shapeBox_;
    QFrame kbChassis_;

    QLabel *legendSelectedSwatch_ = nullptr;
    QLabel *legendDirtyDot_ = nullptr;
    QLabel *legendDeadDot_ = nullptr;
    QLabel *statusDot_ = nullptr;

    QLabel miniKeycap_;
    QComboBox keysBox_;
    QLabel keyMetaLabel_;
    QPushButton resetKeyButton_;
    QScrollArea levelsScroll_;
    QWidget *levelsContainer_ = nullptr;
    QVBoxLayout *levelsLayout_ = nullptr;

    QPlainTextEdit preview_;
    QLabel lastTraceLabel_;
    QLabel composeStatusLabel_;
    QLabel status_;
    QLabel contextInfoLabel_;

    QAction *resetAllAction_ = nullptr;
#ifdef Q_OS_WIN
    QPushButton winActivateButton_{"Portable"};
    QPushButton winInstallButton_{L("Nainstalovat do Windows…", "Install to Windows…")};
    QAction *winUninstallAction_ = nullptr;
    WindowsHookController winHook_;
#else
    QPushButton activateButton_{L("Nastavit v KDE…", "Set in KDE…")};
    QAction *installAction_ = nullptr;
    QAction *replaceAction_ = nullptr;
#endif
    int loadedIndex_ = -1;
    bool ready_ = false;
    QByteArray composeLocale_;
    std::optional<QString> composeDraft_;
    std::unique_ptr<xkb_compose_state, decltype(&xkb_compose_state_unref)> compose_{nullptr, xkb_compose_state_unref};
};
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    if (auto *fusion = QStyleFactory::create("Fusion"))
        app.setStyle(fusion);
#ifdef Q_OS_WIN
    if (const auto at = app.arguments().indexOf("--layout-admin"); at > 0)
        return runLayoutAdmin(app.arguments().mid(at + 1));
    const auto appDir = QCoreApplication::applicationDirPath();
    if (qEnvironmentVariableIsEmpty("XKB_CONFIG_ROOT")) {
        for (const auto &candidate : {appDir + "/share/X11/xkb", appDir + "/xkb"}) {
            if (QDir(candidate).exists()) {
                qputenv("XKB_CONFIG_ROOT", QDir::toNativeSeparators(candidate).toUtf8());
                break;
            }
        }
    }
    if (qEnvironmentVariableIsEmpty("XLOCALEDIR")) {
        for (const auto &candidate : {appDir + "/share/X11/locale", appDir + "/locale"}) {
            if (QDir(candidate).exists()) {
                qputenv("XLOCALEDIR", QDir::toNativeSeparators(candidate).toUtf8());
                break;
            }
        }
    }
#endif
    migrateSettings();
    int result = 0;
    do {
        englishUi = useEnglish();
        Editor window;
        window.resize(1180, 740);
        window.show();
        if (app.arguments().contains("--smoke-test")) {
            app.processEvents();
            return window.loaded() ? EXIT_SUCCESS : EXIT_FAILURE;
        }
        result = app.exec();
    } while (result == restartCode);
    return result;
}
