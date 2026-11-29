#include "ui/playback_timeline.h"

#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QDateTime>
#include <QToolTip>
#include <limits>
#include "ui/theme.h"

namespace zp {

PlaybackTimeline::PlaybackTimeline(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(44);

    // Custom-painted: the global stylesheet cannot restyle this widget, so
    // repaint explicitly when the theme preset changes.
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged,
            this, static_cast<void (QWidget::*)()>(&QWidget::update));
}

void PlaybackTimeline::setDay(qint64 dayStartMs, qint64 dayEndMs)
{
    m_dayStart = dayStartMs;
    m_dayEnd = dayEndMs > dayStartMs ? dayEndMs : dayStartMs + 1;
    m_pos = dayStartMs;
    update();
}

void PlaybackTimeline::setSegments(const QList<RecordingSegment> &segments)
{
    m_segs = segments;
    update();
}

void PlaybackTimeline::setPosition(qint64 posMs)
{
    m_pos = posMs;
    update();
}

void PlaybackTimeline::setActiveSegment(qlonglong recordId)
{
    if (m_activeRecordId == recordId) {
        return;
    }
    m_activeRecordId = recordId;
    update();
}

const RecordingSegment *PlaybackTimeline::segmentAt(qint64 ms) const
{
    for (const RecordingSegment &s : m_segs) {
        if (ms >= s.startMs && ms < s.endMs) {
            return &s;
        }
    }
    return nullptr;
}

int PlaybackTimeline::segmentIndexAt(qint64 ms) const
{
    for (int i = 0; i < m_segs.size(); ++i) {
        const RecordingSegment &s = m_segs.at(i);
        if (ms >= s.startMs && ms < s.endMs) {
            return i;
        }
    }
    // 落在空隙：取最近的片段（之前优先于之后），让"拖哪里播哪里"总有着落。
    int best = -1;
    qint64 bestGap = std::numeric_limits<qint64>::max();
    for (int i = 0; i < m_segs.size(); ++i) {
        const RecordingSegment &s = m_segs.at(i);
        const qint64 gap = ms < s.startMs ? s.startMs - ms : ms - s.endMs;
        if (gap < bestGap) {
            bestGap = gap;
            best = i;
        }
    }
    return best;
}

QString PlaybackTimeline::segmentTip(qint64 ms) const
{
    const int idx = segmentIndexAt(ms);
    if (idx < 0) {
        return QDateTime::fromMSecsSinceEpoch(ms).toString(QStringLiteral("HH:mm:ss"));
    }
    const RecordingSegment &s = m_segs.at(idx);
    const QString when = QDateTime::fromMSecsSinceEpoch(ms)
                             .toString(QStringLiteral("HH:mm:ss"));
    const QString range = QStringLiteral("%1 - %2")
        .arg(QDateTime::fromMSecsSinceEpoch(s.startMs).toString(QStringLiteral("HH:mm:ss")),
             QDateTime::fromMSecsSinceEpoch(s.endMs).toString(QStringLiteral("HH:mm:ss")));
    if (ms >= s.startMs && ms < s.endMs) {
        return QStringLiteral("%1 · 片段 %2").arg(when, range);
    }
    return QStringLiteral("%1 · 最近片段 %2").arg(when, range);
}

qint64 PlaybackTimeline::xToMs(int x) const
{
    const double w = qMax(1, width());
    double ratio = double(x) / w;
    ratio = qBound(0.0, ratio, 1.0);
    return m_dayStart + qint64(ratio * double(m_dayEnd - m_dayStart));
}

int PlaybackTimeline::msToX(qint64 ms) const
{
    const qint64 span = qMax<qint64>(1, m_dayEnd - m_dayStart);
    double ratio = double(ms - m_dayStart) / double(span);
    ratio = qBound(0.0, ratio, 1.0);
    return int(ratio * width());
}

void PlaybackTimeline::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const int W = width();
    const int H = height();
    const ThemeTokens &tk = ThemeManager::instance().tokens();

    // 背景：与面板同色，轨道是一条独立的圆角胶囊。
    p.fillRect(rect(), tk.timelineBg);

    const int padX = 8;
    const int trackTop = 6;
    const int trackBot = H - 6;
    const QRectF track(padX, trackTop, qMax(1, W - 2 * padX), trackBot - trackTop);
    const qreal radius = 7;

    const qint64 span = qMax<qint64>(1, m_dayEnd - m_dayStart);
    auto msToXp = [&](qint64 ms) {
        double r = double(ms - m_dayStart) / double(span);
        r = qBound(0.0, r, 1.0);
        return int(track.left() + r * track.width());
    };

    p.setPen(Qt::NoPen);
    p.setBrush(tk.timelineTrack);
    p.drawRoundedRect(track, radius, radius);

    // 录像片段：统一蓝色（不再区分常规/告警）；当前播放段加深以示高亮。
    p.save();
    QPainterPath clip;
    clip.addRoundedRect(track, radius, radius);
    p.setClipPath(clip);
    for (const RecordingSegment &s : m_segs) {
        const qint64 a = qMax(s.startMs, m_dayStart);
        const qint64 b = qMin(s.endMs, m_dayEnd);
        if (b <= a) continue;
        const int x1 = msToXp(a);
        int x2 = msToXp(b);
        if (x2 <= x1) x2 = x1 + 1;
        const bool active = s.recordId != 0 && s.recordId == m_activeRecordId;
        QColor c = active ? tk.accent : tk.timelineClip;
        c.setAlpha(active ? 235 : 150);
        p.setBrush(c);
        p.drawRect(QRectF(x1, track.top(), x2 - x1, track.height()));
    }
    p.restore();

    // 小时刻度标签：叠放在轨道底部。
    QFont f = p.font();
    f.setPixelSize(10);
    p.setFont(f);
    p.setPen(tk.timelineTick);
    const qint64 hourMs = 3600LL * 1000;
    for (qint64 t = m_dayStart; t <= m_dayEnd; t += hourMs) {
        int x = msToXp(t) + 2;
        x = qBound(int(track.left()) + 2, x, int(track.right()) - 38);
        const int hh = int((t - m_dayStart) / hourMs);
        const QString label = QStringLiteral("%1:00").arg(hh, 2, 10, QLatin1Char('0'));
        p.drawText(QRect(x, int(track.bottom()) - 15, 36, 13),
                   Qt::AlignLeft | Qt::AlignVCenter, label);
    }

    // 播放头：红色竖线 + 顶部圆点（HTML 风格）。
    const int px = msToXp(m_pos);
    p.setPen(QPen(tk.timelinePlayhead, 2));
    p.drawLine(px, int(track.top()), px, int(track.bottom()));
    p.setBrush(tk.timelinePlayhead);
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(px, track.top() + 5), 3.5, 3.5);
}

void PlaybackTimeline::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        return;
    }
    m_dragging = true;
    m_pos = xToMs(int(event->localPos().x()));
    update();
}

void PlaybackTimeline::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging) {
        m_pos = xToMs(int(event->localPos().x()));
        update();
    }
    // 悬停也提示会落到哪个片段；拖动中只更新预览，真正起播在 release。
    QToolTip::showText(event->globalPos(), segmentTip(xToMs(int(event->localPos().x()))), this);
}

void PlaybackTimeline::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_dragging) {
        return;
    }
    m_dragging = false;
    m_pos = xToMs(int(event->localPos().x()));
    update();
    emit seekRequested(m_pos);
}

void PlaybackTimeline::leaveEvent(QEvent *)
{
    QToolTip::hideText();
}

} // namespace zp
