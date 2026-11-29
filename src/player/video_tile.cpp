#include "player/video_tile.h"
#include "train/dataset_store.h"
#include "player/media_factory.h"
#include "player/shaders.h"
#include "analysis/yolo_detector.h"
#include "ui/analysis_overlay.h"
#include "ui/ai_check_panel.h"
#include "ui/icons.h"
#include "ui/theme.h"
#include "ui/timeline_slider.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QOpenGLWidget>
#include <QImage>
#include <QPixmap>
#include <QFrame>
#include <QMenu>
#include <QAction>
#include <QActionGroup>
#include <QPushButton>
#include <QSlider>
#include <QStackedLayout>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QStyle>
#include <QFontMetrics>
#include <QStandardPaths>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QDebug>
#include <QSignalBlocker>
#include <QTimer>
#include <QPainter>
#include <QVariantAnimation>
#include <QSettings>
#include <QEvent>
#include <QRegExp>

namespace zp {

namespace {
// 底部固定条图标：随主题取色（浅色主题深图标、深色主题浅图标），
// 选中/激活态用品牌色，关闭等危险动作用 danger。
QIcon themedBarGlyph(icons::Glyph g, bool danger = false, int size = 18)
{
    const ThemeTokens &t = ThemeManager::instance().tokens();
    const QColor rest = t.text2;
    const QColor active = danger ? t.danger : t.accent;
    QIcon ic;
    ic.addPixmap(icons::glyph(g, rest, size), QIcon::Normal, QIcon::Off);
    ic.addPixmap(icons::glyph(g, active, size), QIcon::Normal, QIcon::On);
    ic.addPixmap(icons::glyph(g, active, size), QIcon::Active, QIcon::Off);
    return ic;
}
} // namespace

namespace {
// 起播/缓冲加载层：暗色轻柔遮罩 + 旋转圆环 + 文案，盖在视频画面上。
// 首帧真正上屏后淡出（见 VideoTile 连接 firstFrameShown / started 兜底）。
class TileSpinner : public QWidget {
public:
    explicit TileSpinner(QWidget *parent) : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        m_timer.setInterval(40);
        connect(&m_timer, &QTimer::timeout, this, [this]() {
            m_angle = (m_angle + 16) % 360;
            update();
        });
        m_fade.setDuration(220);
        connect(&m_fade, &QVariantAnimation::valueChanged, this,
                [this](const QVariant &v) { m_opacity = v.toReal(); update(); });
        connect(&m_fade, &QVariantAnimation::finished, this, [this]() { hide(); });
        hide();
    }
    void showSpinning(const QString &label)
    {
        m_label = label;
        m_fade.stop();
        m_opacity = 1.0;
        show();
        raise();
        if (!m_timer.isActive()) {
            m_timer.start();
        }
        update();
    }
    void fadeOut()
    {
        if (!isVisible() || m_opacity <= 0.01) {
            hide();
            m_timer.stop();
            return;
        }
        m_timer.stop();
        m_fade.stop();
        m_fade.setStartValue(m_opacity);
        m_fade.setEndValue(0.0);
        m_fade.start();
    }
    void hideNow()
    {
        m_fade.stop();
        m_timer.stop();
        m_opacity = 0.0;
        hide();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (m_opacity <= 0.01) {
            return;
        }
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const qreal op = m_opacity;

        // 用主题背景色铺满：画面尚未上屏时不再露出 GL 面的黑底。
        // 浅色主题浅底深字、深色主题深底浅字，跟随整体色调。
        const ThemeTokens &t = ThemeManager::instance().tokens();
        QColor bg = t.videoBg;
        bg.setAlphaF(0.97 * op);
        p.fillRect(rect(), bg);

        const int sz = 40;
        const QPointF c(width() / 2.0, height() / 2.0 - 6);
        const QRectF arc(c.x() - sz / 2.0, c.y() - sz / 2.0, sz, sz);
        QColor trackCol = t.muted;
        trackCol.setAlphaF(0.30 * op);
        QPen track(trackCol, 4);
        track.setCapStyle(Qt::RoundCap);
        p.setPen(track);
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(arc);
        QColor ringCol = t.accent;
        ringCol.setAlphaF(1.0 * op);
        QPen ring(ringCol, 4);
        ring.setCapStyle(Qt::RoundCap);
        p.setPen(ring);
        p.drawArc(arc, int(m_angle * 16), int(120 * 16));

        QColor textCol = t.text2;
        textCol.setAlphaF(0.92 * op);
        p.setPen(textCol);
        QFont f = p.font();
        f.setPixelSize(qBound(11, width() / 24, 14));
        p.setFont(f);
        p.drawText(QRect(0, int(c.y() + sz / 2.0 + 12), width(), 22),
                   Qt::AlignHCenter | Qt::AlignTop, m_label);
    }

private:
    QTimer m_timer;
    QVariantAnimation m_fade;
    int m_angle = 0;
    qreal m_opacity = 1.0;
    QString m_label;
};
} // namespace

VideoTile::VideoTile(const ChannelRef &ch, const QString &name, bool ptzCapable,
                     QWidget *parent)
    : QWidget(parent)
    , m_channel(ch)
    , m_name(name)
    , m_ptzCapable(ptzCapable)
{
    setObjectName(QStringLiteral("VideoTile"));
    setProperty("selected", false);
    setMinimumSize(120, 76);

    // 窗格头部title / 关闭按钮已移到底部悬浮条（设计稿：不遮挡画面 OSD）。
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("TileStatus"));
    m_status->hide();

    // --- Stage: video page + overlay page ---
    m_player = media::createPlayer(MediaBackend::Auto);
    m_player->setParent(this);
    m_video = m_player->renderer()->widget();
    if (m_video) {
        m_video->setObjectName(QStringLiteral("TileVideo"));
        m_video->setMinimumSize(80, 45);
    }

    m_overlay = new QWidget(this);
    m_overlay->setObjectName(QStringLiteral("TileOverlay"));
    auto *ov = new QVBoxLayout(m_overlay);
    ov->setContentsMargins(12, 12, 12, 12);
    ov->addStretch(1);
    m_overlayText = new QLabel(tr("未连接"), m_overlay);
    m_overlayText->setObjectName(QStringLiteral("OverlayText"));
    m_overlayText->setAlignment(Qt::AlignCenter);
    m_overlayText->setWordWrap(true);
    ov->addWidget(m_overlayText);
    m_retryBtn = new QPushButton(tr("重试"), m_overlay);
    m_retryBtn->setObjectName(QStringLiteral("OverlayRetry"));
    m_retryBtn->setCursor(Qt::PointingHandCursor);
    m_retryBtn->hide();
    connect(m_retryBtn, &QPushButton::clicked, this, [this]() {
        if (m_state == Failed) {
            // 用户手动重试：清空自愈计数，重新给满额度的自动重连机会
            m_reconnectAttempts = 0;
            emit retryRequested(m_channel);
        }
    });
    auto *btnRow = new QHBoxLayout();
    btnRow->addStretch(1);
    btnRow->addWidget(m_retryBtn);
    btnRow->addStretch(1);
    ov->addLayout(btnRow);
    ov->addStretch(1);

    auto *stageWidget = new QWidget(this);
    m_stage = new QStackedLayout(stageWidget);
    m_stage->setContentsMargins(0, 0, 0, 0);
    if (m_video) {
        m_stage->addWidget(m_video);
    }
    m_stage->addWidget(m_overlay);

    // Accent ring that marks the active tile. It is a transparent overlay on
    // top of the picture (and the floating bars) instead of a stylesheet border
    // on this widget: a border would inset the video by its width and make the
    // picture jump whenever the selection moved.
    m_selRing = new QFrame(this);
    m_selRing->setObjectName(QStringLiteral("TileSelectionRing"));
    m_selRing->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_selRing->hide();

    // Detection overlay sits directly on the video surface. Boxes are
    // normalized to the full tile frame (bars included), so it simply fills the
    // video widget.
    if (m_video) {
        m_aiOverlay = new AnalysisOverlay(m_video);
        m_aiOverlay->setGeometry(m_video->rect());
        m_aiOverlay->raise();
        m_video->installEventFilter(this);

        // 起播/缓冲加载层：盖在画面之上，首帧上屏后淡出。
        auto *spinner = new TileSpinner(m_video);
        spinner->setGeometry(m_video->rect());
        m_loadingOverlay = spinner;
    }

    // --- 顶部悬浮：AI 分析层（与播放器操作解耦） ---
    // 必须在 buildControlBar() 之前创建：后者要把 AI 按钮加进这个布局。
    if (m_video) {
        m_aiBar = new QWidget(m_video);
        m_aiBar->setObjectName(QStringLiteral("TileAiBar"));
        m_aiBar->setAttribute(Qt::WA_StyledBackground, true);
        m_aiBar->installEventFilter(this);
        auto *aiLay = new QHBoxLayout(m_aiBar);
        aiLay->setContentsMargins(4, 3, 4, 3);
        aiLay->setSpacing(2);
    }

    // --- Floating glass control bar over the video ---
    buildControlBar();

    // 主题切换时，底部固定条里用代码绘制的图标（pixmap）不会自动跟随 QSS，
    // 这里手动重绘一次，保证浅色主题深图标 / 深色主题浅图标。
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged,
            this, &VideoTile::refreshFooterIcons);

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);
    vl->addWidget(stageWidget, 1);
    // 底部固定条：回放进度条（VOD 时显示）在操作条之上，均为画面下方的独立行。
    if (m_transportBar) {
        vl->addWidget(m_transportBar);
    }
    if (m_footer) {
        vl->addWidget(m_footer);
    }

    // 直播自愈定时器：首帧看门狗 + 重连退避。仅直播生效。
    m_firstFrameTimer = new QTimer(this);
    m_firstFrameTimer->setSingleShot(true);
    connect(m_firstFrameTimer, &QTimer::timeout, this, [this]() {
        if (m_state == Connecting) {
            scheduleReconnect(QStringLiteral("first-frame-timeout"));
        }
    });
    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    connect(m_reconnectTimer, &QTimer::timeout, this, &VideoTile::doAutoReconnect);

    // 播放中卡死看门狗：直播状态仍是 Playing、但 time-pos 超过 15s 不前进（真正冻帧，
    // 而非静止画面——静止场景 time-pos 仍会走）→ 判定流已死，自动重连。
    m_stallTimer = new QTimer(this);
    m_stallTimer->setInterval(4000);
    connect(m_stallTimer, &QTimer::timeout, this, [this]() {
        if (m_state != Playing || !m_liveReconnect || m_intentionalStop || m_isVod) {
            return;
        }
        if (m_lastPosAdvanceMs > 0
            && QDateTime::currentMSecsSinceEpoch() - m_lastPosAdvanceMs > 15000) {
            scheduleReconnect(QStringLiteral("stall"));
        }
    });
    connect(m_player, &IMediaPlayer::positionChanged, this, [this](double pos) {
        if (pos != m_lastPos) {
            m_lastPos = pos;
            m_lastPosAdvanceMs = QDateTime::currentMSecsSinceEpoch();
        }
    });

    // 首帧真正上屏 → 撤掉加载层（mpv 会发；其他后端不发则靠 started 兜底）。
    connect(m_player, &IMediaPlayer::firstFrameShown, this, [this]() {
        if (auto *sp = static_cast<TileSpinner *>(m_loadingOverlay)) {
            sp->fadeOut();
        }
    });

    connect(m_player, &IMediaPlayer::started, this, [this]() {
        // 出画即成功：清掉看门狗、复位重连计数，避免健康流被误重连
        disarmFirstFrameWatchdog();
        m_reconnectAttempts = 0;
        m_lastPos = -1.0;
        m_lastPosAdvanceMs = QDateTime::currentMSecsSinceEpoch();
        m_hasPlayed = true;
        maybeShowHint();
        setState(Playing, tr("播放中"));
        m_stage->setCurrentWidget(m_video ? m_video : m_overlay);
        // 新流已加载：稍等首帧上屏再撤掉过渡冻结帧，避免撤早了露出黑帧。
        if (m_freeze && m_freeze->isVisible()) {
            QTimer::singleShot(250, this, [this]() { clearFreeze(); });
        }
        // 兜底：若后端不发 firstFrameShown，started 后 1.2s 收起加载层。
        QTimer::singleShot(1200, this, [this]() {
            if (auto *sp = static_cast<TileSpinner *>(m_loadingOverlay)) {
                if (sp->isVisible()) {
                    sp->fadeOut();
                }
            }
        });
    });
    connect(m_player, &IMediaPlayer::stopped, this, [this]() {
        // 记录停止前是否真的在播：只有"正在播→流结束"才是意外断流需要重连；
        // 连接期/切换文件时 mpv 也会发 stopped，那种不算断流（否则会误重连打架）。
        const bool wasPlaying = (m_state == Playing);
        if (m_state != Failed) {
            setState(Idle, tr("已停止"));
        }
        if (m_aiOverlay) {
            m_aiOverlay->clear();
        }
        // Reaching the end of the file during a scan is the normal finish.
        finishScan();
        // 直播流意外结束（设备断流/ZLM 关流）→ 自动重连；用户主动停止或点播正常结束不重连。
        if (wasPlaying && !m_intentionalStop && m_liveReconnect) {
            scheduleReconnect(QStringLiteral("stream-ended"));
        }
    });
    connect(m_player, &IMediaPlayer::failed, this, [this](const QString &msg) {
        setState(Failed, tr("播放失败"));
        clearFreeze();
        m_overlayText->setToolTip(msg);
        if (!m_intentionalStop && m_liveReconnect) {
            scheduleReconnect(QStringLiteral("player-failed"));
        }
    });

    connect(m_player, &IMediaPlayer::stateChanged, this, [this](MediaState s) {
        updateTransportUi();
        emit playbackStateChanged(m_channel, s == MediaState::Playing);
        if (s == MediaState::Paused && m_video) {
            // Paused keeps the current frame on screen (mpv does not clear it).
            m_stage->setCurrentWidget(m_video);
        }
    });

    setState(Idle, tr("未连接"));
    refreshSelectionStyle();
}

