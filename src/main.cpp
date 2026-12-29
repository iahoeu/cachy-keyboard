#include "keymap.h"
#include "plasmalayout.h"

#include <KConfig>
#include <KConfigGroup>
#include "userlayout.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDBusInterface>
#include <QDBusReply>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QStyle>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTimer>
#include <xkbcommon/xkbcommon-compose.h>

#include <clocale>
#include <cstdlib>

namespace {
struct Key {
    const char *name;
    int width = 4;
};

const QList<QList<Key>> keyboard{
    {{"ESC"}, {"FK01"}, {"FK02"}, {"FK03"}, {"FK04"}, {"FK05"}, {"FK06"}, {"FK07"},
     {"FK08"}, {"FK09"}, {"FK10"}, {"FK11"}, {"FK12"}, {"PRSC"}, {"SCLK"}, {"PAUS"}},
    {{"TLDE"}, {"AE01"}, {"AE02"}, {"AE03"}, {"AE04"}, {"AE05"}, {"AE06"}, {"AE07"},
     {"AE08"}, {"AE09"}, {"AE10"}, {"AE11"}, {"AE12"}, {"BKSP", 8}, {"INS"}, {"HOME"}, {"PGUP"}},
    {{"TAB", 6}, {"AD01"}, {"AD02"}, {"AD03"}, {"AD04"}, {"AD05"}, {"AD06"}, {"AD07"},
     {"AD08"}, {"AD09"}, {"AD10"}, {"AD11"}, {"AD12"}, {"BKSL", 6}, {"DELE"}, {"END"}, {"PGDN"}},
    {{"CAPS", 7}, {"AC01"}, {"AC02"}, {"AC03"}, {"AC04"}, {"AC05"}, {"AC06"}, {"AC07"},
     {"AC08"}, {"AC09"}, {"AC10"}, {"AC11"}, {"RTRN", 9}},
    {{"LFSH", 5}, {"LSGT"}, {"AB01"}, {"AB02"}, {"AB03"}, {"AB04"}, {"AB05"}, {"AB06"},
     {"AB07"}, {"AB08"}, {"AB09"}, {"AB10"}, {"RTSH", 11}, {"UP"}},
    {{"LCTL", 5}, {"LWIN", 5}, {"LALT", 5}, {"SPCE", 25}, {"RALT", 5}, {"RWIN", 5},
     {"MENU", 5}, {"RCTL", 5}, {"LEFT"}, {"DOWN"}, {"RGHT"}},
    {{"NMLK"}, {"KPDV"}, {"KPMU"}, {"KPSU"}, {"KP7"}, {"KP8"}, {"KP9"}, {"KPAD"},
     {"KP4"}, {"KP5"}, {"KP6"}, {"KP1"}, {"KP2"}, {"KP3"}, {"KPEN"}, {"KP0"}, {"KPDL"}},
};

QStringList displaySymbols(const QList<xkb_keysym_t> &symbols)
{
    QStringList names;
    for (auto symbol : symbols)
        names.append(QString::fromLatin1(symbolName(symbol)));
    return names;
}

class Editor : public QWidget {
    enum class SaveAction { Install, Primary, Replace };
    static constexpr int FileMapRole = Qt::UserRole + 1;
public:
    Editor()
    {
        setWindowTitle("Cachy Keyboard");
        setStyleSheet("QPushButton[heldKey=\"true\"] {"
                      " background-color: palette(highlight); color: palette(highlighted-text); }");
        qApp->installEventFilter(this);
        auto *root = new QVBoxLayout(this);
        auto *form = new QFormLayout;
        root->addLayout(form);
        auto *layoutRow = new QHBoxLayout;
        auto *open = new QPushButton("Otevřít mapu XKB…");
        layoutRow->addWidget(&layoutsBox_, 1);
        layoutRow->addWidget(open);
        form->addRow("Rozložení", layoutRow);
        form->addRow("Klávesa", &keysBox_);

        auto *grid = new QGridLayout;
        root->addLayout(grid);
        for (int row = 0; row < keyboard.size(); ++row) {
            int column = 0;
            for (const auto &key : keyboard[row]) {
                const QByteArray name(key.name);
                auto *button = new QPushButton(QString::fromLatin1(name));
                button->setMinimumHeight(36);
                button->setToolTip(QString::fromLatin1(name));
                grid->addWidget(button, row, column, 1, key.width);
                buttons_.insert(name, button);
                connect(button, &QPushButton::clicked, this, [this, name] {
                    keysBox_.setCurrentIndex(keysBox_.findData(name));
                });
                column += key.width;
            }
        }

        table_.setColumnCount(2);
        table_.setHorizontalHeaderLabels({"Modifikátory", "Výstup"});
        table_.horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        table_.setSelectionBehavior(QAbstractItemView::SelectRows);
        table_.setSelectionMode(QAbstractItemView::SingleSelection);
        table_.setEditTriggers(QAbstractItemView::NoEditTriggers);
        root->addWidget(&table_);
        auto *advanced = new QHBoxLayout;
        auto *combination = new QPushButton("Vlastní kombinace…");
        auto *modifier = new QPushButton("Role modifikátoru…");
        advanced->addWidget(combination);
        advanced->addWidget(modifier);
        advanced->addStretch();
        root->addLayout(advanced);
        connect(combination, &QPushButton::clicked, this, [this] { editCombination(); });
        connect(modifier, &QPushButton::clicked, this, [this] { editModifier(); });

        auto *edit = new QHBoxLayout;
        root->addLayout(edit);
        input_.setPlaceholderText("Znak nebo název XKB, např. č nebo dead_caron");
        edit->addWidget(&input_, 1);
        auto *apply = new QPushButton("Upravit úroveň");
        auto *preview = new QPushButton("Vyzkoušet úroveň");
        auto *save = new QPushButton("Exportovat mapu XKB…");
        edit->addWidget(apply);
        edit->addWidget(preview);
        edit->addWidget(save);
        auto *installRow = new QHBoxLayout;
        installRow->addWidget(&installButton_);
        installRow->addWidget(&activateButton_);
        installRow->addWidget(&replaceButton_);
        root->addLayout(installRow);
        root->addWidget(&status_);

        auto *previewRow = new QFormLayout;
        preview_.setReadOnly(true);
        previewRow->addRow("Výsledek zkoušky", &preview_);
        auto *clear = new QPushButton("Vymazat zkoušku");
        previewRow->addRow(clear);
        root->addLayout(previewRow);

        const char *locale = std::setlocale(LC_CTYPE, "");
        if (map_.context()) {
            composeTable_.reset(xkb_compose_table_new_from_locale(map_.context(), locale ? locale : "C",
                                                                 XKB_COMPOSE_COMPILE_NO_FLAGS));
            if (composeTable_)
                compose_.reset(xkb_compose_state_new(composeTable_.get(), XKB_COMPOSE_STATE_NO_FLAGS));
        }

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
        connect(&keysBox_, &QComboBox::currentIndexChanged, this, [this] { showLevels(); });
        connect(&table_, &QTableWidget::currentCellChanged, this, [this](int row) {
            const auto *cell = table_.item(row, 1);
            input_.setText(cell ? cell->text() : QString());
        });
        connect(apply, &QPushButton::clicked, this, [this] { editLevel(); });
        connect(&input_, &QLineEdit::returnPressed, this, [this] { editLevel(); });
        connect(preview, &QPushButton::clicked, this, [this] { previewLevel(); });
        connect(open, &QPushButton::clicked, this, [this] { openMap(); });
        connect(&installButton_, &QPushButton::clicked, this, [this] { saveLayout(SaveAction::Install); });
        connect(&activateButton_, &QPushButton::clicked, this, [this] { saveLayout(SaveAction::Primary); });
        connect(&replaceButton_, &QPushButton::clicked, this, [this] { saveLayout(SaveAction::Replace); });
        connect(save, &QPushButton::clicked, this, [this] { exportMap(); });
        connect(clear, &QPushButton::clicked, this, [this] { resetPreview(); });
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

        const auto *key = static_cast<QKeyEvent *>(event);
        // Qt's Wayland and XCB keyboard backends supply an XKB keycode here.
        const auto code = key->nativeScanCode();
        if (!code || key->isAutoRepeat() || !xkb_keymap_key_get_name(currentMap(), code))
            return false;

        if (event->type() == QEvent::KeyPress && !pressedKeys_.contains(code)) {
            pressedKeys_.append(code);
            xkb_state_update_key(previewState_.get(), code, XKB_KEY_DOWN);
            refreshKeyLabels();
        } else if (event->type() == QEvent::KeyRelease && pressedKeys_.removeOne(code)) {
            xkb_state_update_key(previewState_.get(), code, XKB_KEY_UP);
            refreshKeyLabels();
        }
        return false;
    }

private:
    void populateLayouts(const QString &preferred = {})
    {
        const QSignalBlocker blocker(&layoutsBox_);
        layouts_.clear();
        layoutsBox_.clear();
        KConfig config("kxkbrc", KConfig::NoGlobals);
        const auto settings = config.group("Layout");
        const auto names = settings.readEntry("LayoutList", QStringList{});
        const auto variants = settings.readEntry("VariantList", QStringList{});
        options_ = settings.readEntry("ResetOldOptions", false)
            ? settings.readEntry("Options", QString()) : qEnvironmentVariable("XKB_DEFAULT_OPTIONS");
        model_ = settings.readEntry("Model", QStringLiteral("pc104"));
        QDBusInterface plasma("org.kde.keyboard", "/Layouts", "org.kde.KeyboardLayouts");
        int selected = -1;
        uint activeIndex = 0;
        if (plasma.isValid()) {
            const QDBusReply<uint> active = plasma.call("getLayout");
            if (active.isValid())
                activeIndex = active.value();
        }

        const auto catalog = installedLayouts();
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
            const auto prefix = uint(i) == activeIndex ? "Aktivní · " : "V KDE · ";
            layoutsBox_.addItem(prefix + layoutLabel(configured), i);
            if (configured.name == preferred || (preferred.isEmpty() && uint(i) == activeIndex))
                selected = layoutsBox_.count() - 1;
        }
        layouts_.append(catalog);
        for (const auto &layout : catalog) {
            layoutsBox_.addItem(layoutLabel(layout));
            if (selected < 0 && layout.name == preferred)
                selected = layoutsBox_.count() - 1;
        }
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
        return changes_.isEmpty() || QMessageBox::question(this, "Rozpracované úpravy",
            "Otevřít jiné rozložení a zahodit rozpracované úpravy?",
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
    }

