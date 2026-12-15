#pragma once

#include <QString>

namespace ls {

enum class Lang {
    En = 0,
    Tr = 1,
    Fr = 2,
    Es = 3,
    Pt = 4,
    De = 5,
    Zh = 6,
    Ja = 7,
    Hi = 8
};

class I18n {
public:
    static void setLanguage(const QString& setting); // "System", "en", "tr", "fr", "es", "pt", "de", "zh", "ja", "hi"
    static Lang currentLang();
    static QString tr(const char* key);
};

} // namespace ls
