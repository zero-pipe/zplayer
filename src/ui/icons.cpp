#include "ui/icons.h"
#include "ui/theme.h"

#include <QPainter>
#include <QPainterPath>
#include <QVector>
#include <QPolygonF>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QtMath>

namespace zp {
namespace icons {

namespace {
ThemeTokens tokens() { return ThemeManager::instance().tokens(); }
} // namespace

QPixmap folderPixmap(const QColor &color, int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = size;
    QPainterPath path;
    path.moveTo(s * 0.10, s * 0.26);
    path.lineTo(s * 0.40, s * 0.26);
    path.lineTo(s * 0.48, s * 0.36);
    path.lineTo(s * 0.90, s * 0.36);
    path.lineTo(s * 0.90, s * 0.80);
    path.lineTo(s * 0.10, s * 0.80);
    path.closeSubpath();

    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawPath(path);
    return pm;
}

QPixmap cameraPixmap(const QColor &color, int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = size;
    p.setPen(Qt::NoPen);

    QColor body = color;
    body.setAlpha(230);
    p.setBrush(body);
    p.drawRoundedRect(QRectF(s * 0.10, s * 0.28, s * 0.58, s * 0.40), s * 0.12, s * 0.12);

    QColor lens = tokens().bgPanel;
    lens.setAlpha(240);
    p.setBrush(lens);
    p.drawEllipse(QPointF(s * 0.30, s * 0.48), s * 0.12, s * 0.12);
    p.setBrush(color);
    p.drawEllipse(QPointF(s * 0.30, s * 0.48), s * 0.05, s * 0.05);

    QPainterPath tri;
    tri.moveTo(s * 0.70, s * 0.38);
    tri.lineTo(s * 0.90, s * 0.30);
    tri.lineTo(s * 0.90, s * 0.66);
    tri.lineTo(s * 0.70, s * 0.58);
    tri.closeSubpath();
    p.setBrush(body);
    p.drawPath(tri);

    return pm;
}

QPixmap playPause(bool playing, const QColor &color, int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    const qreal s = size;
    if (playing) {
        p.drawRoundedRect(QRectF(s * 0.30, s * 0.22, s * 0.14, s * 0.56), 1.5, 1.5);
        p.drawRoundedRect(QRectF(s * 0.56, s * 0.22, s * 0.14, s * 0.56), 1.5, 1.5);
    } else {
        QPainterPath tri;
        tri.moveTo(s * 0.32, s * 0.20);
        tri.lineTo(s * 0.82, s * 0.50);
        tri.lineTo(s * 0.32, s * 0.80);
        tri.closeSubpath();
        p.drawPath(tri);
    }
    return pm;
}

QPixmap dot(const QColor &color, int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawEllipse(QRectF(0, 0, size, size));
    return pm;
}

QIcon folder(bool online)
{
    const ThemeTokens t = tokens();
    const QColor col = online ? t.accent : t.text2;
    QIcon icon;
    icon.addPixmap(folderPixmap(col, 16), QIcon::Normal);
    icon.addPixmap(folderPixmap(col, 20), QIcon::Normal);
    return icon;
}

QIcon camera(bool online)
{
    const ThemeTokens t = tokens();
    const QColor col = online ? t.success : t.muted;
    QIcon icon;
    icon.addPixmap(cameraPixmap(col, 16), QIcon::Normal);
    icon.addPixmap(cameraPixmap(col, 20), QIcon::Normal);
    return icon;
}

// Zeroo Player mark: Google-blue rounded tile, a white ring and the play
// triangle. Drawn from the 32-unit brand grid so every size stays crisp.
// (The old near-black tile read as an unrelated dark blob against both the
// light title bar and the dark theme; the blue tile follows the Google
// product palette like the rest of the Zeroo marks.)
QPixmap appLogo(int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(size / 32.0, size / 32.0);

    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x1A, 0x73, 0xE8));
    p.drawRoundedRect(QRectF(0, 0, 32, 32), 8, 8);

    QPen ring(Qt::white, 2.6);
    p.setPen(ring);
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(16, 16), 9.5, 9.5);

    QPainterPath tri;
    tri.moveTo(14.2, 12.6);
    tri.cubicTo(14.2, 12.2, 14.65, 11.95, 15.0, 12.16);
    tri.lineTo(20.2, 15.32);
    tri.cubicTo(20.52, 15.52, 20.52, 15.98, 20.2, 16.18);
    tri.lineTo(15.0, 19.34);
    tri.cubicTo(14.65, 19.55, 14.2, 19.3, 14.2, 18.9);
    tri.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawPath(tri);

    return pm;
}

namespace {

void strokePath(QPainter &p, const QPainterPath &path, const QColor &col, qreal w)
{
    QPen pen(col, w);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
}

} // namespace

