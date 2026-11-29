#ifndef ZP_DEVICE_TREE_VIEW_H
#define ZP_DEVICE_TREE_VIEW_H

#include <QWidget>
#include <QHash>
#include "platform/platform_api.h"

QT_BEGIN_NAMESPACE
class QLineEdit;
class QLabel;
class QStandardItemModel;
class QStandardItem;
class QPainter;
QT_END_NAMESPACE

namespace zp {

class PillSegment;

// Left panel: organization directory, lazily loaded from the platform.
// Groups expand/collapse on a single click (children requested on first
// expand); a single click on a channel selects it (channelClicked), and a
// double-click (or Enter) activates it for playback (channelActivated).
class DeviceTreeView : public QWidget {
    Q_OBJECT
public:
    explicit DeviceTreeView(QWidget *parent = nullptr);

    void setRootNodes(const QList<DeviceNode> &nodes);
    void addChildren(const QString &parentId, const QList<DeviceNode> &nodes);

signals:
    void channelActivated(const zp::ChannelRef &ch, const QString &name, bool ptzCapable);
    // 单击通道：只表示选中。预览模式忽略，回放模式用它选通道（不立即播放）。
    void channelClicked(const zp::ChannelRef &ch, const QString &name, bool ptzCapable);
    void childrenNeeded(const QString &parentId);
    // 目录维度变化（0 行政区划 / 1 业务分组），由内嵌药丸滑块发出。
    void currentGroupChanged(int index);

private:
    void appendNode(QStandardItem *parentItem, const DeviceNode &node);
    void onExpanded(const QModelIndex &index);
    void onClicked(const QModelIndex &index);
    void onActivated(const QModelIndex &index);
    void requestChildren(QStandardItem *item);
    void applyFilter(const QString &text);
    bool filterItem(QStandardItem *item, const QString &text);
    int channelCount(QStandardItem *item) const;
    void refreshHeaderCount();
    static int roleLoaded() { return Qt::UserRole + 8; }

    QLineEdit *m_filter = nullptr;
    PillSegment *m_groupPill = nullptr;   // 搜索框与树之间的二级维度滑块
    QStandardItem *m_rootItem = nullptr;  // 合成根节点，名称后附在线通道数

    // Branch-painting delegate (see .cpp): draws ▶ / ▼ for folders only.
    class BranchTreeView;
    BranchTreeView *m_view = nullptr;
    QStandardItemModel *m_model = nullptr;
    QHash<QString, QStandardItem *> m_parentMap;
};

} // namespace zp

#endif // ZP_DEVICE_TREE_VIEW_H