VideoTile::~VideoTile()
{
    // 析构期间的 stop 不应再触发自愈（对象即将销毁）
    m_intentionalStop = true;
    if (m_firstFrameTimer) {
        m_firstFrameTimer->stop();
    }
    if (m_reconnectTimer) {
        m_reconnectTimer->stop();
    }
    if (m_stallTimer) {
        m_stallTimer->stop();
    }
    if (m_player) {
        m_player->stop();
    }
}

void VideoTile::play(const QUrl &url)
{
    if (!url.isValid()) {
        setState(Failed, tr("地址无效"));
        return;
    }
    // Local files are on-demand; platform streams are live previews and get
    // no transport controls.
    m_isVod = url.isLocalFile();
    // 直播允许自动重连（手动的每次起播都视为用户发起，需允许自愈）。重连计数由
    // started/失败路径维护：成功清零、失败累加，所以此处不清零，避免死流无限重试。
    m_liveReconnect = m_livePreview && !url.isLocalFile();
    m_intentionalStop = false;
    // 这是用户/系统发起的一次起播：取消任何排队的重连，避免与本次起播打架
    if (m_reconnectTimer) {
        m_reconnectTimer->stop();
    }
    setState(Connecting, tr("连接中…"));
    positionControlBar();
    m_player->open(url);
    m_player->play();
    m_player->setMuted(m_muted);   // keep the saved audio choice per stream
    armFirstFrameWatchdog();
    if (m_stallTimer) {
        m_stallTimer->start();
    }
}

void VideoTile::stop()
{
    // 主动停止：关闭自愈，避免停看后又被看门狗/断流事件自动拉起
    m_intentionalStop = true;
    disarmFirstFrameWatchdog();
    if (m_reconnectTimer) {
        m_reconnectTimer->stop();
    }
    if (m_stallTimer) {
        m_stallTimer->stop();
    }
    if (m_player) {
        m_player->stop();
    }
}

void VideoTile::freezeFrame()
{
    if (!m_video) {
        return;
    }
    // Grab the currently shown frame from the GL renderer so the segment
    // switch keeps displaying it instead of the black gap while the next URL
    // is being opened/decoded.
    auto *gl = qobject_cast<QOpenGLWidget *>(m_video);
    if (!gl) {
        return;
    }
    const QImage img = gl->grabFramebuffer();
    if (img.isNull()) {
        return;
    }
    if (!m_freeze) {
        m_freeze = new QLabel(m_video);
        m_freeze->setObjectName(QStringLiteral("TileFreeze"));
        m_freeze->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        m_freeze->setScaledContents(true);
    }
    m_freeze->setPixmap(QPixmap::fromImage(img));
    m_freeze->setGeometry(m_video->rect());
    m_freeze->raise();
    if (m_aiBar) {
        m_aiBar->raise();   // keep the floating AI bar usable above the freeze
    }
    m_freeze->show();
}

void VideoTile::clearFreeze()
{
    if (m_freeze) {
        m_freeze->hide();
    }
}

void VideoTile::armFirstFrameWatchdog()
{
    disarmFirstFrameWatchdog();
    if (!m_liveReconnect || m_intentionalStop) {
        return;
    }
    // 直播起播后 8s 仍未出画 → 判定这次拉流没成功（GB 起流慢/首发连接失败），自动重连。
    m_firstFrameTimer->start(8000);
}

void VideoTile::disarmFirstFrameWatchdog()
{
    if (m_firstFrameTimer) {
        m_firstFrameTimer->stop();
    }
}

void VideoTile::scheduleReconnect(const QString &reason)
{
    if (!m_liveReconnect || m_intentionalStop || m_isVod) {
        return;
    }
    if (m_reconnectTimer && m_reconnectTimer->isActive()) {
        return;   // 已有一次重连在排队，别叠加
    }
    constexpr int kMaxReconnect = 6;
    if (m_reconnectAttempts >= kMaxReconnect) {
        // 连续失败达上限：停在 Failed，露出「重试」按钮交给用户
        setState(Failed, tr("播放失败，请点击重试"));
        return;
    }
    ++m_reconnectAttempts;
    // 前几次快速重连吸收起流瞬态，之后再退避，避免狂拉设备
    const int delayMs = m_reconnectAttempts <= 3 ? 400 : 1500;
    qInfo().noquote() << "[live-reconnect]" << m_channel.channelId << reason
                      << "attempt" << m_reconnectAttempts << "delay" << delayMs << "ms";
    setState(Connecting, tr("连接中断，正在重连(%1)…").arg(m_reconnectAttempts));
    m_reconnectTimer->start(delayMs);
}

void VideoTile::doAutoReconnect()
{
    if (m_intentionalStop || !m_liveReconnect || m_isVod) {
        return;
    }
    // 重新向平台取流（URL 可能已变/需重新拉起推流），经 PlayerWindow→startPlay→openStream
    // 回到本窗格的 play()，再次起播并重新武装首帧看门狗。
    emit retryRequested(m_channel);
}

void VideoTile::applyVideoSettings(const VideoSettings &settings)
{
    if (m_player) {
        m_player->setVideoSettings(settings);
    }
}

void VideoTile::takeSnapshot()
{
    if (!m_player || m_state != Playing) {
        emit snapshotTaken(m_channel, QString(), false);
        return;
    }
    QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (dir.isEmpty()) {
        dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    }
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
    QString safe = m_name.isEmpty() ? m_channel.channelId : m_name;
    safe.replace(QRegExp(QStringLiteral("[\\\\/:*?\"<>|\\s]+")), QStringLiteral("_"));
    const QString path = QDir(dir).filePath(
        QStringLiteral("%1_%2.png").arg(safe, stamp));
    const bool ok = m_player->grabSnapshot(path);
    emit snapshotTaken(m_channel, path, ok);
}

void VideoTile::requestSnapshot()
{
    takeSnapshot();
}

void VideoTile::openAiPopover()
{
    showAiPanel();
}

QWidget *VideoTile::aiPopover() const
{
    return m_aiMenu;
}

void VideoTile::openAiThresholdPopup()
{
    if (m_aiPanel) {
        m_aiPanel->openThresholdPopup();
    }
}