QPixmap glyph(Glyph g, const QColor &color, int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = size;
    const qreal k = s / 24.0;      // scale from a 24x24 design grid
    const qreal w = 1.8 * k;
    p.scale(k, k);

    QPainterPath path;
    // Glyphs drawn as a solid silhouette (filled with the theme colour) rather
    // than a stroked outline.
    QPainterPath filledPath;
    // Extra ink a single stroked path cannot express: dashed selection corners
    // (region select) and filled noise dots (denoise).
    QPainterPath dashedPath;
    QVector<QPointF> dots;
    switch (g) {
    case User:
        path.addEllipse(QPointF(12, 8), 4, 4);
        path.moveTo(4, 20);
        path.cubicTo(4, 15.5, 8, 14, 12, 14);
        path.cubicTo(16, 14, 20, 15.5, 20, 20);
        break;
    case Lock:
        path.addRoundedRect(QRectF(5, 10, 14, 10), 2, 2);
        path.moveTo(8, 10);
        path.lineTo(8, 7);
        path.cubicTo(8, 4.2, 16, 4.2, 16, 7);
        path.lineTo(16, 10);
        break;
    case Eye:
        path.moveTo(2, 12);
        path.cubicTo(5.5, 5.5, 18.5, 5.5, 22, 12);
        path.cubicTo(18.5, 18.5, 5.5, 18.5, 2, 12);
        path.closeSubpath();
        path.addEllipse(QPointF(12, 12), 3, 3);
        break;
    case Gear: {
        // Solid cog wheel: eight flat-topped teeth around a ring with a
        // punched centre hole (matches the reference gear mark).
        const QPointF c(12, 12);
        const qreal tipR = 10.2;    // tooth tip radius
        const qreal rootR = 7.45;   // valley / root radius
        const int teeth = 8;
        const qreal step = 2 * M_PI / teeth;
        const qreal half = step * 0.19;   // half angular width of a tooth tip
        const qreal slope = step * 0.12;  // angular width of a tooth flank
        auto pt = [&](qreal rad, qreal ang) {
            return QPointF(c.x() + std::cos(ang) * rad,
                           c.y() + std::sin(ang) * rad);
        };
        QPolygonF cog;
        for (int i = 0; i < teeth; ++i) {
            const qreal a = -M_PI / 2 + i * step;
            cog << pt(tipR, a - half) << pt(tipR, a + half)
                << pt(rootR, a + half + slope)
                << pt(rootR, a + step - half - slope);
        }
        filledPath.addPolygon(cog);
        QPainterPath bore;
        bore.addEllipse(c, 3.15, 3.15);
        filledPath = filledPath.subtracted(bore);
        break;
    }
    case Search:
        path.addEllipse(QPointF(11, 11), 7, 7);
        path.moveTo(16, 16);
        path.lineTo(21, 21);
        break;
    case Grid1:
        path.addRoundedRect(QRectF(4, 4, 16, 16), 2, 2);
        break;
    case Grid4:
        path.addRoundedRect(QRectF(4, 4, 7, 7), 1, 1);
        path.addRoundedRect(QRectF(13, 4, 7, 7), 1, 1);
        path.addRoundedRect(QRectF(4, 13, 7, 7), 1, 1);
        path.addRoundedRect(QRectF(13, 13, 7, 7), 1, 1);
        break;
    case Grid9:
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
                path.addRect(QRectF(4 + c * 6, 4 + r * 6, 4, 4));
        break;
    case Close:
        path.moveTo(6, 6); path.lineTo(18, 18);
        path.moveTo(18, 6); path.lineTo(6, 18);
        break;
    case Expand:
        path.moveTo(4, 9); path.lineTo(4, 4); path.lineTo(9, 4);
        path.moveTo(20, 9); path.lineTo(20, 4); path.lineTo(15, 4);
        path.moveTo(4, 15); path.lineTo(4, 20); path.lineTo(9, 20);
        path.moveTo(20, 15); path.lineTo(20, 20); path.lineTo(15, 20);
        break;
    case Refresh:
        path.arcMoveTo(QRectF(3, 3, 18, 18), 60);
        path.arcTo(QRectF(3, 3, 18, 18), 60, 300);
        path.moveTo(18.5, 3);
        path.lineTo(19, 7.5);
        path.lineTo(14.5, 7);
        break;
    case ChevronDown:
        path.moveTo(6, 9); path.lineTo(12, 15); path.lineTo(18, 9);
        break;
    case ArrowRight:
        path.moveTo(5, 12); path.lineTo(19, 12);
        path.moveTo(13, 6); path.lineTo(19, 12); path.lineTo(13, 18);
        break;
    case Sun: {
        path.addEllipse(QPointF(12, 12), 4, 4);
        for (int i = 0; i < 8; ++i) {
            const qreal a = i * M_PI / 4.0;
            path.moveTo(12 + std::cos(a) * 7.0, 12 + std::sin(a) * 7.0);
            path.lineTo(12 + std::cos(a) * 9.5, 12 + std::sin(a) * 9.5);
        }
        break;
    }
    case Moon:
        path.moveTo(14.5, 3.5);
        path.cubicTo(8.0, 4.5, 6.0, 11.0, 8.5, 15.5);
        path.cubicTo(10.5, 19.0, 15.0, 19.5, 18.5, 17.0);
        path.cubicTo(12.5, 17.5, 9.5, 11.5, 14.5, 3.5);
        break;
    case WinMin:
        path.moveTo(7, 12);
        path.lineTo(17, 12);
        break;
    case WinMax:
        path.addRoundedRect(QRectF(7, 7, 10, 10), 1.5, 1.5);
        break;
    case WinRestore: {
        // Back window (partial outline) + front window.
        path.moveTo(9, 7);
        path.lineTo(17, 7);
        path.lineTo(17, 15);
        path.addRoundedRect(QRectF(7, 9, 8, 8), 1.5, 1.5);
        break;
    }
    case AiScan: {
        // Shield + check: AI screening / inspection.
        path.moveTo(12, 3);
        path.lineTo(19, 6);
        path.lineTo(19, 12);
        path.cubicTo(19, 16.5, 16, 19.5, 12, 21);
        path.cubicTo(8, 19.5, 5, 16.5, 5, 12);
        path.lineTo(5, 6);
        path.closeSubpath();
        path.moveTo(9, 12);   path.lineTo(11, 14); path.lineTo(15, 10);
        break;
    }
    case FastSkip:
        path.moveTo(5, 7);  path.lineTo(11, 12); path.lineTo(5, 17);
        path.moveTo(12, 7); path.lineTo(18, 12); path.lineTo(12, 17);
        break;
    case Ocr:
        // OCR frame (four corners) + text lines.
        path.moveTo(4, 8);   path.lineTo(4, 5);
        path.cubicTo(4, 4.45, 4.45, 4, 5, 4);     path.lineTo(8, 4);
        path.moveTo(16, 4);  path.lineTo(19, 4);
        path.cubicTo(19.55, 4, 20, 4.45, 20, 5);  path.lineTo(20, 8);
        path.moveTo(20, 16); path.lineTo(20, 19);
        path.cubicTo(20, 19.55, 19.55, 20, 19, 20); path.lineTo(16, 20);
        path.moveTo(8, 20);  path.lineTo(5, 20);
        path.cubicTo(4.45, 20, 4, 19.55, 4, 19);  path.lineTo(4, 16);
        path.moveTo(8, 9);   path.lineTo(16, 9);
        path.moveTo(8, 13);  path.lineTo(14, 13);
        path.moveTo(8, 17);  path.lineTo(12, 17);
        break;
    case Roi:
        // Dashed selection corners + pointer: draw a region by hand.
        dashedPath.moveTo(4, 8);   dashedPath.lineTo(4, 5);   dashedPath.lineTo(7, 5);
        dashedPath.moveTo(17, 5);  dashedPath.lineTo(20, 5);  dashedPath.lineTo(20, 8);
        dashedPath.moveTo(20, 16); dashedPath.lineTo(20, 19); dashedPath.lineTo(17, 19);
        dashedPath.moveTo(7, 19);  dashedPath.lineTo(4, 19);  dashedPath.lineTo(4, 16);
        path.moveTo(11, 11);  path.lineTo(18, 13.5); path.lineTo(15, 15);
        path.lineTo(13.5, 18); path.closeSubpath();
        break;
    case Magnify:
        path.addEllipse(QPointF(10.5, 10.5), 6, 6);
        path.moveTo(15, 15);  path.lineTo(20.5, 20.5);
        path.moveTo(10.5, 7.8); path.lineTo(10.5, 13.2);
        path.moveTo(7.8, 10.5); path.lineTo(13.2, 10.5);
        break;
    case Sparkle:
        // Picture frame with a detail curve + sparkle: image enhancement.
        path.addRoundedRect(QRectF(3, 5, 14, 14), 2, 2);
        path.moveTo(7, 15);   path.lineTo(10, 12); path.lineTo(12, 14);
        path.lineTo(14.5, 11.5);
        path.moveTo(19.5, 4.5);  path.lineTo(20.2, 6.3);  path.lineTo(22, 7);
        path.lineTo(20.2, 7.7);  path.lineTo(19.5, 9.5);
        path.lineTo(18.8, 7.7);  path.lineTo(17, 7);
        path.lineTo(18.8, 6.3);  path.closeSubpath();
        break;
    case Wave:
        // Scattered noise dots + smoothed signal: denoise.
        dots << QPointF(6.5, 7.5) << QPointF(11, 6) << QPointF(16.5, 8)
             << QPointF(5.5, 13.5) << QPointF(18.5, 14);
        path.moveTo(4, 18.5);
        path.cubicTo(7, 17, 9, 20, 12, 18.5);
        path.cubicTo(15, 17, 17, 20, 20, 18.5);
        path.moveTo(15, 11);  path.lineTo(20, 16);
        break;
    case SearchClock:
        // Magnifier + plus: smart search.
        path.addEllipse(QPointF(11, 11), 6.5, 6.5);
        path.moveTo(16, 16);  path.lineTo(20.5, 20.5);
        path.moveTo(11, 8.5); path.lineTo(11, 13.5);
        path.moveTo(8.5, 11); path.lineTo(13.5, 11);
        break;
    case Export:
        // Down arrow into a tray: export evidence.
        path.moveTo(12, 4);  path.lineTo(12, 15);
        path.moveTo(8, 11);  path.lineTo(12, 15); path.lineTo(16, 11);
        path.moveTo(4, 16);  path.lineTo(4, 18);
        path.cubicTo(4, 19.1, 4.9, 20, 6, 20);
        path.lineTo(18, 20);
        path.cubicTo(19.1, 20, 20, 19.1, 20, 18);
        path.lineTo(20, 16);
        break;
    case Snapshot:
        // Line camera body + lens + top viewfinder bump, matched to the rest
        // of the 16 px bar icon set.
        path.addRoundedRect(QRectF(3, 7, 18, 12.5), 2, 2);
        path.moveTo(8.5, 7);  path.lineTo(9.5, 4.5);
        path.lineTo(14.5, 4.5); path.lineTo(15.5, 7);
        path.addEllipse(QPointF(12, 13), 3.2, 3.2);
        break;
    case AspectFit:
        // Outer frame (dashed, the pane) with an inner filled rect (the
        // picture fitted inside it): 画面比例 / 自适应.
        path.moveTo(4, 3); path.lineTo(20, 3); path.moveTo(4, 21); path.lineTo(20, 21);
        path.moveTo(3, 4); path.lineTo(3, 20); path.moveTo(21, 4); path.lineTo(21, 20);
        path.addRoundedRect(QRectF(6, 8, 12, 8), 1.5, 1.5);
        break;
    case VolumeOn:
        // Speaker cone + two sound arcs.
        path.moveTo(3.5, 9.5);  path.lineTo(7.0, 9.5);
        path.lineTo(11.5, 5.5); path.lineTo(11.5, 18.5);
        path.lineTo(7.0, 14.5); path.lineTo(3.5, 14.5);
        path.closeSubpath();
        path.moveTo(14.8, 9.2);  path.quadTo(17.4, 12.0, 14.8, 14.8);
        path.moveTo(17.8, 6.4);  path.quadTo(21.6, 12.0, 17.8, 17.6);
        break;
    case VolumeOff:
        // Same cone, muted with a cross instead of the sound arcs.
        path.moveTo(3.5, 9.5);  path.lineTo(7.0, 9.5);
        path.lineTo(11.5, 5.5); path.lineTo(11.5, 18.5);
        path.lineTo(7.0, 14.5); path.lineTo(3.5, 14.5);
        path.closeSubpath();
        path.moveTo(15.2, 9.6);  path.lineTo(20.2, 14.6);
        path.moveTo(20.2, 9.6);  path.lineTo(15.2, 14.6);
        break;
    case SampleFrame:
        // Sample box + centre crosshair: take a training sample.
        path.addRoundedRect(QRectF(4, 4, 16, 16), 2.5, 2.5);
        path.addEllipse(QPointF(12, 12), 2.5, 2.5);
        path.moveTo(12, 7);  path.lineTo(12, 9);
        path.moveTo(12, 15); path.lineTo(12, 17);
        path.moveTo(7, 12);  path.lineTo(9, 12);
        path.moveTo(15, 12); path.lineTo(17, 12);
        break;
    case Person:
        // Head + shoulders: the "人" check target.
        path.addEllipse(QPointF(12, 7.5), 3.6, 3.6);
        path.moveTo(5.5, 20.5);
        path.cubicTo(5.5, 14.8, 18.5, 14.8, 18.5, 20.5);
        break;
    case Car:
        // Sedan silhouette with two wheels: the "车" check target.
        path.moveTo(4.2, 17.0);
        path.cubicTo(4.2, 14.0, 4.4, 12.4, 5.0, 11.2);
        path.lineTo(6.6, 8.2);
        path.cubicTo(7.0, 7.6, 7.5, 7.3, 8.2, 7.3);
        path.lineTo(15.8, 7.3);
        path.cubicTo(16.5, 7.3, 17.0, 7.6, 17.4, 8.2);
        path.lineTo(19.0, 11.2);
        path.cubicTo(19.6, 12.4, 19.8, 14.0, 19.8, 17.0);
        path.lineTo(4.2, 17.0);
        path.moveTo(5.6, 13.2);  path.lineTo(18.4, 13.2);
        dots << QPointF(7.6, 17.9) << QPointF(16.4, 17.9);
        break;
    case Dog:
        // Dog head with two pointed ears, eyes as dots: the "狗" check target.
        path.moveTo(8.6, 10.4);
        path.lineTo(6.2, 4.6);
        path.lineTo(11.0, 8.0);
        path.moveTo(15.4, 10.4);
        path.lineTo(17.8, 4.6);
        path.lineTo(13.0, 8.0);
        path.addEllipse(QPointF(12, 13.8), 5.6, 5.8);
        dots << QPointF(9.9, 12.6) << QPointF(14.1, 12.6) << QPointF(12, 17.0);
        break;
    case Layout1:
        path.addRoundedRect(QRectF(3, 3, 18, 18), 2.5, 2.5);
        break;
    case Layout2x2:
        path.addRoundedRect(QRectF(3, 3, 18, 18), 2, 2);
        path.moveTo(12, 3);  path.lineTo(12, 21);
        path.moveTo(3, 12);  path.lineTo(21, 12);
        break;
    case Layout3x3:
        path.addRoundedRect(QRectF(3, 3, 18, 18), 2, 2);
        path.moveTo(9, 3);   path.lineTo(9, 21);
        path.moveTo(15, 3);  path.lineTo(15, 21);
        path.moveTo(3, 9);   path.lineTo(21, 9);
        path.moveTo(3, 15);  path.lineTo(21, 15);
        break;
    case Layout4x4:
        path.addRoundedRect(QRectF(3, 3, 18, 18), 2, 2);
        for (int i = 1; i < 4; ++i) {
            const qreal d = 3.0 + 18.0 * i / 4.0;
            path.moveTo(d, 3);  path.lineTo(d, 21);
            path.moveTo(3, d);  path.lineTo(21, d);
        }
        break;
    case Layout1p5:
        // Big pane = top-left 2x2 of a 3x3; two small panes down the right
        // column; three small panes across the bottom row.
        path.addRoundedRect(QRectF(3, 3, 18, 18), 2, 2);
        path.moveTo(15, 3);  path.lineTo(15, 21);   // big | right column
        path.moveTo(3, 15);  path.lineTo(21, 15);   // big/right | bottom row
        path.moveTo(9, 15);  path.lineTo(9, 21);    // bottom row column split
        path.moveTo(15, 9);  path.lineTo(21, 9);    // right column split
        break;
    case Queue:
        // Repository/rows: stacked horizontal rows with end caps.
        path.addRoundedRect(QRectF(3, 4, 18, 16), 2, 2);
        path.moveTo(3, 9.3);  path.lineTo(21, 9.3);
        path.moveTo(3, 14.6); path.lineTo(21, 14.6);
        break;
    case Annotate:
        // Pen.
        path.moveTo(15.2, 5.2);
        path.lineTo(18.8, 8.8);
        path.moveTo(4.5, 19.5);
        path.lineTo(5.2, 15.4);
        path.lineTo(15.2, 5.4);
        path.lineTo(18.6, 8.8);
        path.lineTo(8.6, 18.8);
        path.closeSubpath();
        break;
    case CheckBadge:
        path.addEllipse(QPointF(12, 12), 8.5, 8.5);
        path.moveTo(8, 12);  path.lineTo(11, 15); path.lineTo(16.5, 9);
        break;
    case Bolt:
        path.moveTo(13, 3);
        path.lineTo(6, 13.5);
        path.lineTo(11, 13.5);
        path.lineTo(10.5, 21);
        path.lineTo(18, 10.5);
        path.lineTo(13, 10.5);
        path.closeSubpath();
        break;
    case Chart:
        path.moveTo(4, 20);  path.lineTo(20, 20);
        path.moveTo(6.5, 20);  path.lineTo(6.5, 12);
        path.moveTo(12, 20);   path.lineTo(12, 7);
        path.moveTo(17.5, 20); path.lineTo(17.5, 10);
        break;
    case Upload:
        path.moveTo(12, 20);   path.lineTo(12, 9);
        path.moveTo(8, 13);    path.lineTo(12, 9); path.lineTo(16, 13);
        path.moveTo(4.5, 8);   path.lineTo(4.5, 4.5);
        path.lineTo(19.5, 4.5); path.lineTo(19.5, 8);
        break;
    case ArrowLeft:
        path.moveTo(19, 12);   path.lineTo(5, 12);
        path.moveTo(11, 6);    path.lineTo(5, 12); path.lineTo(11, 18);
        break;
    case Copy:
        path.addRoundedRect(QRectF(8, 8, 12, 12), 2, 2);
        path.moveTo(16, 8);    path.lineTo(16, 5.5);
        path.cubicTo(16, 4.7, 15.3, 4, 14.5, 4);
        path.lineTo(5.5, 4);   path.cubicTo(4.7, 4, 4, 4.7, 4, 5.5);
        path.lineTo(4, 14.5);  path.cubicTo(4, 15.3, 4.7, 16, 5.5, 16);
        path.lineTo(8, 16);
        break;
    case Layers:
        path.moveTo(12, 3);    path.lineTo(21, 8);  path.lineTo(12, 13);
        path.lineTo(3, 8);     path.closeSubpath();
        path.moveTo(3, 12);    path.lineTo(12, 17); path.lineTo(21, 12);
        path.moveTo(3, 16);    path.lineTo(12, 21); path.lineTo(21, 16);
        break;
    case AiTrain:
        // Photo frame + an eye (image recognition) + a sparkle (AI): the
        // "AI 标注与训练" entry, distinct from the shield-shaped AiScan check.
        path.addRoundedRect(QRectF(3, 5, 18, 14), 2, 2);
        // Eye: upper/lower arcs meeting at the left/right of the frame.
        path.moveTo(7, 12);
        path.cubicTo(8.6, 9.4, 15.4, 9.4, 17, 12);
        path.cubicTo(15.4, 14.6, 8.6, 14.6, 7, 12);
        path.closeSubpath();
        path.addEllipse(QPointF(12, 12), 1.5, 1.5);
        // Sparkle just above the top-right corner (AI accent).
        path.moveTo(19.5, 2.2);  path.lineTo(20.2, 3.9);  path.lineTo(21.9, 4.6);
        path.lineTo(20.2, 5.3);  path.lineTo(19.5, 7.0);
        path.lineTo(18.8, 5.3);  path.lineTo(17.1, 4.6);
        path.lineTo(18.8, 3.9);  path.closeSubpath();
        break;
    case Tune:
        // Three sliders with offset knobs: a settings glyph that is not a gear.
        path.moveTo(4, 6);   path.lineTo(20, 6);
        path.moveTo(4, 12);  path.lineTo(20, 12);
        path.moveTo(4, 18);  path.lineTo(20, 18);
        path.addEllipse(QPointF(15, 6), 2, 2);
        path.addEllipse(QPointF(9, 12), 2, 2);
        path.addEllipse(QPointF(13, 18), 2, 2);
        break;
    case Brain:
        // Two hemisphere lobes + centre split + a magnifier at lower-right.
        path.moveTo(12, 3.6);
        path.cubicTo(8.6, 3.6, 6.7, 6.0, 7.1, 9.0);
        path.cubicTo(4.7, 9.5, 3.6, 11.9, 4.6, 13.9);
        path.cubicTo(5.3, 15.4, 6.6, 16.0, 8.0, 15.9);
        path.cubicTo(8.2, 17.9, 10.0, 18.9, 12, 18.3);
        path.cubicTo(14.0, 18.9, 15.8, 17.9, 16.0, 15.9);
        path.cubicTo(17.4, 16.0, 18.7, 15.4, 19.4, 13.9);
        path.cubicTo(20.4, 11.9, 19.3, 9.5, 16.9, 9.0);
        path.cubicTo(17.3, 6.0, 15.4, 3.6, 12, 3.6);
        path.closeSubpath();
        path.moveTo(12, 3.8);  path.lineTo(12, 18.1);
        path.addEllipse(QPointF(15.3, 14.0), 2.8, 2.8);
        path.moveTo(17.4, 16.1);  path.lineTo(19.6, 18.3);
        break;
    case Clock:
        path.addEllipse(QPointF(12, 12), 7.6, 7.6);
        path.moveTo(12, 7.4);  path.lineTo(12, 12);  path.lineTo(15.6, 14.1);
        break;
    case VideoCam:
        path.addRoundedRect(QRectF(3, 7, 11.5, 10), 2, 2);
        path.moveTo(14.5, 10.8);
        path.lineTo(20.5, 7.6);
        path.lineTo(20.5, 16.4);
        path.lineTo(14.5, 13.2);
        path.closeSubpath();
        break;
    }
    if (!filledPath.isEmpty()) {
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawPath(filledPath);
        return pm;
    }
    strokePath(p, path, color, w);
    if (!dashedPath.isEmpty()) {
        QPen dash(color, w);
        dash.setCapStyle(Qt::RoundCap);
        dash.setDashPattern({1.1, 1.1});   // in pen-width units
        dash.setDashOffset(0);
        p.setPen(dash);
        p.setBrush(Qt::NoBrush);
        p.drawPath(dashedPath);
    }
    if (!dots.isEmpty()) {
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        for (const QPointF &c : dots) {
            p.drawEllipse(c, 1.15, 1.15);
        }
    }
    return pm;
}

