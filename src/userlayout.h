#pragma once

#include "keymap.h"

QString saveUserLayout(const KeyboardMap &map, const KeyboardMap::Changes &changes,
                       const Layout &base, const QString &name, const QString &model,
                       const QString &options, Layout &saved);
