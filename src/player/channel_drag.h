#ifndef ZP_CHANNEL_DRAG_H
#define ZP_CHANNEL_DRAG_H

#include <QByteArray>
#include <QDataStream>
#include <QList>
#include <QString>
#include "platform/platform_api.h"

namespace zp {

// MIME type used to drag channels from the device tree onto a video pane.
inline constexpr const char *kChannelDragMime = "application/x-zp-channels";

// One channel carried in a drag: the reference plus the display name / PTZ
// capability the tree already knows, so the drop target needs no lookups.
struct DragChannel {
    ChannelRef ref;
    QString name;
    bool ptzCapable = false;
};

inline QByteArray encodeDragChannels(const QList<DragChannel> &list)
{
    QByteArray ba;
    QDataStream ds(&ba, QIODevice::WriteOnly);
    ds << quint32(list.size());
    for (const DragChannel &c : list) {
        ds << c.ref.resourceId << c.ref.deviceId << c.ref.channelId
           << c.ref.deviceCode << c.ref.channelCode
           << c.name << c.ptzCapable;
    }
    return ba;
}

inline QList<DragChannel> decodeDragChannels(const QByteArray &ba)
{
    QList<DragChannel> list;
    QDataStream ds(ba);
    quint32 n = 0;
    ds >> n;
    for (quint32 i = 0; i < n && ds.status() == QDataStream::Ok; ++i) {
        DragChannel c;
        ds >> c.ref.resourceId >> c.ref.deviceId >> c.ref.channelId
           >> c.ref.deviceCode >> c.ref.channelCode
           >> c.name >> c.ptzCapable;
        if (c.ref.isValid()) {
            list.append(c);
        }
    }
    return list;
}

} // namespace zp

#endif // ZP_CHANNEL_DRAG_H