namespace {
// Point on a circle of radius r at angle a (radians), around centre c.
QPointF polarPt(qreal r, qreal a, const QPointF &c)
{
    return QPointF(c.x() + std::cos(a) * r, c.y() + std::sin(a) * r);
}
} // namespace

// Colourful top-bar action icons. Fixed brand palette (independent of theme),
// drawn from a 24-unit grid so they stay crisp across sizes.
QPixmap aiTrainIcon(int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(size / 24.0, size / 24.0);
    p.setPen(Qt::NoPen);

    // ---- Brain: a cloud of overlapping lobes, pink gradient ----
    auto lobe = [](qreal cx, qreal cy, qreal rx, qreal ry) {
        QPainterPath e; e.addEllipse(QPointF(cx, cy), rx, ry); return e;
    };
    QPainterPath brain = lobe(8.6, 12.6, 5.5, 5.8);
    brain = brain.united(lobe(6.0, 8.7, 3.0, 2.9));
    brain = brain.united(lobe(10.3, 7.9, 3.1, 3.0));
    brain = brain.united(lobe(5.5, 12.7, 2.6, 3.3));
    brain = brain.united(lobe(7.0, 16.3, 3.0, 2.6));
    QLinearGradient bg(QPointF(3, 5), QPointF(13, 19));
    bg.setColorAt(0, QColor(0xFBD0DF));
    bg.setColorAt(1, QColor(0xF3A6C2));
    p.setBrush(bg);
    p.drawPath(brain);

    // Sulci (fold lines).
    QPen line(QColor(0xDD5F8E), 1.05);
    line.setCapStyle(Qt::RoundCap);
    p.setPen(line);
    p.setBrush(Qt::NoBrush);
    p.drawLine(QPointF(6.3, 10.6), QPointF(9.7, 11.2));
    p.drawLine(QPointF(6.1, 14.1), QPointF(9.3, 13.4));
    p.drawLine(QPointF(8.1, 8.5), QPointF(8.5, 10.9));

    // ---- Magnifier: blue ring + handle, over lower-right ----
    const QPointF lens(15.0, 14.5);
    const qreal lr = 4.1;
    QPen ring(QColor(0x2F6FE0), 2.0);
    ring.setCapStyle(Qt::RoundCap);
    p.setPen(ring);
    p.setBrush(QColor(255, 255, 255, 70));
    p.drawEllipse(lens, lr, lr);
    QPen handle(QColor(0x2F6FE0), 2.4);
    handle.setCapStyle(Qt::RoundCap);
    p.setPen(handle);
    p.drawLine(QPointF(lens.x() + lr * 0.70, lens.y() + lr * 0.70),
               QPointF(21.0, 20.4));

    // ---- Check inside the lens ----
    QPen check(QColor(0x2F6FE0), 1.6);
    check.setCapStyle(Qt::RoundCap);
    check.setJoinStyle(Qt::RoundJoin);
    p.setPen(check);
    p.setBrush(Qt::NoBrush);
    p.drawLine(QPointF(13.5, 14.5), QPointF(14.8, 15.9));
    p.drawLine(QPointF(14.8, 15.9), QPointF(16.9, 12.5));
    return pm;
}

