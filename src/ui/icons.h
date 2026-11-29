#ifndef ZP_ICONS_H
#define ZP_ICONS_H

#include <QIcon>
#include <QPixmap>
#include <QColor>

namespace zp {
namespace icons {

// Painted, theme-colored vector icons (no image assets required).
QIcon folder(bool online = true);
QIcon camera(bool online = true);
QPixmap folderPixmap(const QColor &color, int size);
QPixmap cameraPixmap(const QColor &color, int size);

// Filled play triangle / pause bars for the transport control.
QPixmap playPause(bool playing, const QColor &color, int size = 16);

// Product logo mark: hexagon "smart IoT engine" in a rounded gradient tile.
QPixmap appLogo(int size);

// Stroked line icons (24x24 grid), theme-colored.
enum Glyph {
    User, Lock, Eye, Gear, Search, Grid1, Grid4, Grid9,
    Close, Expand, Refresh, ChevronDown, ArrowRight, Sun, Moon,
    WinMin, WinMax, WinRestore,
    // AI control-bar icon set (16 px line icons, theme-coloured).
    AiScan,      // corner brackets + centre dot: AI 检查
    FastSkip,    // double chevron: 无人快进
    Ocr,         // text lines + scan corners: OCR 识别
    Roi,         // frame with corner handles: ROI 圈选
    Magnify,     // magnifier with plus: 电子放大
    Sparkle,     // four-point star: 画质锐化
    Wave,        // waveform with slash: 语音降噪
    SearchClock, // magnifier with clock: 智能检索
    Export,      // arrow into tray: 导出证据
    Snapshot,    // line camera: 抓图
    VolumeOn,    // speaker with sound arcs: 有声
    VolumeOff,   // crossed-out speaker: 静音
    SampleFrame, // sample box + centre crosshair: 采集样本
    AspectFit,   // frame + inner fit rect: 画面比例
    Person,      // head + shoulders: 检查目标·人
    Car,         // car silhouette: 检查目标·车
    Dog,         // dog head with floppy ears: 检查目标·狗
    // Split-layout pictograms for the layout bar.
    Layout1,     // single pane
    Layout2x2,   // 2x2 grid
    Layout3x3,   // 3x3 grid
    Layout4x4,   // 4x4 grid
    Layout1p5,   // one big pane + five small panes
    // Product UI glyphs (nav / actions).
    Queue,       // stacked rows: 待标注
    Annotate,    // pen: 标注
    CheckBadge,  // circled check: 质检
    Bolt,        // lightning: 训练
    Chart,       // bars: 评估
    Upload,      // arrow up into tray: 发布
    ArrowLeft,   // back
    Copy,        // overlapping sheets: 复制
    Layers,      // stacked layers: 样本
    AiTrain,     // framed eye + sparkle: AI 图像识别训练
    Tune,        // three sliders: 设置（非齿轮）
    Brain,       // brain + magnifier: AI 标注与训练（细线）
    Clock,       // circle + hands: 录像回放
    VideoCam     // video camera: 实时预览
};
QPixmap glyph(Glyph g, const QColor &color, int size = 18);

// PTZ directional arrows: filled rounded triangles pointing in 8 directions
// (0 = up, clockwise). Not font glyphs, so they stay crisp and even-weight.
QPixmap ptzArrow(int direction /*0..7, 0=up clockwise*/, const QColor &color, int size = 20);
// PTZ stop: a rounded square.
QPixmap ptzStop(const QColor &color, int size = 20);
// PTZ zoom: a "+" / "−" centered inside a soft rounded disc.
QPixmap ptzZoom(bool zoomIn, const QColor &color, int size = 20);
// A single rounded chevron (right = ">", left = "<"), used by collapse handles.
QPixmap chevron(bool right, const QColor &color, int size = 16);

// The large hexagon hero logo for the login brand panel.
QPixmap brandHero(int size);

// Colorful top-bar action icons (fixed brand palette, not theme-tinted).
// Drawn from a 24-unit grid so they stay crisp at 18-24 px.
QPixmap aiTrainIcon(int size = 20);   // brain + magnifier + check: AI 训练
QPixmap settingsIcon(int size = 20);  // gear + wrench: 设置
QPixmap sunIcon(int size = 20);       // 白天
QPixmap moonIcon(int size = 20);      // 夜晚

// A small filled status dot (e.g. green "online" dot in the user pill).
QPixmap dot(const QColor &color, int size = 8);

} // namespace icons
} // namespace zp

#endif // ZP_ICONS_H