void VideoTile::captureSample(const QString &reason)
{
    if (!m_player || m_lastBoxes.isEmpty()) {
        emit sampleCaptured(m_channel, false);
        return;
    }
    DatasetStore &ds = DatasetStore::instance();
    // 类别字典是受控词表：只有能映射到「项目类别表」的检测框才会进入样本，
    // 未登记的检测（模型自带 COCO 类，如 chair/couch）只用于实时叠加显示，
    // 不再自动注册进类别表——这是之前字典被杂类污染、无法清理的根因。
    // 需要新类别时，在「管理类别」里手动添加（或重训模型后人工登记）。
    QVector<AnalysisBox> boxes;
    const QVector<ClassDef> cls = ds.classes();
    for (const AnalysisBox &srcBox : m_lastBoxes) {
        AnalysisBox b = srcBox;
        bool matched = false;
        for (const ClassDef &c : cls) {
            if ((!b.label.isEmpty() && b.label.compare(c.name, Qt::CaseInsensitive) == 0)
                || (!b.label.isEmpty() && !c.zh.isEmpty() && b.label == c.zh)) {
                b.classId = c.id;
                b.label = c.zh.isEmpty() ? c.name : c.zh;
                matched = true;
                break;
            }
        }
        if (!matched && ds.classIndex(b.classId) >= 0) {
            b.label = ds.className(b.classId);
            matched = true;
        }
        if (matched) {
            boxes.append(b);
        }
    }
    if (boxes.isEmpty()) {
        emit sampleCaptured(m_channel, false);
        return;
    }
    const QString name = m_name.isEmpty() ? m_channel.channelId : m_name;
    const QString path = ds.newFramePath(name);
    const bool ok = m_player->grabSnapshot(path);
    if (ok) {
        // 采样即固化 AI 的判断：boxId 稳定编号，aiClassId/aiScore 记录模型
        // 当时的结论，后续人工改类别不会覆盖这两个字段（审计用）。
        for (int i = 0; i < boxes.size(); ++i) {
            AnalysisBox &b = boxes[i];
            b.boxId = i + 1;
            b.aiClassId = b.classId;
            b.aiScore = b.score;
        }
        ds.add(path, name, m_capturePts, reason, boxes);
    }
    emit sampleCaptured(m_channel, ok);
}

void VideoTile::showConnecting(const QString &text)
{
    // 直播取流占位：进入取流即视为一次直播连接尝试，允许后续 HTTP/建流失败自动重连。
    // 回放网格不会走到这里；这里以 m_livePreview 为准，避免误把回放标成直播。
    m_liveReconnect = m_livePreview;
    m_intentionalStop = false;
    setState(Connecting, text.isEmpty() ? tr("连接中…") : text);
}

void VideoTile::showFailed(const QString &text)
{
    setState(Failed, text.isEmpty() ? tr("播放失败") : text);
    // 取流在 HTTP 层就失败（如 GB 起流超时/设备未响应）：直播自动重连，点播不重连。
    if (!m_intentionalStop && m_liveReconnect && !m_isVod) {
        scheduleReconnect(QStringLiteral("stream-failed"));
    }
}

void VideoTile::setState(State state, const QString &text)
{
    m_state = state;
    QString color;
    switch (state) {
    case Connecting: color = QStringLiteral("#E3B341"); break;
    case Playing:    color = QStringLiteral("#2ECC71"); break;
    case Failed:     color = QStringLiteral("#F85149"); break;
    case Idle:
    default:         color = QStringLiteral("#9AA7B6"); break;
    }
    m_status->setText(QString::fromUtf8("● %1").arg(text));
    m_status->setStyleSheet(QStringLiteral("color:%1;").arg(color));

    m_overlayText->setText(text);
    m_retryBtn->setVisible(state == Failed);
    // Keep the video widget visible while connecting/playing so the engine's
    // OpenGL context is created early (libmpv needs its render context ready
    // before the first frame can be decoded). Once a stream has played, Idle
    // keeps the last frame on screen (mpv keep-open) so the control bar stays
    // usable instead of being replaced by the status panel.
    const bool hasPicture = m_hasPlayed && m_video;
    if (state == Playing || state == Connecting || (state == Idle && hasPicture)) {
        m_stage->setCurrentWidget(m_video ? m_video : m_overlay);
    } else {
        m_stage->setCurrentWidget(m_overlay);
    }
    // 加载层：起播/缓冲时盖住黑板；切片段已有上一帧冻结时不盖暗罩。
    if (auto *sp = static_cast<TileSpinner *>(m_loadingOverlay)) {
        if (state == Connecting) {
            const bool coveredByFreeze = m_hasPlayed && m_freeze && m_freeze->isVisible();
            if (coveredByFreeze) {
                sp->hideNow();
            } else {
                if (!m_hasPlayed) {
                    clearFreeze();   // 初次起播抓到的黑帧没用，撤掉
                }
                sp->showSpinning(text);
            }
        } else if (state != Playing) {
            // Playing 时等首帧真正上屏再淡出（见 firstFrameShown），此处不动。
            sp->hideNow();
        }
    }
    updateTransportUi();
    updateCaptureUi();
}

void VideoTile::setSelected(bool selected)
{
    if (m_selected == selected) {
        return;
    }
    m_selected = selected;
    refreshSelectionStyle();
}

void VideoTile::refreshSelectionStyle()
{
    setProperty("selected", m_selected);
    style()->unpolish(this);
    style()->polish(this);
    updateSelectionRing();
    update();
}

void VideoTile::updateSelectionRing()
{
    if (!m_selRing) {
        return;
    }
    m_selRing->setGeometry(rect());
    if (m_selected) {
        m_selRing->show();
        m_selRing->raise();
    } else {
        m_selRing->hide();
    }
}

void VideoTile::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    updateSelectionRing();
    updateNarrowLayout();
}

void VideoTile::updateNarrowLayout()
{
    if (!m_moreBtn || !m_sharpenBtn || !m_denoiseBtn || !m_ratioBtn) {
        return;
    }
    // 单格过窄（多宫格分屏）时，把低频的画质增强/去噪点/画面比例收进「更多」，
    // 只保留 音频 / 电子放大 / 抓图 / 单屏 / 关闭 五个核心按钮。
    const bool narrow = width() < 260;
    m_sharpenBtn->setVisible(!narrow);
    m_denoiseBtn->setVisible(!narrow);
    m_ratioBtn->setVisible(!narrow);
    m_moreBtn->setVisible(narrow);
}

void VideoTile::mousePressEvent(QMouseEvent *e)
{
    emit clickedTile(m_channel);
    QWidget::mousePressEvent(e);
}

void VideoTile::mouseDoubleClickEvent(QMouseEvent *e)
{
    emit maximizeRequested(m_channel);
    QWidget::mouseDoubleClickEvent(e);
}

