#include "ui/manual_page.hpp"
#include "core/i18n.hpp"
#include "ui/fluent_widgets.hpp"

#include <QVBoxLayout>

namespace ls {

ManualPage::ManualPage(QWidget* parent) : QWidget(parent) {
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(24, 14, 24, 24);
    lay->setSpacing(14);
    lay->setAlignment(Qt::AlignTop);

    m_title = new QLabel(this);
    m_title->setObjectName("PageTitle");
    lay->addWidget(m_title);

    auto* card = new FluentCard("Lossless Scaling Linux", this);
    m_body = new QLabel(card);
    m_body->setObjectName("RowLabel");
    m_body->setWordWrap(true);
    m_body->setTextInteractionFlags(Qt::TextSelectableByMouse);
    card->addWidget(m_body);

    lay->addWidget(card);
    lay->addStretch(1);

    retranslate();
}

void ManualPage::retranslate() {
    m_title->setText(I18n::tr("ManualTitle"));
    m_body->setText(I18n::tr("ManualBody"));
}

} // namespace ls
