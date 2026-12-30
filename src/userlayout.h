#pragma once

#include "keymap.h"

// An imported map ignores base. Keys that the system defines after the layout are listed in systemKeys.
QString saveUserLayout(const KeyboardMap &map, const KeyboardMap::Changes &changes,
                       const Layout &base, const QString &name, const QString &model,
                       const QString &options, Layout &saved,
                       QStringList *systemKeys = nullptr);