QPixmap settingsIcon(int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(size / 24.0, size / 24.0);

    const QPointF c(10.6, 12.8);
    QLinearGradient g(QPointF(4, 4), QPointF(18, 20));
    g.setColorAt(0, QColor(0xB4BDCB));
    g.setColorAt(1, QColor(0x8590A5));

    // Gear teeth + body.
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    for (int i = 0; i < 8; ++i) {
        p.save();
        p.translate(c);
        p.rotate(i * 45.0);
        p.drawRoundedRect(QRectF(-1.55, -9.5, 3.1, 4.4), 1.0, 1.0);
        p.restore();
    }
    p.drawEllipse(c, 6.4, 6.4);
    // Punch the centre hole through to transparency.
    p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    p.setBrush(QColor(0, 0, 0, 255));
    p.drawEllipse(c, 2.6, 2.6);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);

    // Wrench: diagonal shaft + open-end head.
    QPen wp(QColor(0x5E6C86), 2.3);
    wp.setCapStyle(Qt::RoundCap);
    wp.setJoinStyle(Qt::RoundJoin);
    p.setPen(wp);
    p.setBrush(Qt::NoBrush);
    p.drawLine(QPointF(13.6, 9.8), QPointF(20.6, 20.2));
    const QPointF hc(12.1, 7.8);
    const qreal hr = 2.5;
    p.drawArc(QRectF(hc.x() - hr, hc.y() - hr, 2 * hr, 2 * hr), 20 * 16, 320 * 16);
    return pm;
}

