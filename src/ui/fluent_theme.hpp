#pragma once

#include <QApplication>
#include <QString>

namespace ls {

class FluentTheme {
public:
    static bool isDark(const QString& themeSetting);
    static void apply(QApplication& app, const QString& themeSetting);
};

} // namespace ls
