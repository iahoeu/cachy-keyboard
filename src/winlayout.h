#pragma once

#include "keymap.h"
#include "windll.h"

#include <QSet>
#include <xkbcommon/xkbcommon-compose.h>

#include <thread>

// Maps a Windows scan code + extended flag to an evdev/XKB keycode.
xkb_keycode_t windowsScanCodeToXkb(quint32 scanCode, bool extended);

// Feeds a key event to the state once. Windows repeats presses of held keys, and XKB counts
// every press of a modifier, so a repeat would leave it held. Returns false for a repeat.
bool trackKey(xkb_state *state, QSet<xkb_keycode_t> &down, xkb_keycode_t code, bool pressed);

// Exports the keymap (first layout) to a Microsoft Keyboard Layout Creator (.klc) file.
bool exportKlcFile(xkb_keymap *map, const QString &path, const QString &layoutName, QString &error);

#ifdef Q_OS_WIN
struct WindowsLayout {
    Layout xkb;
    QString windowsName;
    QString klid;
    // False when only the language matched, e.g. for a custom layout DLL.
    bool exact = true;
    // Installed by Cachy Keyboard, so it can be replaced or uninstalled.
    bool cachy = false;
};

// Layouts in the user's Windows input list that have an XKB counterpart; activeIndex is the current one or -1.
QList<WindowsLayout> windowsLayouts(int &activeIndex);

// A complete XKB keymap with the characters of the layout DLL registered under klid.
QByteArray windowsLayoutKeymap(const QString &klid, QString &error);

// The same for a layout DLL file; a bare file name is taken from System32.
QByteArray layoutDllKeymap(const QString &file, QString name, QString &error);

// Windows language identifier for an XKB layout name, or the language of the active layout.
quint16 windowsLanguage(const QString &xkbName);

// Copies the layout DLLs to the system, registers them and adds the layout to the user's input list.
// Asks for administrator rights. An empty klid installs a new layout and returns its identifier.
bool installWindowsLayout(const LayoutDlls &dlls, const QString &name, quint16 language, QString &klid, QString &error);

// Removes a layout installed by installWindowsLayout from the input list and the system.
bool uninstallWindowsLayout(const QString &klid, QString &error);

// The administrator part of installing and uninstalling: the arguments after "--layout-admin".
int runLayoutAdmin(const QStringList &arguments);

class WindowsHookController {
public:
    WindowsHookController() = default;
    ~WindowsHookController();

    WindowsHookController(const WindowsHookController &) = delete;
    WindowsHookController &operator=(const WindowsHookController &) = delete;

    bool start(xkb_keymap *map, xkb_compose_table *composeTable, QString &error);
    void stop();
    bool isActive() const;

private:
    std::thread thread_;
    unsigned long threadId_ = 0;
};
#endif
