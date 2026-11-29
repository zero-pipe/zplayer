#include "ui/theme.h"

#include <QApplication>
#include <QPalette>
#include <QFile>
#include <QMap>

namespace zp {

namespace {

QColor c(const char *hex) { return QColor(QString::fromLatin1(hex)); }

} // namespace

ThemeTokens ThemeTokens::light()
{
    ThemeTokens t;
    t.name = QStringLiteral("light");

    // 清爽浅色（白天）：干净 slate 底 + 克制边框 + 单一品牌蓝。
    t.bgRoot     = c("#F1F5F9");   // 主画布 / 分屏间隙
    t.bgPanel    = c("#FFFFFF");   // 侧边栏 / 底部工具栏
    t.bgElevated = c("#FFFFFF");   // 顶部导航 / 卡片容器
    t.bgInput    = c("#F8FAFC");
    t.bgHover    = c("#F1F5F9");
    t.border       = c("#E2E8F0"); // 分割线 / 常规控件边框
    t.borderStrong = c("#CBD5E1"); // 控件实边框（输入框等）
    t.divider      = c("#E2E8F0");

    t.text  = c("#0F172A");
    t.text2 = c("#334155");
    t.muted = c("#64748B");

    t.accent      = c("#2563EB");
    t.accent2     = c("#1D4ED8");
    t.accentSoft  = QColor(37, 99, 235, 20);
    t.accentSoft2 = QColor(37, 99, 235, 40);

    t.success     = c("#10B981");
    t.successSoft = QColor(16, 185, 129, 26);
    t.warning     = c("#F59E0B");
    t.warningSoft = QColor(245, 158, 11, 32);
    t.danger      = c("#E11D48");
    t.dangerSoft  = QColor(225, 29, 72, 26);

    t.videoBg = c("#F1F5F9");

    // 视频窗格 / 胶囊角色色。
    t.slotBg        = c("#F8FAFC");
    t.slotBorder    = c("#E2E8F0");
    t.slotActiveBg  = c("#EFF6FF");
    t.pillBg        = c("#F1F5F9");
    t.pillBorder    = c("#CBD5E1");

    // Custom-painted widgets: pale groove/panel, dark ticks, blue thumb.
    t.segmentedTrack   = c("#E2E8F0");
    t.segmentedThumb   = c("#2563EB");
    t.segmentedTextOff = c("#334155");
    t.timelineBg       = c("#F1F5F9");
    t.timelineTrack    = c("#E2E8F0");
    t.timelineTick     = c("#334155");
    t.timelineClip     = c("#2563EB");
    t.timelinePlayhead = c("#EF4444");
    return t;
}

ThemeTokens ThemeTokens::dark()
{
    ThemeTokens t;
    t.name = QStringLiteral("dark");

    // 深岩蓝灰（夜间）：三层表面明度阶梯（画布最深 → 侧栏/底栏 → 顶栏/卡片），
    // 避免纯黑死黑；边框统一骨架色，强调色只做点亮不做大面积铺色。
    t.bgRoot     = c("#141923");   // 主画布 / 分屏间隙 / 视频底
    t.bgPanel    = c("#1B2230");   // 左侧目录 / 底部工具栏
    t.bgElevated = c("#222B3B");   // 顶部导航 / 卡片容器
    t.bgInput    = c("#141923");   // 输入框 / 下拉框
    t.bgHover    = c("#222B3B");
    t.border       = c("#2E3A4E"); // 分割线 / 常规控件边框
    t.borderStrong = c("#2E3A4E");
    t.divider      = c("#2E3A4E");

    t.text  = c("#F1F5F9");
    t.text2 = c("#CBD5E1");
    t.muted = c("#94A3B8");

    t.accent      = c("#3B82F6");
    t.accent2     = c("#60A5FA");
    t.accentSoft  = QColor(59, 130, 246, 34);
    t.accentSoft2 = QColor(59, 130, 246, 62);

    t.success     = c("#10B981");
    t.successSoft = QColor(16, 185, 129, 30);
    t.warning     = c("#F59E0B");
    t.warningSoft = QColor(245, 158, 11, 30);
    t.danger      = c("#F43F5E");
    t.dangerSoft  = QColor(244, 63, 94, 30);

    t.videoBg = c("#141923");

    // 视频窗格 / 胶囊角色色。
    t.slotBg        = c("#1E2636");
    t.slotBorder    = c("#2C374B");
    t.slotActiveBg  = c("#22304A");
    t.pillBg        = c("#2A3548");
    t.pillBorder    = c("#3B4963");

    // Dark prototype palette: preserved exactly as before for night mode.
    t.segmentedTrack   = c("#1E2636");
    t.segmentedThumb   = c("#3B82F6");
    t.segmentedTextOff = c("#CBD5E1");
    t.timelineBg       = c("#141923");
    t.timelineTrack    = c("#2E3A4E");
    t.timelineTick     = c("#CBD5E1");
    t.timelineClip     = c("#3B82F6");
    t.timelinePlayhead = c("#EF4444");
    return t;
}

ThemeTokens ThemeTokens::preset(const QString &name)
{
    if (name.compare(QLatin1String("dark"), Qt::CaseInsensitive) == 0) {
        return dark();
    }
    return light();
}

ThemeManager &ThemeManager::instance()
{
    static ThemeManager m;
    return m;
}

void ThemeManager::apply(QApplication &app)
{
    m_app = &app;
    app.setStyle(QStringLiteral("Fusion"));
    restyle();
}

void ThemeManager::setPreset(const QString &name)
{
    m_tokens = ThemeTokens::preset(name);
    restyle();
    emit themeChanged();
}

void ThemeManager::restyle()
{
    if (!m_app) {
        return;
    }

    QPalette pal;
    pal.setColor(QPalette::Window, m_tokens.bgRoot);
    pal.setColor(QPalette::WindowText, m_tokens.text);
    pal.setColor(QPalette::Base, m_tokens.bgInput);
    pal.setColor(QPalette::AlternateBase, m_tokens.bgPanel);
    pal.setColor(QPalette::Text, m_tokens.text);
    pal.setColor(QPalette::Button, m_tokens.bgInput);
    pal.setColor(QPalette::ButtonText, m_tokens.text);
    pal.setColor(QPalette::Highlight, m_tokens.accent);
    pal.setColor(QPalette::HighlightedText, QColor(Qt::white));
    pal.setColor(QPalette::ToolTipBase, m_tokens.bgElevated);
    pal.setColor(QPalette::ToolTipText, m_tokens.text);
    pal.setColor(QPalette::PlaceholderText, m_tokens.muted);
    // Bevel roles: the Fusion style paints tab/frame edges from Light/Mid/Dark.
    // Left at Qt's defaults they stay bright, which shows up as a stray white
    // 1px highlight along tab bars in the dark theme (invisible in light mode).
    pal.setColor(QPalette::Light, m_tokens.bgPanel.lighter(115));
    pal.setColor(QPalette::Midlight, m_tokens.border);
    pal.setColor(QPalette::Mid, m_tokens.border);
    pal.setColor(QPalette::Dark, m_tokens.borderStrong);
    pal.setColor(QPalette::Shadow, m_tokens.bgRoot.darker(130));
    pal.setColor(QPalette::Disabled, QPalette::Text, m_tokens.muted);
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, m_tokens.muted);
    pal.setColor(QPalette::Disabled, QPalette::WindowText, m_tokens.muted);
    m_app->setPalette(pal);