    void openMap()
    {
        const auto path = QFileDialog::getOpenFileName(this, "Otevřít mapu XKB", {}, "Mapa XKB (*.xkb)");
        if (path.isEmpty())
            return;
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            QMessageBox::warning(this, "Otevření mapy XKB", file.errorString());
            return;
        }
        const auto text = file.readAll();
        KeyboardMap candidate;
        if (file.error() != QFileDevice::NoError || !candidate.loadFile(text)) {
            QMessageBox::warning(this, "Otevření mapy XKB",
                                 "Soubor musí obsahovat úplnou mapu XKB s jedním rozložením.");
            return;
        }
        if (!canDiscardChanges())
            return;

        int index = 0;
        while (index < layoutsBox_.count() && !layoutsBox_.itemData(index, FileMapRole).isValid())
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
        keysBox_.clear();
        changes_.clear();
        edited_.reset();
        resetPreview();
        loadedIndex_ = index;
        const auto fileMap = layoutsBox_.itemData(index, FileMapRole);
        ready_ = index >= 0 && (fileMap.isValid() ? map_.loadFile(fileMap.toByteArray())
                                                 : map_.load(layouts_.at(index), model_, options_));
        const bool canInstall = ready_ && !fileMap.isValid();
        installButton_.setEnabled(canInstall);
        activateButton_.setEnabled(canInstall);
        replaceButton_.setEnabled(canInstall && layoutsBox_.itemData(index).isValid());
        if (!ready_) {
            status_.setText("Rozložení XKB se nepodařilo načíst.");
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
        for (const auto &name : names)
            keysBox_.addItem(name, name.toLatin1());
        keysBox_.setCurrentIndex(keysBox_.findData(QByteArray("AC01")));
        status_.setText("Rozložení načteno.");
        refreshKeys();
    }

