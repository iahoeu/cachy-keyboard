#pragma once

#include <QString>
#include <xkbcommon/xkbcommon-compose.h>

#include <memory>

using ComposeTable = std::unique_ptr<xkb_compose_table, decltype(&xkb_compose_table_unref)>;

QString userComposePath();
QString readComposeRules(const QString &path, QString &rules);
ComposeTable applyComposeRules(const QString &path, const QString &rules, const QByteArray &locale,
                               bool save, QString &error);