QPixmap sunIcon(int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(size / 24.0, size / 24.0);
    const QPointF c(12, 12);

    // Triangular rays.
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0xF6A21C));
    for (int i = 0; i < 8; ++i) {
        const qreal a = i * M_PI / 4.0;
        const qreal base = 6.4, tip = 10.8, aw = 0.17;
        QPolygonF tri;
        tri << polarPt(base, a - aw, c) << polarPt(base, a + aw, c)
            << polarPt(tip, a, c);
        p.drawPolygon(tri);
    }
    // Glowing core.
    QRadialGradient core(QPointF(c.x() - 1.4, c.y() - 1.7), 6.4);
    core.setColorAt(0, QColor(0xFFD24A));
    core.setColorAt(1, QColor(0xF59A16));
    p.setBrush(core);
    p.drawEllipse(c, 5.3, 5.3);
    return pm;
}

QPixmap moonIcon(int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(size / 24.0, size / 24.0);
    p.setPen(Qt::NoPen);

    QPainterPath disc;
    disc.addEllipse(QPointF(11.5, 12.6), 8.3, 8.3);
    QPainterPath cut;
    cut.addEllipse(QPointF(16.7, 9.1), 7.9, 7.9);
    QPainterPath crescent = disc.subtracted(cut);
    QLinearGradient lg(QPointF(4, 4), QPointF(18, 20));
    lg.setColorAt(0, QColor(0x9CC0FF));
    lg.setColorAt(1, QColor(0x4C6FE6));
    p.setBrush(lg);
    p.drawPath(crescent);

    // Four-point sparkles.
    p.setBrush(QColor(0xAECFFF));
    auto star = [&](qreal cx, qreal cy, qreal r) {
        QPainterPath sp;
        sp.moveTo(cx, cy - r);
        sp.lineTo(cx + r * 0.3, cy - r * 0.3);
        sp.lineTo(cx + r, cy);
        sp.lineTo(cx + r * 0.3, cy + r * 0.3);
        sp.lineTo(cx, cy + r);
        sp.lineTo(cx - r * 0.3, cy + r * 0.3);
        sp.lineTo(cx - r, cy);
        sp.lineTo(cx - r * 0.3, cy - r * 0.3);
        sp.closeSubpath();
        p.drawPath(sp);
    };
    star(18.6, 6.2, 2.1);
    star(20.4, 11.2, 1.3);
    star(17.4, 10.6, 0.85);
    return pm;
}

