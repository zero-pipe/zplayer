#include "ui/toast.h"

#include <QLabel>
#include <QStyle>
#include <QTimer>
#include <QVariant>

namespace zp {

Toast::Toast(QObject *parent)
    : QObject(parent)
    , m_timer(new QTimer(this))
{
    m_timer->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, &Toast::clearMessage);
}

void Toast::addTarget(QLabel *label)
{
    if (!label || m_labels.contains(label)) {
        return;
    }
    label->setObjectName(QStringLiteral("StatusBarMessage"));
    label->setAlignment(Qt::AlignCenter);
    label->setVisible(false);
    m_labels.append(label);
}

void Toast::setPersistentText(const QString &text)
{
    // No always-on bar: remember the text but don't keep it on screen.
    m_persistent = text;
}

void Toast::showMessage(const QString &text, Kind kind, int msecs)
{
    if (m_labels.isEmpty()) {
        return;
    }
    const char *k = kind == Success ? "success" : (kind == Error ? "error" : "info");
    for (QLabel *label : m_labels) {
        label->setText(text);
        label->setProperty("kind", QString::fromLatin1(k));
        label->style()->unpolish(label);
        label->style()->polish(label);
        label->setVisible(true);
    }
    m_timer->start(msecs);
}

void Toast::clearMessage()
{
    for (QLabel *label : m_labels) {
        label->hide();
    }
}

} // namespace zp
