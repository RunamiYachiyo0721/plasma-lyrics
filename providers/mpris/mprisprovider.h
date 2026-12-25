#pragma once

#include "providers/provider.h"

#include <QHash>
#include <QStringList>
#include <QStringView>

namespace PlasmaLyrics {

class MprisProvider final : public Provider
{
public:
    QString id() const override;
    bool isConfigured() const override;
    bool isLiveSource() const override;
    void search(const TrackQuery &query, SearchCallback callback) override;
    void fetch(const QString &trackId, FetchCallback callback) override;

    static std::optional<LyricDocument> parseStructuredLyrics(QStringView json,
                                                              qint64 *songIdOut = nullptr);
    static std::optional<LyricDocument> parseAsText(QStringView asText);

private:
    QHash<QString, LyricDocument> m_pending;
    QStringList m_pendingOrder;
    quint64 m_nextContentId = 0;
};

} // namespace PlasmaLyrics
