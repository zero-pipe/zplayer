#ifndef ZP_WEB_PLATFORM_API_H
#define ZP_WEB_PLATFORM_API_H

#include "platform/platform_api.h"

#include <QHash>
#include <QString>

namespace zp {

class PlatformHttpClient;

// Real IPlatformApi implementation talking to zero-web-server over HTTP/JSON.
// Endpoint mapping is documented in the class .cpp header comment.
class WebPlatformApi : public IPlatformApi {
    Q_OBJECT
public:
    explicit WebPlatformApi(QObject *parent = nullptr);

    void login(const QString &baseUrl, const QString &username,
               const QString &password) override;
    void logout() override;
    QString token() const override;

    void fetchChildren(const QString &parentId) override;

    void startPlay(const zp::ChannelRef &ch) override;
    void stopPlay(const zp::ChannelRef &ch) override;

    void ptzControl(const zp::ChannelRef &ch, const zp::PtzCommand &cmd) override;

    void queryPresets(const zp::ChannelRef &ch) override;
    void callPreset(const zp::ChannelRef &ch, int presetId) override;
    void addPreset(const zp::ChannelRef &ch, int presetId) override;
    void deletePreset(const zp::ChannelRef &ch, int presetId) override;

    void queryRecordings(const zp::ChannelRef &ch, qint64 startMs,
                         qint64 endMs) override;
    void startPlayback(const zp::ChannelRef &ch, qlonglong recordId,
                       qint64 startMs) override;
    void stopPlayback(const zp::ChannelRef &ch, qlonglong recordId) override;

private:
    static QList<DeviceNode> parseNodes(const QJsonValue &data);
    static QString ptzCommandName(PtzCommand::Type type);

    // 轮询 GET /live/state 直到就绪或超时；就绪后再按已有地址回调播放。
    void pollLiveStateUntilReady(const ChannelRef &ch, qint64 deadlineMs);

    PlatformHttpClient *m_http = nullptr;
    QString m_serverId;
    QString m_username;
    // resourceId -> 上次 live/start 的 sessionId（stop 时带回）。
    QHash<QString, QString> m_sessionIds;
};

} // namespace zp

#endif // ZP_WEB_PLATFORM_API_H