    xkb_keymap *currentMap() const
    {
        return ready_ ? (edited_ ? edited_.get() : map_.base()) : nullptr;
    }

    void syncPreviewState()
    {
        previewState_.reset(currentMap() ? xkb_state_new(currentMap()) : nullptr);
        if (previewState_) {
            for (const auto code : pressedKeys_)
                xkb_state_update_key(previewState_.get(), code, XKB_KEY_DOWN);
        }
    }

    void refreshKeyLabels()
    {
        for (auto item = buttons_.cbegin(); item != buttons_.cend(); ++item) {
            auto *button = item.value();
            const auto code = currentMap() ? xkb_keymap_key_by_name(currentMap(), item.key().constData())
                                           : XKB_KEYCODE_INVALID;
            const xkb_keysym_t *symbols = nullptr;
            const auto count = previewState_ && code != XKB_KEYCODE_INVALID
                ? xkb_state_key_get_syms(previewState_.get(), code, &symbols) : 0;
            QStringList labels;
            for (int i = 0; i < count; ++i)
                labels.append(symbolLabel(symbols[i]));
            button->setEnabled(code != XKB_KEYCODE_INVALID
                               && xkb_keymap_num_levels_for_key(currentMap(), code, 0) > 0);
            button->setText(labels.isEmpty() ? QString::fromLatin1(item.key()) : labels.join(" "));
            const bool held = pressedKeys_.contains(code);
            if (button->property("heldKey").toBool() != held) {
                button->setProperty("heldKey", held);
                button->style()->unpolish(button);
                button->style()->polish(button);
                button->update();
            }
        }
    }

