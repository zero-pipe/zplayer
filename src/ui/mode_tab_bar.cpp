#include "ui/mode_tab_bar.h"

#include <QPainter>
#include <QMouseEvent>
#include <QEvent>
#include <QFontMetrics>
#include <QColor>
#include "ui/theme.h"
#include "ui/icons.h"

namespace zp {
namespace {
constexpr int kTabCount = 2;
constexpr int kUnderlineHeight = 2;
} // namespace

ModeTabBar::ModeTabBar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("ModeTabBar"));
    setFixedHeight(42);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover, true);

    // Custom-painted: repaint on theme changes so tab text never stays dark
    // on the light background (or vice versa).
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged,
            this, static_cast<void (QWidget::*)()>(&QWidget::update));
}

QRect ModeTabBar::tabRect(int index) const
{
    const int w = width() / kTabCount;
    return QRect(index * w, 0, w, height());
}

QString ModeTabBar::tabText(int index) const
{
    return index == 0 ? tr("实时预览") : tr("录像回放");
}

void ModeTabBar::setCurrentIndex(int index)
{
    if (index < 0 || index >= kTabCount || index == m_current) {
        return;
    }
    m_current = index;
    update();
    emit currentModeChanged(index);
}

void ModeTabBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const ThemeTokens &tk = ThemeManager::instance().tokens();
    const bool dark = ThemeManager::instance().presetName() == QLatin1String("dark");
    // 当前项用主题蓝（更贴近顶部全局导航）；其他项低调灰，hover 略提亮。
    const QColor hoverText = dark ? QColor(0xC3, 0xCE, 0xDA) : tk.text;

    for (int i = 0; i < kTabCount; ++i) {
        const QRect r = tabRect(i);
        const bool active = (i == m_current);
        const bool hover = (i == m_hover) && !active;

        QColor col = active ? tk.accent : tk.text2;
        if (hover) {
            col = hoverText;
        }

        // 图标 + 文字组合，整体在 Tab 内居中。
        QFont f = font();
        f.setPixelSize(13);
        f.setBold(active);
        p.setFont(f);
        const QFontMetrics fm(f);
        const QString txt = tabText(i);
        const int iconSz = 16;
        const int gap = 6;
        const int total = iconSz + gap + fm.horizontalAdvance(txt);
        const int x = r.left() + (r.width() - total) / 2;
        const int cy = r.height() / 2;

        const icons::Glyph g = (i == 0) ? icons::VideoCam : icons::Clock;
        p.drawPixmap(x, cy - iconSz / 2, icons::glyph(g, col, iconSz));

        p.setPen(col);
        p.drawText(QRect(x + iconSz + gap, 0, fm.horizontalAdvance(txt) + 4, r.height()),
                   Qt::AlignVCenter | Qt::AlignLeft, txt);

        // 底部高亮下划线：当前项用主题蓝。
        if (active) {
            const QRect line(x, height() - kUnderlineHeight, total, kUnderlineHeight);
            p.fillRect(line, tk.accent);
        }
    }
}

void ModeTabBar::mouseMoveEvent(QMouseEvent *event)
{
    const int index = event->pos().x() / (width() / kTabCount);
    const int hover = (index >= 0 && index < kTabCount) ? index : -1;
    if (hover != m_hover) {
        m_hover = hover;
        update();
    }
}

void ModeTabBar::leaveEvent(QEvent *)
{
    if (m_hover != -1) {
        m_hover = -1;
        update();
    }
}

void ModeTabBar::mousePressEvent(QMouseEvent *event)
{
    const int index = event->pos().x() / (width() / kTabCount);
    if (index >= 0 && index < kTabCount) {
        setCurrentIndex(index);
    }
}

} // namespace zp