// ---------------------------------------------------------------------------
// Transport bar
// ---------------------------------------------------------------------------
QString VideoTile::formatTime(double seconds)
{
    if (seconds < 0) {
        return QStringLiteral("--:--");
    }
    const int t = int(seconds + 0.5);
    const int h = t / 3600;
    const int m = (t / 60) % 60;
    const int s = t % 60;
    if (h > 0) {
        return QStringLiteral("%1:%2:%3").arg(h).arg(m, 2, 10, QLatin1Char('0'))
            .arg(s, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2").arg(m).arg(s, 2, 10, QLatin1Char('0'));
}

// ---------------------------------------------------------------------------
// Floating glass control bar
//
// The bar floats over the bottom of the video (like modern VMS clients /
// streaming players) instead of occupying a strip under the picture, and is
// grouped left→right: transport · timeline · AI strategy · picture · evidence.
// ---------------------------------------------------------------------------
void VideoTile::buildControlBar()
{
    if (!m_video) {
        return;
    }
    // 底部：播放器操作条（名称 / 放大 / 锐化 / 降噪 / 抓图 / 单画面 / 关闭）
    // 父控件是瓦片本身（不是视频面）：它作为布局里的独立底行，位于画面下方，
    // 画面高度只到它的上边缘，不会盖住画面内容。
    m_footer = new QWidget(this);
    m_footer->setObjectName(QStringLiteral("TileBar"));
    m_footer->setAttribute(Qt::WA_StyledBackground, true);
    m_footer->installEventFilter(this);
    auto *row = new QHBoxLayout(m_footer);
    row->setContentsMargins(10, 5, 10, 5);
    row->setSpacing(4);

    auto makeBtn = [this](const QString &text) {
        auto *b = new QToolButton(m_footer);
        b->setObjectName(QStringLiteral("BarBtn"));
        b->setText(text);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        b->setToolButtonStyle(Qt::ToolButtonIconOnly);
        return b;
    };
    // 顶部悬浮 AI 条现在随主题切换（浅色主题浅底深字、深色主题深底浅字），
    // 因此图标用主题色并记住 glyph，随主题变化重绘（见 refreshFooterIcons）。
    auto dressBtn = [](QToolButton *b, icons::Glyph g) {
        b->setProperty("zGlyph", int(g));
        b->setProperty("zDanger", false);
        b->setIcon(themedBarGlyph(g, false));
        b->setIconSize(QSize(18, 18));
    };
    // 底部固定条按钮：记下 glyph + danger，统一 26x26、图标 16，图标随主题重绘。
    auto dressFooter = [](QToolButton *b, icons::Glyph g, bool danger = false) {
        b->setProperty("zGlyph", int(g));
        b->setProperty("zDanger", danger);
        b->setIcon(themedBarGlyph(g, danger, 16));
        b->setIconSize(QSize(16, 16));
        b->setFixedSize(26, 26);
    };
    auto addSep = [this, row]() {
        // 组间仅一条细竖线，左右各留约 6px（间距 4 + 额外 2×2）。
        row->addSpacing(2);
        auto *line = new QFrame(m_footer);
        line->setObjectName(QStringLiteral("BarSep"));
        line->setFrameShape(QFrame::VLine);
        line->setFixedHeight(16);
        row->addWidget(line);
        row->addSpacing(2);
    };

    // ---- audio: per-stream mute (the choice is remembered for new tiles) ----
    // Camera streams often carry a noisy microphone; one click silences this
    // tile only, and the state is persisted so re-opening a channel stays quiet.
    m_muted = QSettings().value(QStringLiteral("player/muted"), false).toBool();
    m_muteBtn = makeBtn(tr("声音"));
    m_muteBtn->setCheckable(true);
    m_muteBtn->setChecked(m_muted);
    connect(m_muteBtn, &QToolButton::toggled, this, [this](bool on) {
        m_muted = on;
        if (m_player) {
            m_player->setMuted(on);
        }
        QSettings().setValue(QStringLiteral("player/muted"), on);
        updateMuteUi();
        emit statusMessage(m_channel, on ? tr("已静音") : tr("取消静音"));
    });
    updateMuteUi();

    m_hasTransport = m_player && m_player->supportsPlaybackControl();

    // ---- transport row (own row, above the action bar, VOD only) ----
    m_transportBar = new QWidget(this);
    m_transportBar->setObjectName(QStringLiteral("TileBar"));
    m_transportBar->setAttribute(Qt::WA_StyledBackground, true);
    auto *trow = new QHBoxLayout(m_transportBar);
    trow->setContentsMargins(10, 4, 10, 4);
    trow->setSpacing(6);

    if (m_hasTransport) {
        m_playBtn = new QToolButton(m_transportBar);
        m_playBtn->setObjectName(QStringLiteral("BarPlay"));
        m_playBtn->setCursor(Qt::PointingHandCursor);
        m_playBtn->setFocusPolicy(Qt::NoFocus);
        m_playBtn->setIcon(QIcon(icons::playPause(
            false, ThemeManager::instance().tokens().text2, 15)));
        m_playBtn->setIconSize(QSize(15, 15));
        m_playBtn->setToolTip(tr("播放 / 暂停"));
        connect(m_playBtn, &QToolButton::clicked, this, [this]() {
            if (!m_player) {
                return;
            }
            if (m_player->state() == MediaState::Playing) {
                m_player->pause();
            } else {
                m_player->play();
            }
        });

        m_timeLabel = new QLabel(QStringLiteral("0:00 / 0:00"), m_transportBar);
        m_timeLabel->setObjectName(QStringLiteral("BarTime"));

        m_posSlider = new TimelineSlider(Qt::Horizontal, m_transportBar);
        m_posSlider->setObjectName(QStringLiteral("BarSeek"));
        m_posSlider->setRange(0, 0);
        m_posSlider->setMinimumWidth(90);
        m_posSlider->setCursor(Qt::PointingHandCursor);
        m_posSlider->setToolTip(tr("拖动定位；点击时间轴色块可跳转"));
        connect(m_posSlider, &TimelineSlider::segmentActivated, this, [this](double t) {
            if (!m_player) {
                return;
            }
            // Jumping to a segment should start playing there, not wait for a
            // separate play click.
            m_player->seek(t);
            if (m_player->state() != MediaState::Playing) {
                m_player->play();
            }
        });
        connect(m_posSlider, &QSlider::sliderPressed, this, [this]() { m_scrubbing = true; });
        connect(m_posSlider, &QSlider::sliderReleased, this, [this]() {
            m_scrubbing = false;
            if (m_player && m_duration > 0) {
                // Release-to-seek-and-play: scrub to a new spot and playback
                // resumes there immediately (mainstream player behaviour),
                // even if it was paused beforehand.
                m_player->seek(m_posSlider->value() / 1000.0);
                if (m_player->state() != MediaState::Playing) {
                    m_player->play();
                }
            }
        });
        connect(m_posSlider, &QSlider::valueChanged, this, [this](int v) {
            if (m_scrubbing && m_timeLabel) {
                m_timeLabel->setText(formatTime(v / 1000.0)
                                     + QStringLiteral(" / ") + formatTime(m_duration));
            }
        });

        // Speed: dropdown with the standard ladder.
        m_speedBtn = new QToolButton(m_transportBar);
        m_speedBtn->setObjectName(QStringLiteral("BarBtn"));
        m_speedBtn->setText(QStringLiteral("1.0x"));
        m_speedBtn->setCursor(Qt::PointingHandCursor);
        m_speedBtn->setFocusPolicy(Qt::NoFocus);
        m_speedBtn->setToolTip(tr("播放速度"));
        m_speedMenu = new QMenu(m_speedBtn);
        for (double s : {1.0, 2.0, 4.0, 8.0, 16.0}) {
            QAction *a = m_speedMenu->addAction(QStringLiteral("%1x").arg(s, 0, 'g', 2));
            a->setCheckable(true);
            a->setChecked(qFuzzyCompare(s, 1.0));
            connect(a, &QAction::triggered, this, [this, s]() { setSpeed(s); });
        }
        m_speedBtn->setMenu(m_speedMenu);
        m_speedBtn->setPopupMode(QToolButton::InstantPopup);

        trow->addWidget(m_playBtn);
        trow->addWidget(m_timeLabel);
        trow->addWidget(m_posSlider, 1);
        trow->addWidget(m_speedBtn);
    }

    // ---- right group 1: AI check (one switch + settings menu) ----
    // The old "AI skip" toggle and its separate caret are merged here: the
    // button itself is the master switch, the menu decides what counts as a
    // target and which actions fire (fast-forward when empty, pause on hit).
    m_aiBtn = makeBtn(tr("AI检查"));
    dressBtn(m_aiBtn, icons::AiScan);
    m_aiBtn->setToolTip(tr("AI 播放检查设置"));
    // The shield opens the settings card; the check itself is driven by the
    // chosen targets (no target = nothing to check).
    connect(m_aiBtn, &QToolButton::clicked, this, &VideoTile::showAiPanel);
    // Persisted similarity threshold (percent). Default 80% — low-confidence
    // boxes around 30% were too noisy to read.
    m_aiMinScore = qBound(0.30f, QSettings().value(QStringLiteral("ai/minScorePct"), 80).toInt() / 100.0f, 0.95f);
    applyDefaultAiClasses();
    buildAiMenu();
    updateAiActiveState();

    // 采集: save the current frame (+ last detections) as a training sample.
    // Only meaningful with AI check on and the global capture switch on.
    m_captureBtn = makeBtn(tr("采样本"));
    dressBtn(m_captureBtn, icons::SampleFrame);
    m_captureBtn->setToolTip(tr("采样本"));
    connect(m_captureBtn, &QToolButton::clicked, this, [this]() {
        if (!m_aiSkip) {
            emit statusMessage(m_channel, tr("请先开启 AI 检查"));
            return;
        }
        if (!m_captureEnabled) {
            emit statusMessage(m_channel, tr("请先在 AI 检查面板中开启「样本采集」"));
            return;
        }
        captureSample(QStringLiteral("manual"));
        updateCaptureUi();
    });
    updateCaptureUi();

    m_ocrBtn = makeBtn(tr("识文字"));
    dressBtn(m_ocrBtn, icons::Ocr);
    m_ocrBtn->setCheckable(true);
    m_ocrBtn->setToolTip(tr("识文字"));
    connect(m_ocrBtn, &QToolButton::toggled, this, [this](bool on) {
        emit ocrToggled(m_channel, on);
        emit statusMessage(m_channel, on ? tr("OCR 识别：开") : tr("OCR 识别：关"));
    });

    m_roiBtn = makeBtn(tr("选区域"));
    dressBtn(m_roiBtn, icons::Roi);
    m_roiBtn->setCheckable(true);
    m_roiBtn->setToolTip(tr("选区域"));
    connect(m_roiBtn, &QToolButton::clicked, this, [this](bool checked) {
        if (!checked) {
            m_roiMode = false;
            m_roi = QRectF();
            if (m_zoomLevel > 0) {
                setZoomLevel(0);   // zoom base was the ROI; restore the picture
            }
            if (m_aiOverlay) {
                m_aiOverlay->setRoi(QRectF());
                m_aiOverlay->setRoiDraft(QRectF());
            }
            if (m_video) {
                m_video->unsetCursor();
            }
            emit roiChanged(m_channel, QRectF());
            emit statusMessage(m_channel, tr("ROI 已清除"));
            return;
        }
        m_roiMode = true;
        if (m_video) {
            m_video->setCursor(Qt::CrossCursor);
        }
        emit statusMessage(m_channel, tr("在画面上拖动框选分析区域"));
    });

    // ---- right group 2: picture ----
    m_zoomBtn = makeBtn(tr("放大"));
    dressFooter(m_zoomBtn, icons::Magnify);
    m_zoomBtn->setToolTip(tr("电子放大"));
    m_zoomBtn->setEnabled(m_player && m_player->supportsVideoCrop());
    connect(m_zoomBtn, &QToolButton::clicked, this, [this]() {
        setZoomLevel((m_zoomLevel + 1) % 3);
    });

    m_sharpenBtn = makeBtn(tr("增画质"));
    dressFooter(m_sharpenBtn, icons::Sparkle);
    m_sharpenBtn->setCheckable(true);
    m_sharpenBtn->setToolTip(tr("画质增强"));
    connect(m_sharpenBtn, &QToolButton::toggled, this, [this](bool on) {
        if (!m_player) {
            return;
        }
        m_player->setShader(on ? ensureSharpenShaderFile() : QString());
        emit statusMessage(m_channel, on ? tr("画质锐化：开") : tr("画质锐化：关"));
    });

    // Voice denoising: rnnoise through the engine's audio filter chain.
    m_denoiseBtn = makeBtn(tr("去噪点"));
    dressFooter(m_denoiseBtn, icons::Wave);
    m_denoiseBtn->setCheckable(true);
    m_denoiseBtn->setToolTip(tr("视频去噪"));
    m_denoiseBtn->setEnabled(m_player && m_player->supportsDenoise());
    connect(m_denoiseBtn, &QToolButton::toggled, this, [this](bool on) {
        if (!m_player) {
            return;
        }
        if (on && !m_player->setDenoise(true)) {
            // Missing model / filter: revert without re-entering this handler.
            const QSignalBlocker blocker(m_denoiseBtn);
            m_denoiseBtn->setChecked(false);
            emit statusMessage(m_channel, tr("语音降噪不可用（缺少 rnnoise 模型）"));
            return;
        }
        if (!on) {
            m_player->setDenoise(false);
        }
        emit statusMessage(m_channel, on ? tr("语音降噪：开") : tr("语音降噪：关"));
    });

    // ---- right group 3: search & evidence ----
    m_scanBtn = makeBtn(tr("智能搜"));
    dressBtn(m_scanBtn, icons::SearchClock);
    m_scanBtn->setCheckable(true);
    m_scanBtn->setToolTip(tr("智能搜"));
    connect(m_scanBtn, &QToolButton::clicked, this, [this](bool checked) {
        if (checked) {
            startScan();
        } else {
            cancelScan();
        }
    });

    m_snapBtn = makeBtn(tr("抓图"));
    dressFooter(m_snapBtn, icons::Snapshot);
    m_snapBtn->setToolTip(tr("抓图"));
    connect(m_snapBtn, &QToolButton::clicked, this, &VideoTile::takeSnapshot);

    // ---- picture fit / aspect: 自适应(默认, 保留黑边完整OSD) / 铺满 / 16:9 / 4:3
    // 位置：底部条右侧、单画面(全屏)按钮左侧，向上弹出菜单。
    m_ratioBtn = makeBtn(tr("画面比例"));
    dressFooter(m_ratioBtn, icons::AspectFit);
    m_ratioBtn->setToolTip(tr("画面比例"));
    m_ratioBtn->setPopupMode(QToolButton::InstantPopup);
    m_ratioMenu = new QMenu(m_ratioBtn);
    m_ratioBtn->setMenu(m_ratioMenu);   // InstantPopup: the menu IS the action
    struct RatioItem { const char *label; AspectMode mode; };
    const RatioItem ratioItems[] = {
        {"自适应 (推荐)", AspectMode::Fit},
        {"铺满窗口",      AspectMode::Stretch},
        {"16:9",          AspectMode::Ratio169},
        {"4:3",           AspectMode::Ratio43},
    };
    auto *ratioGroup = new QActionGroup(m_ratioMenu);
    ratioGroup->setExclusive(true);
    for (const RatioItem &item : ratioItems) {
        QAction *a = m_ratioMenu->addAction(QString::fromUtf8(item.label));
        a->setCheckable(true);
        a->setData(int(item.mode));
        ratioGroup->addAction(a);
        connect(a, &QAction::triggered, this, [this, item]() {
            setAspectMode(item.mode);
            emit statusMessage(m_channel, tr("画面比例：%1").arg(
                item.mode == AspectMode::Fit    ? tr("自适应")
              : item.mode == AspectMode::Stretch? tr("铺满窗口")
              : item.mode == AspectMode::Ratio169 ? QStringLiteral("16:9")
                                                    : QStringLiteral("4:3")));
        });
    }
    m_aspectMode = AspectMode(qBound(0,
        QSettings().value(QStringLiteral("player/aspectMode"), 0).toInt(), 3));
    setAspectMode(m_aspectMode);   // apply to the engine + sync menu checks

    m_evidenceBtn = makeBtn(tr("导证据"));
    dressBtn(m_evidenceBtn, icons::Export);
    m_evidenceBtn->setToolTip(tr("导证据"));
    connect(m_evidenceBtn, &QToolButton::clicked, this, [this]() {
        emit evidenceExportRequested(m_channel);
    });

    // ---- assemble ----
    // 顶部 AI 层：AI 检查 / 采集 / 文字识别 / 区域框选 / 智能检索 / 导出证据
    // 窗格够宽时按钮带中文名称，小窗格自动退回纯图标 + 悬停提示。
    const QVector<QToolButton *> aiButtons = {m_aiBtn, m_captureBtn, m_ocrBtn,
                                              m_roiBtn, m_scanBtn, m_evidenceBtn};
    if (auto *aiLay = m_aiBar ? qobject_cast<QHBoxLayout *>(m_aiBar->layout()) : nullptr) {
        for (QToolButton *b : aiButtons) {
            aiLay->addWidget(b);
        }
    } else {
        // 无渲染面时（异常路径）退回底栏，避免按钮成为无布局的野控件。
        for (QToolButton *b : aiButtons) {
            row->addWidget(b);
        }
    }

    // ---- 单屏 / 关闭 按钮 ----
    auto *maxBtn = new QToolButton(m_footer);
    maxBtn->setObjectName(QStringLiteral("BarBtn"));
    dressFooter(maxBtn, icons::Expand);
    maxBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);
    maxBtn->setToolTip(tr("单画面 / 恢复分屏"));
    maxBtn->setCursor(Qt::PointingHandCursor);
    connect(maxBtn, &QToolButton::clicked, this, [this]() {
        emit maximizeRequested(m_channel);
    });

    auto *closeBtn = new QToolButton(m_footer);
    closeBtn->setObjectName(QStringLiteral("BarBtn"));
    closeBtn->setProperty("role", QStringLiteral("close"));
    dressFooter(closeBtn, icons::Close, true);
    closeBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);
    closeBtn->setToolTip(tr("关闭通道"));
    closeBtn->setCursor(Qt::PointingHandCursor);
    connect(closeBtn, &QToolButton::clicked, this, [this]() {
        emit closeRequested(m_channel);
    });

    // ---- 窄窗格「更多」菜单：收纳画质增强 / 去噪点 / 画面比例 ----
    m_moreBtn = makeBtn(tr("更多"));
    dressFooter(m_moreBtn, icons::ChevronDown);
    m_moreBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_moreBtn->setToolTip(tr("更多"));
    m_moreBtn->setPopupMode(QToolButton::InstantPopup);
    m_moreBtn->setVisible(false);   // 宽窗格默认隐藏，见 updateNarrowLayout()
    m_moreMenu = new QMenu(m_moreBtn);
    m_moreBtn->setMenu(m_moreMenu);

    m_moreSharpenAct = m_moreMenu->addAction(tr("画质增强"));
    m_moreSharpenAct->setCheckable(true);
    connect(m_moreSharpenAct, &QAction::toggled, this, [this](bool on) {
        if (m_sharpenBtn) {
            m_sharpenBtn->setChecked(on);
        }
    });
    m_moreDenoiseAct = m_moreMenu->addAction(tr("视频去噪"));
    m_moreDenoiseAct->setCheckable(true);
    connect(m_moreDenoiseAct, &QAction::toggled, this, [this](bool on) {
        if (m_denoiseBtn) {
            m_denoiseBtn->setChecked(on);
        }
    });
    QMenu *moreRatioSub = m_moreMenu->addMenu(tr("画面比例"));
    m_moreRatioGroup = new QActionGroup(this);
    m_moreRatioGroup->setExclusive(true);
    for (const RatioItem &item : ratioItems) {
        QAction *a = moreRatioSub->addAction(QString::fromUtf8(item.label));
        a->setCheckable(true);
        a->setData(int(item.mode));
        m_moreRatioGroup->addAction(a);
        connect(a, &QAction::triggered, this, [this, item]() {
            setAspectMode(item.mode);
        });
    }
    // 打开前同步勾选态（画质/去噪取按钮状态，画面比例取当前模式）。
    connect(m_moreMenu, &QMenu::aboutToShow, this, [this]() {
        if (m_moreSharpenAct && m_sharpenBtn) {
            m_moreSharpenAct->setChecked(m_sharpenBtn->isChecked());
        }
        if (m_moreDenoiseAct && m_denoiseBtn) {
            m_moreDenoiseAct->setChecked(m_denoiseBtn->isChecked());
        }
        if (m_moreRatioGroup) {
            for (QAction *a : m_moreRatioGroup->actions()) {
                a->setChecked(a->data().toInt() == int(m_aspectMode));
            }
        }
    });

    // ---- 按使用频率分组装配（组间仅一条细竖线） ----
    auto *nameLbl = new QLabel(m_name, m_footer);
    nameLbl->setObjectName(QStringLiteral("BarName"));
    nameLbl->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    row->addWidget(nameLbl, 1);
    auto *dot = new QFrame(m_footer);
    dot->setObjectName(QStringLiteral("BarDot"));
    dot->setFixedSize(6, 6);
    row->insertWidget(0, dot);

    // 组1（高频）：音频 → 电子放大
    row->addWidget(m_muteBtn);
    row->addWidget(m_zoomBtn);
    addSep();
    // 组2（画质与显示）：画质增强 → 去噪点 → 画面比例（窄窗格折叠为「更多」）
    row->addWidget(m_sharpenBtn);
    row->addWidget(m_denoiseBtn);
    row->addWidget(m_ratioBtn);
    row->addWidget(m_moreBtn);
    addSep();
    // 组3（单次动作 / 视图）：抓图 → 单屏
    row->addWidget(m_snapBtn);
    row->addWidget(maxBtn);
    // 组4（终止）：右侧留白 + 分隔线，降低误触
    addSep();
    row->addSpacing(4);
    row->addWidget(closeBtn);

    updateNarrowLayout();   // 应用初始宽窄状态

    if (m_hasTransport) {
        connect(m_player, &IMediaPlayer::positionChanged, this, [this](double pos) {
            if (m_scanning && m_duration > 0) {
                const int pct = int(qBound(0.0, pos / m_duration, 1.0) * 100.0);
                if (m_timeLabel) {
                    m_timeLabel->setText(tr("扫描中 %1%").arg(pct));
                }
                if (pos >= m_duration - 0.4) {
                    finishScan();
                }
                return;
            }
            if (!m_scrubbing && m_duration > 0) {
                if (m_posSlider) {
                    m_posSlider->setValue(int(pos * 1000.0));
                }
                if (m_timeLabel) {
                    m_timeLabel->setText(formatTime(pos) + QStringLiteral(" / ")
                                         + formatTime(m_duration));
                }
            }
        });
        connect(m_player, &IMediaPlayer::durationChanged, this, [this](double d) {
            m_duration = d;
            if (m_posSlider) {
                m_posSlider->setRange(0, d > 0 ? int(d * 1000.0) : 0);
                m_posSlider->setMediaDuration(d);
            }
            if (m_timeLabel) {
                m_timeLabel->setText(formatTime(m_player ? m_player->position() : 0)
                                     + QStringLiteral(" / ") + formatTime(m_duration));
            }
        });
        connect(m_player, &IMediaPlayer::speedChanged, this, [this](double s) {
            if (m_speedBtn) {
                m_speedBtn->setText(QStringLiteral("%1x").arg(s, 0, 'g', 2));
            }
            if (m_speedMenu) {
                for (QAction *a : m_speedMenu->actions()) {
                    a->setChecked(false);
                }
            }
        });
    }

    positionControlBar();
    updateEvidenceBadge();
}