    void refreshKeys()
    {
        syncPreviewState();
        refreshKeyLabels();
        showLevels();
    }

    void showLevels()
    {
        const auto row = table_.currentRow();
        const auto levels = keyLevels(currentMap(), keysBox_.currentData().toByteArray());
        table_.clearContents();
        table_.setRowCount(levels.size());
        for (int i = 0; i < levels.size(); ++i) {
            table_.setItem(i, 0, new QTableWidgetItem(levels[i].modifiers));
            table_.setItem(i, 1, new QTableWidgetItem(displaySymbols(levels[i].symbols).join(", ")));
        }
        if (!levels.isEmpty()) {
            const auto selected = qBound(0, row, int(levels.size()) - 1);
            table_.setCurrentCell(selected, 1);
            input_.setText(table_.item(selected, 1)->text());
        } else {
            input_.clear();
        }
    }

    void editLevel()
    {
        const auto key = keysBox_.currentData().toByteArray();
        const auto row = table_.currentRow();
        auto levels = keyLevels(currentMap(), key);
        if (row < 0 || row >= levels.size())
            return;

        QList<xkb_keysym_t> symbols;
        if (!parseSymbols(input_.text(), symbols)) {
            status_.setText("Zadej jeden znak, název symbolu XKB nebo prázdnou hodnotu.");
            return;
        }
        auto candidate = changes_;
        levels[row].symbols = symbols;
        candidate[key].levels = levels;
        applyEdits(std::move(candidate));
    }

    void editCombination()
    {
        const auto key = keysBox_.currentData().toByteArray();
        if (!currentMap() || key.isEmpty())
            return;
        QDialog dialog(this);
        dialog.setWindowTitle("Vlastní kombinace");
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
        output.setPlaceholderText("Výstup – znak nebo název symbolu XKB");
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
            status_.setText("Vyber aspoň jeden modifikátor a platný výstup pro běžnou klávesu.");
            return;
        }
        applyEdits(std::move(candidate));
    }

