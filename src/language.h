#pragma once

#include <QString>

inline bool englishUi = false;

// Text of the user interface in the selected language.
inline QString L(const char *czech, const char *english)
{
    return QString::fromUtf8(englishUi ? english : czech);
}