void VideoTile::maybeShowHint()
{
    if (m_hint) {
        return;
    }
    QSettings settings;
    if (settings.value(QStringLiteral("ui/aiHintShown"), false).toBool()) {
        return;
    }
    settings.setValue(QStringLiteral("ui/aiHintShown"), true);
    m_hint = new QLabel(m_video);
    m_hint->setObjectName(QStringLiteral("VideoHint"));
    m_hint->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_hint->setText(tr("提示：画面右上角可开启 AI 检查 / OCR / ROI，悬停按钮可查看说明"));
    m_hint->adjustSize();
    m_hint->show();
    positionControlBar();
    QTimer::singleShot(6500, this, [this]() {
        if (m_hint) {
            m_hint->deleteLater();
            m_hint = nullptr;
        }
    });
}

void VideoTile::positionControlBar()
{
    if (!m_video) {
        return;
    }
    const QRect r = m_video->rect();
    // 底部操作条/回放进度条已是画面下方的独立布局行，不再覆盖画面，这里只负责：
    //   - 顶部 AI 条仍悬浮在画面右上角；
    //   - 小窗格里把回放进度条收进 hover（避免 16 宫格太挤）。
    const bool tinyTile = r.width() < 380 || r.height() < 150;
    const int margin = 8;

    if (m_aiBar) {
        const int ah = m_aiBar->sizeHint().height();
        const int aw = m_aiBar->sizeHint().width();
        m_aiBar->setGeometry(qMax(margin, r.width() - aw - margin), margin,
                             qMin(aw, r.width() - 2 * margin), ah);
        m_aiBar->setProperty("hovered", m_hovered);
        m_aiBar->style()->unpolish(m_aiBar);
        m_aiBar->style()->polish(m_aiBar);
        m_aiBar->show();
        m_aiBar->raise();
    }

    // 回放进度条只在点播播放时出现；直播没有可拖拽时间轴。
    const bool showTransport = m_transportBar && m_hasTransport && m_isVod
                               && (!tinyTile || m_hovered);
    if (m_transportBar) {
        m_transportBar->setVisible(showTransport);
    }

    // 一次性使用提示：浮在画面底部居中。
    if (m_hint) {
        m_hint->adjustSize();
        m_hint->move(qMax(margin, (r.width() - m_hint->width()) / 2),
                     qMax(margin, r.height() - m_hint->height() - margin));
        m_hint->raise();
    }

    // The bars above were just raised; keep the selection ring on top of them.
    if (m_selRing && m_selected) {
        m_selRing->raise();
    }
}