    void editModifier()
    {
        const auto key = keysBox_.currentData().toByteArray();
        if (!currentMap() || key.isEmpty())
            return;
        bool accepted = false;
        const auto role = QInputDialog::getItem(this, "Role modifikátoru",
            "Nová role nahradí dosavadní výstupy této klávesy.",
            {"Shift", "Control", "Alt", "AltGr", "Super", "Caps Lock", "Num Lock"}, 0, false, &accepted);
        if (!accepted)
            return;
        auto candidate = changes_;
        if (map_.assignModifier(candidate, key, role.toLatin1()))
            applyEdits(std::move(candidate));
    }

    void applyEdits(KeyboardMap::Changes candidate)
    {
        auto compiled = map_.compile(candidate);
        if (!compiled) {
            status_.setText("Tuto změnu nelze zkompilovat pro vybrané rozložení.");
            return;
        }
        changes_ = std::move(candidate);
        edited_ = std::move(compiled);
        status_.setText("Rozložení upraveno.");
        refreshKeys();
    }

    void resetPreview()
    {
        if (compose_)
            xkb_compose_state_reset(compose_.get());
        preview_.clear();
    }

    void previewLevel()
    {
        const auto levels = keyLevels(currentMap(), keysBox_.currentData().toByteArray());
        const auto row = table_.currentRow();
        if (row < 0 || row >= levels.size())
            return;
        for (const auto symbol : levels[row].symbols) {
            if (compose_) {
                xkb_compose_state_feed(compose_.get(), symbol);
                switch (xkb_compose_state_get_status(compose_.get())) {
                case XKB_COMPOSE_COMPOSING:
                    status_.setText("Mrtvá klávesa čeká na další znak.");
                    continue;
                case XKB_COMPOSE_COMPOSED: {
                    QByteArray result(xkb_compose_state_get_utf8(compose_.get(), nullptr, 0) + 1, '\0');
                    xkb_compose_state_get_utf8(compose_.get(), result.data(), result.size());
                    preview_.insert(QString::fromUtf8(result.constData()));
                    xkb_compose_state_reset(compose_.get());
                    status_.setText("Sekvence dokončena.");
                    continue;
                }
                case XKB_COMPOSE_CANCELLED:
                    status_.setText("Tato sekvence není v tabulce Compose.");
                    xkb_compose_state_reset(compose_.get());
                    continue;
                case XKB_COMPOSE_NOTHING:
                    break;
                }
            }
            const auto character = char32_t(xkb_keysym_to_utf32(symbol));
            if (character >= U' ' && character != U'\x7f')
                preview_.insert(QString::fromUcs4(&character, 1));
        }
    }

