#pragma once

#include "keymap.h"

#include <functional>

enum class PlasmaLayoutResult { Active, Deferred, Restored, Failed };

PlasmaLayoutResult setPrimaryLayout(const Layout &saved, const Layout &fallback,
                                   const std::function<bool()> &confirm,
                                   const std::function<bool()> &defer, QString &error);