void VideoTile::updateMuteUi()
{
    if (!m_muteBtn) {
        return;
    }
    // Rest = speaker with waves, active/checked = crossed-out speaker, both in
    // the same two-tone scheme as the other bottom-bar actions (theme-aware).
    const ThemeTokens &t = ThemeManager::instance().tokens();
    const QColor rest = t.text2;
    const QColor active = t.accent;
    QIcon ic;
    ic.addPixmap(icons::glyph(icons::VolumeOn, rest, 16), QIcon::Normal, QIcon::Off);
    ic.addPixmap(icons::glyph(icons::VolumeOff, active, 16), QIcon::Normal, QIcon::On);
    ic.addPixmap(icons::glyph(icons::VolumeOff, active, 16), QIcon::Active, QIcon::On);
    m_muteBtn->setIcon(ic);
    m_muteBtn->setIconSize(QSize(16, 16));
    m_muteBtn->setFixedSize(26, 26);
    m_muteBtn->setToolTip(m_muted ? tr("开启声音") : tr("静音"));
}

void VideoTile::refreshFooterIcons()
{
    // Re-render every bar glyph with the current theme palette — both the fixed
    // bottom bar and the floating top AI bar follow the light/dark theme now.
    // Buttons remember their glyph in the "zGlyph" property when dressed.
    const QList<QWidget *> bars = {m_footer, m_aiBar};
    for (QWidget *bar : bars) {
        if (!bar) {
            continue;
        }
        const QList<QToolButton *> btns = bar->findChildren<QToolButton *>();
        for (QToolButton *b : btns) {
            const QVariant g = b->property("zGlyph");
            if (g.isValid()) {
                b->setIcon(themedBarGlyph(icons::Glyph(g.toInt()),
                                          b->property("zDanger").toBool(),
                                          b->iconSize().width()));
            }
        }
    }
    updateMuteUi();
    updateTransportUi();
}

void VideoTile::updateEvidenceBadge()
{
    if (!m_evidenceBtn) {
        return;
    }
    const int n = m_evidence.size();
    m_evidenceBtn->setText(n > 0 ? tr("导出证据 ·%1").arg(n) : tr("导出证据"));
}

void VideoTile::setSpeed(double speed)
{
    if (!m_player) {
        return;
    }
    m_player->setSpeed(speed);
}

void VideoTile::setAspectMode(zp::AspectMode mode)
{
    m_aspectMode = mode;
    if (m_player) {
        m_player->setAspectMode(mode);
    }
    QSettings().setValue(QStringLiteral("player/aspectMode"), int(mode));
    if (m_ratioMenu) {
        for (QAction *a : m_ratioMenu->actions()) {
            a->setChecked(a->data().toInt() == int(mode));
        }
    }
}

// ---------------------------------------------------------------------------
// Electronic zoom (1x / 2x / 4x, wheel to change, drag to pan)
// ---------------------------------------------------------------------------
QRectF VideoTile::zoomCropRect() const
{
    const QRectF base = m_roi.isEmpty() ? QRectF(0.0, 0.0, 1.0, 1.0) : m_roi;
    const double scale = 1.0 / double(1 << m_zoomLevel);   // level 1 -> 1/2, 2 -> 1/4
    const double w = base.width() * scale;
    const double h = base.height() * scale;
    QPointF c(m_zoomCenter);
    if (w < base.width()) {
        c.setX(qBound(base.left() + w / 2.0, c.x(), base.right() - w / 2.0));
    }
    if (h < base.height()) {
        c.setY(qBound(base.top() + h / 2.0, c.y(), base.bottom() - h / 2.0));
    }
    return QRectF(c.x() - w / 2.0, c.y() - h / 2.0, w, h);
}

void VideoTile::applyZoom()
{
    if (!m_player) {
        return;
    }
    if (m_zoomLevel <= 0) {
        m_player->setVideoCrop(QRectF());
        if (m_aiOverlay) {
            m_aiOverlay->setRoi(m_roi);
        }
        // Analysis ROI applies again once the full picture is visible.
        emit roiChanged(m_channel, m_roi);
        if (m_video) {
            m_video->unsetCursor();
        }
        return;
    }
    m_player->setVideoCrop(zoomCropRect());
    // The visible picture IS the crop, so the service must not re-apply the
    // ROI, and the dashed frame would be meaningless over the zoomed view.
    if (m_aiOverlay) {
        m_aiOverlay->setRoi(QRectF());
    }
    emit roiChanged(m_channel, QRectF());
    if (m_video && !m_roiMode) {
        m_video->setCursor(Qt::OpenHandCursor);
    }
}

void VideoTile::setZoomLevel(int level)
{
    m_zoomLevel = qBound(0, level, 2);
    if (m_zoomLevel > 0) {
        const QRectF base = m_roi.isEmpty() ? QRectF(0.0, 0.0, 1.0, 1.0) : m_roi;
        m_zoomCenter = base.center();
    }
    if (m_zoomBtn) {
        m_zoomBtn->setText(m_zoomLevel > 0
                               ? tr("电子放大 %1x").arg(1 << m_zoomLevel)
                               : tr("电子放大"));
    }
    applyZoom();
    emit statusMessage(m_channel,
                       m_zoomLevel > 0
                           ? tr("电子放大：%1x（滚轮调整，拖动平移）").arg(1 << m_zoomLevel)
                           : tr("电子放大：关"));
}

// ---------------------------------------------------------------------------
// Smart timeline: fast scan
// ---------------------------------------------------------------------------
void VideoTile::startScan()
{
    if (!m_player || !m_player->supportsPlaybackControl() || m_duration <= 0.0) {
        if (m_scanBtn) {
            m_scanBtn->setChecked(false);
        }
        return;
    }
    if (m_scanning) {
        return;
    }
    m_scanning = true;
    m_scanSamples.clear();
    if (m_posSlider) {
        m_posSlider->clearSegments();
    }
    m_scanPrevSpeed = m_player->speed();
    m_scanPrevMuted = m_player->muted();
    m_scanPrevPos = m_player->position();
    if (m_scanBtn) {
        m_scanBtn->setText(tr("停止"));
    }
    // Scan fast but not so fast that consecutive analysis frames are far apart
    // in media time: at 8x a 4 fps analysis cadence still samples every ~2 s.
    m_player->setMuted(true);
    m_player->setSpeed(8.0);
    m_player->seek(0.0);
    m_player->play();
}

void VideoTile::finishScan()
{
    if (!m_scanning) {
        return;
    }
    m_scanning = false;
    if (m_player) {
        m_player->pause();
        m_player->setSpeed(m_scanPrevSpeed > 0.0 ? m_scanPrevSpeed : 1.0);
        m_player->setMuted(m_scanPrevMuted);
        // Leave the user where they were before the scan, not at the end.
        m_player->seek(m_scanPrevPos > 0.0 ? m_scanPrevPos : 0.0);
    }
    if (m_scanBtn) {
        m_scanBtn->setText(tr("智能检索"));
        m_scanBtn->setChecked(false);
    }
    const QVector<TimelineSegment> segs = buildTimeline(m_scanSamples, 3.0);
    if (qEnvironmentVariableIsSet("ZP_AI_TRACE")) {
        QStringList parts;
        for (const TimelineSegment &s : segs) {
            parts << QStringLiteral("%1-%2 x%3").arg(s.start, 0, 'f', 1)
                         .arg(s.end, 0, 'f', 1).arg(s.peak);
        }
        qInfo().noquote() << "[scan] samples=" << m_scanSamples.size()
                          << "segments=" << segs.size() << parts.join(QLatin1Char(' '));
    }
    if (m_posSlider) {
        m_posSlider->setSegments(segs);
    }
    if (m_timeLabel) {
        m_timeLabel->setText(formatTime(m_player ? m_player->position() : 0.0)
                             + QStringLiteral(" / ") + formatTime(m_duration));
    }
    emit scanFinished(m_channel, segs.size());
}

void VideoTile::cancelScan()
{
    if (!m_scanning) {
        return;
    }
    m_scanning = false;
    if (m_player) {
        m_player->pause();
        m_player->setSpeed(m_scanPrevSpeed > 0.0 ? m_scanPrevSpeed : 1.0);
        m_player->setMuted(m_scanPrevMuted);
        if (m_scanPrevPos > 0.0) {
            m_player->seek(m_scanPrevPos);
        }
    }
    if (m_scanBtn) {
        m_scanBtn->setText(tr("智能检索"));
    }
    if (m_timeLabel) {
        m_timeLabel->setText(formatTime(m_player ? m_player->position() : 0.0)
                             + QStringLiteral(" / ") + formatTime(m_duration));
    }
}

void VideoTile::updateTransportUi()
{
    if (m_playBtn) {
        // The engine is the source of truth: after pausing it reports Paused,
        // which is what flips the icon (the tile's own state only tracks the
        // higher-level display states).
        const bool playing = m_player && m_player->state() == MediaState::Playing;
        const ThemeTokens &t = ThemeManager::instance().tokens();
        m_playBtn->setIcon(QIcon(icons::playPause(
            playing, playing ? t.accent : t.text2, 15)));
        m_playBtn->setToolTip(playing ? tr("暂停") : tr("播放"));
    }
}