    void saveLayout(SaveAction action)
    {
        if (!currentMap() || layoutsBox_.itemData(loadedIndex_, FileMapRole).isValid())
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
        bool accepted = false;
        const auto name = QInputDialog::getText(this, replacing ? "Nahradit rozložení v KDE" : "Uložit nové rozložení",
                                                "Název rozložení",
                                                QLineEdit::Normal, base.description + " – vlastní", &accepted);
        if (!accepted)
            return;
        Layout saved;
        const auto error = saveUserLayout(map_, changes_, base, name, model_, options_, saved);
        if (!error.isEmpty()) {
            QMessageBox::warning(this, "Uložení rozložení", error);
            return;
        }

        changes_.clear();
        layouts_.append(saved);
        layoutsBox_.addItem(layoutLabel(saved));
        layoutsBox_.setCurrentIndex(layouts_.size() - 1);
        status_.setText("Nové rozložení je v uživatelském katalogu XKB.");
        if (action == SaveAction::Install)
            return;
        QString activationError;
        const auto result = applyPlasmaLayout(saved, base, replaceIndex, [this, replacing] {
            QMessageBox box(QMessageBox::Question, replacing ? "Nahrazení rozložení" : "Hlavní rozložení",
                            "Ponechat nové rozložení? Původní rozložení se obnoví za 15 sekund.",
                            QMessageBox::Yes | QMessageBox::No, this);
            box.button(QMessageBox::Yes)->setText("Ponechat");
            box.button(QMessageBox::No)->setText("Vrátit");
            box.setDefaultButton(QMessageBox::No);
            QTimer::singleShot(15000, &box, [&box] { box.done(QMessageBox::No); });
            return box.exec() == QMessageBox::Yes;
        }, [this, replacing] {
            return QMessageBox::question(this, "Použít po přihlášení",
                replacing ? "KDE nové rozložení v této relaci nenačetlo. Nahradit položku od příštího přihlášení?"
                          : "KDE nové rozložení v této relaci nenačetlo. Nastavit ho jako hlavní od příštího přihlášení?",
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
        }, activationError);
        populateLayouts(saved.name);
        load(layoutsBox_.currentIndex());
        switch (result) {
        case PlasmaLayoutResult::Active:
            status_.setText(replacing ? "Vybraná položka v KDE byla nahrazena."
                                      : "Rozložení je aktivní a nastavené jako hlavní v KDE.");
            break;
        case PlasmaLayoutResult::Deferred:
            status_.setText(replacing ? "Nahrazení se použije po příštím přihlášení."
                                      : "Hlavní rozložení se použije po příštím přihlášení.");
            break;
        case PlasmaLayoutResult::Restored:
            status_.setText("Původní nastavení KDE bylo obnoveno. Nové rozložení je uložené.");
            break;
        case PlasmaLayoutResult::Failed:
            QMessageBox::warning(this, "Nastavení rozložení", activationError);
            break;
        }
    }

    void exportMap()
    {
        if (!currentMap())
            return;
        const auto path = QFileDialog::getSaveFileName(this, "Exportovat mapu XKB", {}, "Mapa XKB (*.xkb)");
        if (path.isEmpty())
            return;
        const std::unique_ptr<char, decltype(&std::free)> data(
            xkb_keymap_get_as_string(currentMap(), XKB_KEYMAP_FORMAT_TEXT_V1), std::free);
        QSaveFile file(path);
        if (!data || !file.open(QIODevice::WriteOnly)
            || file.write(data.get()) != qint64(qstrlen(data.get())) || !file.commit()) {
            status_.setText("Mapu se nepodařilo uložit.");
            return;
        }
        status_.setText("Mapa XKB uložena.");
    }

    KeyboardMap map_;
    QList<xkb_keycode_t> pressedKeys_;
    std::unique_ptr<xkb_state, decltype(&xkb_state_unref)> previewState_{nullptr, xkb_state_unref};
    KeymapPtr edited_;
    KeyboardMap::Changes changes_;
    QList<Layout> layouts_;
    QString options_;
    QString model_;
    QMap<QByteArray, QPushButton *> buttons_;
    QComboBox layoutsBox_;
    QPushButton installButton_{"Uložit nové rozložení…"};
    QPushButton activateButton_{"Uložit a nastavit jako hlavní…"};
    QPushButton replaceButton_{"Nahradit vybrané rozložení v KDE…"};
    QComboBox keysBox_;
    QTableWidget table_;
    QLineEdit input_;
    QLineEdit preview_;
    QLabel status_;
    int loadedIndex_ = -1;
    bool ready_ = false;
    std::unique_ptr<xkb_compose_table, decltype(&xkb_compose_table_unref)> composeTable_{nullptr, xkb_compose_table_unref};
    std::unique_ptr<xkb_compose_state, decltype(&xkb_compose_state_unref)> compose_{nullptr, xkb_compose_state_unref};
};
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    Editor window;
    window.resize(1150, 660);
    window.show();
    if (app.arguments().contains("--smoke-test")) {
        app.processEvents();
        return window.loaded() ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    return app.exec();
}
