#ifndef ZP_TOAST_H
#define ZP_TOAST_H

#include <QList>
#include <QObject>

QT_BEGIN_NAMESPACE
class QLabel;
class QTimer;
QT_END_NAMESPACE

namespace zp {

// Transient feedback shown inline at the right end of the canvas footer bars.
// Each target label is filled with the message and auto-hidden after a few
// seconds; hidden labels take no layout space, so there is no floating overlay
// covering the video tiles or their borders.
class Toast : public QObject {
    Q_OBJECT
public:
    enum Kind { Info, Success, Error };

    explicit Toast(QObject *parent = nullptr);

    // Register a label (created by the window, placed in a footer bar) that
    // receives transient messages. Labelled widgets stay hidden until a
    // message arrives.
    void addTarget(QLabel *label);

    void showMessage(const QString &text, Kind kind = Info, int msecs = 3000);

    // Kept for API compatibility: stores the text but does not keep it on
    // screen (no always-on feedback area any more).
    void setPersistentText(const QString &text);

private:
    void clearMessage();

    QList<QLabel *> m_labels;
    QTimer *m_timer = nullptr;
    QString m_persistent;
};

} // namespace zp

#endif // ZP_TOAST_H