// ---------------------------------------------------------------------------
// AI overlay
// ---------------------------------------------------------------------------
void VideoTile::setAnalysisResult(const zp::AnalysisResult &result)
{
    // Remember the latest result so a failure sample can be captured on demand.
    m_lastBoxes = result.boxes;
    m_capturePts = result.pts;

    // Detection boxes are only drawn while AI check is enabled; switching it
    // off clears the overlay. The analysis pipeline keeps running so the
    // on-demand 智能检索 (scan) and evidence export still work.
    if (m_aiOverlay) {
        if (m_aiSkip) {
            QVector<AnalysisBox> shown;
            shown.reserve(result.boxes.size());
            for (const AnalysisBox &b : result.boxes) {
                if (b.score >= m_aiMinScore && m_aiClasses.contains(b.classId)) {
                    shown.append(b);
                }
            }
            m_aiOverlay->setBoxes(shown, result.videoRect);
        } else {
            m_aiOverlay->clear();
        }
    }
    if (m_scanning && result.pts >= 0.0) {
        PresenceSample s;
        s.t = result.pts;
        const bool coco = cocoModel();
        for (const AnalysisBox &b : result.boxes) {
            if (b.score < m_aiMinScore) {
                continue;
            }
            if (!coco) {
                // Custom model: any configured class counts as presence.
                if (m_aiClasses.contains(b.classId)) {
                    s.persons++;
                }
                continue;
            }
            switch (b.classId) {
            case 0: s.persons++; break;
            case 2: case 3: case 5: case 7: s.vehicles++; break;
            case 15: case 16: case 17: case 18: case 19:
            case 20: case 21: case 22: case 23: s.animals++; break;
            default: break;
            }
        }
        m_scanSamples.append(s);
    }
    updateAiSkip(result.pts, result.boxes);
    updateEvidence(result.pts, result.boxes);

    // Auto-collect "hard" samples: a plausible but low-confidence box (below
    // the display threshold) is exactly what retraining benefits from most.
    // Only runs while the user has switched 样本采集 on, and is throttled per
    // tile so a busy scene cannot flood the dataset.
    if (m_captureEnabled && !m_scanning && m_state == Playing && m_player
        && m_player->supportsFrameTap()) {
        bool suspicious = false;
        for (const AnalysisBox &b : result.boxes) {
            if (b.score >= 0.15f && b.score < m_aiMinScore) {
                suspicious = true;
                break;
            }
        }
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (suspicious && now - m_lastCaptureMs > 6000) {
            m_lastCaptureMs = now;
            captureSample(QStringLiteral("low_conf"));
        }
    }
}

void VideoTile::setAiSkipEnabled(bool on)
{
    m_aiSkip = on;
    m_lastPresenceMs = 0;
    m_lastSeekMs = 0;
    if (!on && m_aiOverlay) {
        m_aiOverlay->clear();   // hide boxes immediately when AI check is off
    }
    if (m_aiPanel) {
        m_aiPanel->setAiCheckEnabled(on);
    }
    updateAiActiveState();
    updateCaptureUi();
}

// ---------------------------------------------------------------------------
// Sample collection (capture switch + manual 采集 button)
// ---------------------------------------------------------------------------
bool VideoTile::cocoModel() const
{
    // An empty list means "no detector metadata" (e.g. the dev stats analyzer);
    // keep the COCO semantics then so existing behaviour is unchanged.
    return m_classNames.isEmpty() || YoloDetector::looksLikeCoco(m_classNames);
}

void VideoTile::setClassNames(const QStringList &names)
{
    if (m_classNames == names) {
        return;
    }
    m_classNames = names;
    applyDefaultAiClasses();
    buildAiMenu();   // target semantics / labels depend on the model's classes
}

void VideoTile::setCaptureEnabled(bool on)
{
    m_captureEnabled = on;
    if (m_aiPanel) {
        m_aiPanel->setCaptureEnabled(on);
    }
    updateCaptureUi();
}

void VideoTile::applyDefaultAiClasses()
{
    m_aiClasses.clear();
    if (cocoModel()) {
        for (int id : {0, 2, 3, 5, 7, 16}) {
            m_aiClasses.insert(id);
        }
    } else {
        for (int i = 0; i < m_classNames.size(); ++i) {
            m_aiClasses.insert(i);
        }
    }
}

void VideoTile::updateCaptureUi()
{
    if (!m_captureBtn) {
        return;
    }
    const bool ready = m_aiSkip && m_captureEnabled && m_state == Playing
                       && m_player != nullptr;
    m_captureBtn->setEnabled(ready);
}

void VideoTile::buildAiMenu()
{
    if (!m_aiBtn) {
        return;
    }
    if (m_aiMenu) {
        m_aiMenu->hide();
        m_aiMenu->deleteLater();
        m_aiMenu = nullptr;
        m_aiPanel = nullptr;
    }

    // A frameless, translucent QMenu is just the popup host here: all of the
    // visuals come from the embedded card (see AiCheckPanel), so no native
    // menu chrome, padding or drop shadow leaks through.
    auto *aiMenu = new QMenu(this);
    aiMenu->setObjectName(QStringLiteral("AiPopoverMenu"));
    aiMenu->setWindowFlags(aiMenu->windowFlags() | Qt::FramelessWindowHint
                           | Qt::NoDropShadowWindowHint);
    aiMenu->setAttribute(Qt::WA_TranslucentBackground, true);
    aiMenu->setStyleSheet(QStringLiteral(
        "QMenu#AiPopoverMenu{background:transparent;border:none;padding:0px;margin:0px;}"));
    m_aiMenu = aiMenu;

    m_aiPanel = new AiCheckPanel(aiMenu);
    auto *host = new QWidgetAction(aiMenu);
    host->setDefaultWidget(m_aiPanel);
    aiMenu->addAction(host);

    connect(m_aiPanel, &AiCheckPanel::aiCheckToggled, this, [this](bool on) {
        setAiSkipEnabled(on);
        emit statusMessage(m_channel, on ? tr("AI 检查：开") : tr("AI 检查：关"));
    });
    connect(m_aiPanel, &AiCheckPanel::targetsChanged, this, [this](const QSet<int> &ids) {
        m_aiClasses = ids;
        emit statusMessage(m_channel, ids.isEmpty()
                           ? tr("未选择检查目标，检测不会输出结果")
                           : tr("AI 检查目标已更新"));
    });
    connect(m_aiPanel, &AiCheckPanel::thresholdChanged, this, [this](int pct) {
        m_aiMinScore = pct / 100.0f;
        QSettings().setValue(QStringLiteral("ai/minScorePct"), pct);
        emit statusMessage(m_channel, tr("相似度阈值：%1%").arg(pct));
    });
    connect(m_aiPanel, &AiCheckPanel::skipEmptyToggled, this, [this](bool on) {
        m_aiSkipEmpty = on;
        emit statusMessage(m_channel, on ? tr("无目标跳过：开") : tr("无目标跳过：关"));
    });
    connect(m_aiPanel, &AiCheckPanel::pauseOnHitToggled, this, [this](bool on) {
        m_aiPauseOnHit = on;
        emit statusMessage(m_channel, on ? tr("检出目标暂停：开") : tr("检出目标暂停：关"));
    });
    connect(m_aiPanel, &AiCheckPanel::captureToggled, this, [this](bool on) {
        setCaptureEnabled(on);
        emit captureSettingChanged(on);
        emit statusMessage(m_channel, on ? tr("样本采集：开") : tr("样本采集：关"));
    });

    syncAiPanel();
}

void VideoTile::syncAiPanel()
{
    if (!m_aiPanel) {
        return;
    }
    m_aiPanel->setCustomModel(!cocoModel());
    m_aiPanel->setTargets(m_aiClasses);
    m_aiPanel->setThresholdPct(qRound(m_aiMinScore * 100.0f));
    m_aiPanel->setAiCheckEnabled(m_aiSkip);
    m_aiPanel->setSkipEmpty(m_aiSkipEmpty);
    m_aiPanel->setPauseOnHit(m_aiPauseOnHit);
    m_aiPanel->setCaptureEnabled(m_captureEnabled);
}

void VideoTile::showAiPanel()
{
    if (!m_aiMenu || !m_aiPanel || !m_aiBtn) {
        return;
    }
    if (m_aiMenu->isVisible()) {
        m_aiMenu->hide();
        return;
    }
    syncAiPanel();

    const QSize hint = m_aiPanel->sizeHint();
    const QPoint anchor = m_aiBtn->mapToGlobal(QPoint(m_aiBtn->width(), m_aiBtn->height()));
    // Align the card's right edge with the button and leave a 6 px gap; the
    // panel's transparent shadow margin is compensated for.
    m_aiMenu->popup(QPoint(anchor.x() - hint.width() + AiCheckPanel::kShadow,
                           anchor.y() + 6 - AiCheckPanel::kShadow));
}

void VideoTile::updateAiActiveState()
{
    if (!m_aiBtn) {
        return;
    }
    const QColor rest(0xC7, 0xCD, 0xD4);
    const QColor hot(0x8A, 0xB4, 0xF8);
    QIcon ic;
    ic.addPixmap(icons::glyph(icons::AiScan, rest, 18), QIcon::Normal, QIcon::Off);
    ic.addPixmap(icons::glyph(icons::AiScan, hot, 18), QIcon::Normal, QIcon::On);
    ic.addPixmap(icons::glyph(icons::AiScan, hot, 18), QIcon::Active, QIcon::Off);
    m_aiBtn->setIcon(ic);
    m_aiBtn->setIconSize(QSize(18, 18));
    m_aiBtn->setProperty("aiActive", m_aiSkip);
    m_aiBtn->style()->unpolish(m_aiBtn);
    m_aiBtn->style()->polish(m_aiBtn);
}

