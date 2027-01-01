#pragma once

#include "keymap.h"

#include <xkbcommon/xkbcommon-compose.h>

// Windows keyboard layout DLLs with the KBDTABLES of kbd.h, built from the first layout of a keymap.
struct LayoutDlls {
    QByteArray native; // x64 image for System32
    QByteArray wow64;  // 32-bit image with 64-bit tables for SysWOW64
};

// fileName is the DLL name recorded in the export directory. Dead keys compose by the compose table.
bool buildLayoutDlls(xkb_keymap *map, xkb_compose_table *compose, const QByteArray &fileName,
                     LayoutDlls &dlls, QString &error);