QPixmap ptzArrow(int direction, const QColor &color, int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = size;
    // Rounded chevron pointing up in a 24-unit design space, rotated to the
    // requested direction (0 = up, clockwise). Chevrons read uniformly and stay
    // soft/rounded for all 8 directions, unlike solid triangles.
    p.translate(s * 0.5, s * 0.5);
    p.rotate(direction * 45.0);
    const qreal k = s / 24.0;
    p.scale(k, k);

    QPainterPath chevron;
    chevron.moveTo(-5.0, 1.6);
    chevron.lineTo(0.0, -3.6);
    chevron.lineTo(5.0, 1.6);

    QPen pen(color, 2.6);
    pen.setJoinStyle(Qt::RoundJoin);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawPath(chevron);
    return pm;
}

QPixmap ptzStop(const QColor &color, int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const qreal s = size;
    QRectF r(s * 0.30, s * 0.30, s * 0.40, s * 0.40);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawRoundedRect(r, s * 0.08, s * 0.08);
    return pm;
}

QPixmap ptzZoom(bool zoomIn, const QColor &color, int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const qreal s = size;

    // Soft disc background.
    p.setPen(Qt::NoPen);
    QColor disc = color;
    disc.setAlpha(28);
    p.setBrush(disc);
    p.drawEllipse(QRectF(0, 0, s, s));

    // Plus / minus strokes, centered.
    QPen pen(color, s * 0.11);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    const qreal cx = s * 0.5, cy = s * 0.5, arm = s * 0.20;
    p.drawLine(QPointF(cx - arm, cy), QPointF(cx + arm, cy));
    if (zoomIn) {
        p.drawLine(QPointF(cx, cy - arm), QPointF(cx, cy + arm));
    }
    return pm;
}

QPixmap chevron(bool right, const QColor &color, int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const qreal s = size;
    p.translate(s * 0.5, s * 0.5);
    if (!right) {
        p.rotate(180.0);
    }
    p.scale(s / 24.0, s / 24.0);

    QPainterPath path;
    path.moveTo(-3.5, -6.5);
    path.lineTo(3.5, 0.0);
    path.lineTo(-3.5, 6.5);

    QPen pen(color, 2.6);
    pen.setJoinStyle(Qt::RoundJoin);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
    return pm;
}

QPixmap brandHero(int size)
{
    // The login brand panel reuses the app mark for one consistent identity.
    return appLogo(size);
}

} // namespace icons
} // namespace zp