    m_app->setStyleSheet(buildStyleSheet());
}

QString ThemeManager::buildStyleSheet() const
{
    QFile f(QStringLiteral(":/resources/theme.qss"));
    if (!f.open(QFile::ReadOnly | QFile::Text)) {
        return QString();
    }
    QString qss = QString::fromUtf8(f.readAll());

    // Template placeholders: %bgRoot%, %accent%, ... replaced by token values.
    QMap<QString, QString> rep;
    auto put = [&rep](const char *key, const QColor &col) {
        rep.insert(QStringLiteral("%%1%").arg(QString::fromLatin1(key)), col.name(QColor::HexArgb));
    };
    put("bgRoot", m_tokens.bgRoot);
    put("bgPanel", m_tokens.bgPanel);
    put("bgElevated", m_tokens.bgElevated);
    put("bgInput", m_tokens.bgInput);
    put("bgHover", m_tokens.bgHover);
    put("border", m_tokens.border);
    put("borderStrong", m_tokens.borderStrong);
    put("divider", m_tokens.divider);
    put("text", m_tokens.text);
    put("text2", m_tokens.text2);
    put("muted", m_tokens.muted);
    put("accent", m_tokens.accent);
    put("accent2", m_tokens.accent2);
    put("accentSoft", m_tokens.accentSoft);
    put("accentSoft2", m_tokens.accentSoft2);
    put("success", m_tokens.success);
    put("successSoft", m_tokens.successSoft);
    put("warning", m_tokens.warning);
    put("warningSoft", m_tokens.warningSoft);
    put("danger", m_tokens.danger);
    put("dangerSoft", m_tokens.dangerSoft);
    put("videoBg", m_tokens.videoBg);
    put("slotBg", m_tokens.slotBg);
    put("slotBorder", m_tokens.slotBorder);
    put("slotActiveBg", m_tokens.slotActiveBg);
    put("pillBg", m_tokens.pillBg);
    put("pillBorder", m_tokens.pillBorder);
    rep.insert(QStringLiteral("%radiusPanel%"), QString::number(m_tokens.radiusPanel));
    rep.insert(QStringLiteral("%radiusCard%"), QString::number(m_tokens.radiusCard));
    rep.insert(QStringLiteral("%radiusBtn%"), QString::number(m_tokens.radiusBtn));
    rep.insert(QStringLiteral("%fontFamily%"), m_tokens.fontFamily);
    rep.insert(QStringLiteral("%monoFamily%"), m_tokens.monoFamily);

    for (auto it = rep.constBegin(); it != rep.constEnd(); ++it) {
        qss.replace(it.key(), it.value());
    }
    return qss;
}

} // namespace zp
