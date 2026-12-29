#pragma once

#include "keymap.h"

#include <functional>
#include <optional>

enum class PlasmaLayoutResult { Active, Deferred, Restored, Failed };

PlasmaLayoutResult applyPlasmaLayout(const Layout &saved, const Layout &source, std::optional<int> replaceIndex,
                                   const std::function<bool()> &confirm,
                                   const std::function<bool()> &defer, QString &error);
