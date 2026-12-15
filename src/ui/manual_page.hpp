#pragma once

#include <QLabel>
#include <QWidget>

namespace ls {

class ManualPage : public QWidget {
    Q_OBJECT
public:
    explicit ManualPage(QWidget* parent = nullptr);
    void retranslate();

private:
    QLabel* m_title = nullptr;
    QLabel* m_body = nullptr;
};

} // namespace ls