void VideoTile::updateAiSkip(double pts, const QVector<AnalysisBox> &boxes)
{
    if (!m_aiSkip || !m_player || !m_player->supportsPlaybackControl()) {
        return;
    }
    // No target selected means nothing can ever be "present"; skipping would
    // race through the whole file, so the strategy stays inert.
    if (m_aiClasses.isEmpty()) {
        return;
    }
    if (m_player->state() != MediaState::Playing) {
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    bool present = false;
    for (const AnalysisBox &b : boxes) {
        if (b.score >= m_aiMinScore && m_aiClasses.contains(b.classId)) {
            present = true;
            break;
        }
    }
    if (present) {
        m_lastPresenceMs = now;
        if (m_aiSkipping) {
            // A configured target appeared after a skip: settle back to normal
            // speed so the operator can actually watch what showed up.
            m_aiSkipping = false;
            if (m_player->speed() > 1.001) {
                m_player->setSpeed(1.0);
            }
        }
        if (m_aiPauseOnHit && !m_aiPausedForHit && !m_scanning) {
            m_aiPausedForHit = true;
            m_player->pause();
            emit statusMessage(m_channel, tr("AI 检查：检出目标，已暂停"));
        }
        return;
    }
    m_aiPausedForHit = false;
    if (!m_aiSkipEmpty) {
        return;
    }
    if (m_lastPresenceMs == 0) {
        m_lastPresenceMs = now;
        return;
    }

    static const int graceMs = []() {
        const int v = qEnvironmentVariableIntValue("ZP_AI_GRACE_MS");
        return v > 0 ? v : 3000;
    }();
    static const int cooldownMs = 1200;
    static const double jumpSec = 10.0;
    if (now - m_lastPresenceMs < graceMs || now - m_lastSeekMs < cooldownMs) {
        return;
    }

    const double pos = m_player->position();
    const double dur = m_player->duration();
    if (pos < 0 || dur <= 0) {
        return;
    }
    const double target = pos + jumpSec;
    if (target >= dur - 0.5) {
        return;   // near the end; let it play out
    }
    m_lastSeekMs = now;
    m_lastPresenceMs = now;
    m_aiSkipping = true;
    closeOpenEvidence(pos, true);
    m_player->seek(target);
}

// ---------------------------------------------------------------------------
// Evidence accumulation
// ---------------------------------------------------------------------------
namespace {

bool isSalientClass(int classId)
{
    // Person, vehicles (0..8) and animals (14..23). Furniture noise is skipped.
    return (classId >= 0 && classId <= 8) || (classId >= 14 && classId <= 23);
}

} // namespace

QString VideoTile::captureEvidenceThumbnail()
{
    if (!m_player) {
        return QString();
    }
    QString dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    if (dir.isEmpty()) {
        return QString();
    }
    const QString name = QStringLiteral("zp_ev_%1_%2.jpg")
                             .arg(m_player->playerId())
                             .arg(QDateTime::currentMSecsSinceEpoch());
    const QString path = QDir(dir).filePath(name);
    if (m_player->grabSnapshot(path)) {
        return path;
    }
    return QString();
}

void VideoTile::updateEvidence(double pts, const QVector<AnalysisBox> &boxes)
{
    if (pts < 0) {
        return;
    }
    // A seek breaks continuity; finish every open span at the new position.
    if (m_lastPts >= 0 && pts < m_lastPts - 0.5) {
        closeOpenEvidence(pts, true);
    }
    m_lastPts = pts;

    QHash<int, int> counts;
    QHash<int, QString> labels;
    for (const AnalysisBox &b : boxes) {
        if (b.score < m_aiMinScore || !isSalientClass(b.classId)) {
            continue;
        }
        counts[b.classId] += 1;
        if (!labels.contains(b.classId) || b.score > 0.f) {
            labels[b.classId] = b.label;
        }
    }

    for (auto it = counts.constBegin(); it != counts.constEnd(); ++it) {
        const int cls = it.key();
        if (m_openEvents.contains(cls)) {
            EvidenceEvent &ev = m_evidence[m_openEvents.value(cls)];
            ev.end = pts;
            ev.peakCount = qMax(ev.peakCount, it.value());
        } else if (m_evidence.size() < 5000) {
            EvidenceEvent ev;
            ev.start = pts;
            ev.end = pts;
            ev.classId = cls;
            ev.label = labels.value(cls);
            ev.peakCount = it.value();
            ev.thumbSource = captureEvidenceThumbnail();
            m_evidence.append(ev);
            m_openEvents.insert(cls, m_evidence.size() - 1);
        }
    }

    // Close spans whose class has been absent for more than 2 seconds.
    QHash<int, int> still;
    for (auto it = m_openEvents.constBegin(); it != m_openEvents.constEnd(); ++it) {
        const int idx = it.value();
        const EvidenceEvent &ev = m_evidence.at(idx);
        if (!counts.contains(it.key()) && pts - ev.end > 2.0) {
            continue;   // closed
        }
        still.insert(it.key(), idx);
    }
    m_openEvents = still;
    updateEvidenceBadge();
}

void VideoTile::closeOpenEvidence(double atPts, bool all)
{
    if (all) {
        m_openEvents.clear();
        return;
    }
    QHash<int, int> still;
    for (auto it = m_openEvents.constBegin(); it != m_openEvents.constEnd(); ++it) {
        const EvidenceEvent &ev = m_evidence.at(it.value());
        if (atPts >= 0 && atPts - ev.end > 2.0) {
            continue;
        }
        still.insert(it.key(), it.value());
    }
    m_openEvents = still;
}

bool VideoTile::exportEvidence(const QString &outDir, QString *error)
{
    closeOpenEvidence(m_player ? m_player->position() : -1.0, true);
    const QString media = m_name.isEmpty() ? m_channel.channelId : m_name;
    return EvidenceExporter::writeReport(media, m_evidence, outDir, error);
}

void VideoTile::setOcrEnabled(bool on)
{
    if (m_ocrBtn) {
        m_ocrBtn->setChecked(on);   // emits ocrToggled
    }
}

void VideoTile::setRoiRect(const QRectF &roi)
{
    m_roi = roi.normalized();
    if (m_aiOverlay) {
        m_aiOverlay->setRoi(m_roi);
    }
    if (m_roiBtn) {
        m_roiBtn->setChecked(!m_roi.isEmpty());
    }
    if (m_roi.isEmpty() && m_zoomLevel > 0) {
        setZoomLevel(0);
    } else if (m_zoomLevel > 0) {
        m_zoomCenter = m_roi.center();
        applyZoom();
    }
    emit roiChanged(m_channel, m_roi);
}

void VideoTile::setZoomEnabled(bool on)
{
    setZoomLevel(on ? 1 : 0);
}

void VideoTile::setSharpenEnabled(bool on)
{
    if (m_sharpenBtn) {
        m_sharpenBtn->setChecked(on);
    }
}

void VideoTile::setDenoiseEnabled(bool on)
{
    if (m_denoiseBtn) {
        m_denoiseBtn->setChecked(on);
    }
}

bool VideoTile::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_video && event->type() == QEvent::Resize && m_aiOverlay && m_video) {
        m_aiOverlay->setGeometry(m_video->rect());
        m_aiOverlay->raise();
        if (auto *sp = static_cast<TileSpinner *>(m_loadingOverlay)) {
            sp->setGeometry(m_video->rect());
            if (sp->isVisible()) {
                sp->raise();
            }
        }
        positionControlBar();
    }

    // 窗格任意子控件（AI 条 / 底部条）的进入离开都视为窗格悬停，确保
    // 小窗格从任一悬浮条移入时不会闪烁隐藏。
    if (event->type() == QEvent::Enter || event->type() == QEvent::Leave) {
        if (watched == m_aiBar || watched == m_footer || watched == m_transportBar) {
            m_hovered = (event->type() == QEvent::Enter);
            positionControlBar();
        }
    }

    // ---- hover reveal for small tiles ----
    if (watched == m_video && m_video && event->type() == QEvent::Enter) {
        m_hovered = true;
        positionControlBar();
    } else if (watched == m_video && m_video && event->type() == QEvent::Leave) {
        // Moving onto the bar itself (a child) must not hide it mid-click.
        if (!m_footer || !m_footer->underMouse()) {
            m_hovered = false;
            positionControlBar();
        }
    }

    // ---- ROI rubber band ----
    // ---- wheel zoom + drag pan while the electronic zoom is active ----
    if (watched == m_video && m_video && !m_roiMode && m_zoomLevel > 0) {
        if (event->type() == QEvent::Wheel) {
            auto *we = static_cast<QWheelEvent *>(event);
            const int dy = we->angleDelta().y();
            if (dy != 0) {
                setZoomLevel(dy > 0 ? qMin(2, m_zoomLevel + 1)
                                    : qMax(0, m_zoomLevel - 1));
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonPress) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton) {
                m_panning = true;
                m_panLast = me->pos();
                m_video->setCursor(Qt::ClosedHandCursor);
                return true;
            }
        } else if (event->type() == QEvent::MouseMove && m_panning) {
            auto *me = static_cast<QMouseEvent *>(event);
            const QSizeF size = m_video->size();
            if (size.width() > 0 && size.height() > 0) {
                // Move the crop opposite to the drag so the picture follows the
                // cursor, scaled by how much of the frame the crop covers.
                const QRectF crop = zoomCropRect();
                const double dx = -(me->pos().x() - m_panLast.x()) / size.width()
                                  * crop.width();
                const double dy = -(me->pos().y() - m_panLast.y()) / size.height()
                                  * crop.height();
                m_zoomCenter += QPointF(dx, dy);
                m_panLast = me->pos();
                applyZoom();
            }
            return true;
        } else if (event->type() == QEvent::MouseButtonRelease && m_panning) {
            m_panning = false;
            m_video->setCursor(Qt::OpenHandCursor);
            return true;
        }
    }

    if (watched == m_video && m_roiMode && m_video) {
        const QSizeF size = m_video->size();
        auto normalized = [&](const QPointF &p) {
            return QPointF(qBound(0.0, p.x() / qMax(1.0, size.width()), 1.0),
                           qBound(0.0, p.y() / qMax(1.0, size.height()), 1.0));
        };
        if (event->type() == QEvent::MouseButtonPress) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton) {
                m_draggingRoi = true;
                m_roiStart = normalized(me->pos());
                if (m_aiOverlay) {
                    m_aiOverlay->setRoiDraft(QRectF(m_roiStart, m_roiStart));
                }
                return true;   // swallow: the click is a selection, not a tile click
            }
        } else if (event->type() == QEvent::MouseMove && m_draggingRoi) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (m_aiOverlay) {
                m_aiOverlay->setRoiDraft(
                    QRectF(m_roiStart, normalized(me->pos())).normalized());
            }
            return true;
        } else if (event->type() == QEvent::MouseButtonRelease && m_draggingRoi) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton) {
                m_draggingRoi = false;
                const QRectF draft =
                    QRectF(m_roiStart, normalized(me->pos())).normalized();
                if (m_aiOverlay) {
                    m_aiOverlay->setRoiDraft(QRectF());
                }
                // A click without a drag (a few pixels) cancels the selection.
                if (draft.width() > 0.03 && draft.height() > 0.03) {
                    m_roi = draft;
                    m_roiMode = false;
                    if (m_video) {
                        m_video->unsetCursor();
                    }
                    if (m_aiOverlay) {
                        m_aiOverlay->setRoi(m_roi);
                    }
                    if (m_zoomLevel > 0) {
                        // Re-apply the zoom with the freshly framed ROI as base.
                        m_zoomCenter = m_roi.center();
                        applyZoom();
                    } else {
                        emit roiChanged(m_channel, m_roi);
                    }
                } else if (m_roiBtn) {
                    // Nothing framed: leave selection mode so the tile is
                    // normally clickable again. With an existing ROI the button
                    // stays checked (ROI still active).
                    m_roiMode = false;
                    if (m_video) {
                        m_video->unsetCursor();
                    }
                    m_roiBtn->setChecked(!m_roi.isEmpty());
                }
                return true;
            }
        }
    }

    return QWidget::eventFilter(watched, event);
}

} // namespace zp
