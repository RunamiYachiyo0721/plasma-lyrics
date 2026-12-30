#include "mprisprovider.h"

#include "core/lyric/lrcparser.h"
#include "core/lyric/timeline.h"
#include "providers/logging.h"

#include <QByteArrayView>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <algorithm>

namespace PlasmaLyrics {
namespace {

constexpr qsizetype maxPendingDocuments = 8;

bool isInstrumentalPlaceholder(const LyricLines &lines)
{
    return lines.size() == 1 && lines.first().text.contains(QStringLiteral("纯音乐"));
}

enum class StructuredStatus {
    None,
    Pending,
    PureMusic,
};

StructuredStatus parseStructuredStatus(QStringView json)
{
    const QString trimmed = json.trimmed().toString();
    if (trimmed.isEmpty()) {
        return StructuredStatus::None;
    }
    QJsonParseError parseError;
    const QJsonDocument parsed = QJsonDocument::fromJson(trimmed.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !parsed.isObject()) {
        return StructuredStatus::None;
    }
    const QJsonObject root = parsed.object();
    if (root.value(QStringLiteral("version")).toInt(0) != 1) {
        return StructuredStatus::None;
    }
    const QString status = root.value(QStringLiteral("status")).toString();
    if (root.value(QStringLiteral("pureMusic")).toBool()
        || status == QStringLiteral("pure-music")) {
        return StructuredStatus::PureMusic;
    }
    if (status == QStringLiteral("pending")) {
        return StructuredStatus::Pending;
    }
    return StructuredStatus::None;
}

qint64 fractionToMs(QStringView fraction)
{
    if (fraction.size() == 1) {
        return fraction.toInt() * 100;
    }
    if (fraction.size() == 2) {
        return fraction.toInt() * 10;
    }
    return fraction.left(3).toInt();
}

qint64 timestampToMs(QStringView minutes, QStringView seconds, QStringView fraction)
{
    return (minutes.toLongLong() * 60 + seconds.toLongLong()) * 1000
        + fractionToMs(fraction);
}

QString stableTrackId(const TrackQuery &query, qint64 songId)
{
    if (songId > 0) {
        return QStringLiteral("yunting:") + QString::number(songId);
    }
    constexpr QByteArrayView separator("\0", 1);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(query.mprisService.toUtf8());
    hash.addData(separator);
    hash.addData(query.title.toUtf8());
    hash.addData(separator);
    hash.addData(query.artists.join(QStringLiteral("\x1f")).toUtf8());
    hash.addData(separator);
    hash.addData(query.album.toUtf8());
    return QStringLiteral("mpris:") + QString::fromLatin1(hash.result().toHex().left(24));
}

// Parse Enhanced LRC (<mm:ss.xx>word<mm:ss.xx>...) lines while collapsing
// same-timestamp bilingual translations, matching LrcParser::parseBilingual.
std::optional<LyricDocument> parseEnhancedLrc(QStringView asText)
{
    static const QRegularExpression wordTagRe(
        QStringLiteral(R"(<(\d{1,3}):(\d{2})(?:[\.:](\d{1,3}))?>)"));
    static const QRegularExpression lineStampRe(
        QStringLiteral(R"(\[(\d{1,3}):(\d{2})(?:[\.:](\d{1,3}))?\])"));
    static const QRegularExpression offsetRe(
        QStringLiteral(R"(^\s*\[offset\s*:\s*([+-]?\d+)\]\s*$)"),
        QRegularExpression::CaseInsensitiveOption);

    const QString text = asText.toString();
    if (!wordTagRe.match(text).hasMatch()) {
        return std::nullopt;
    }

    int embeddedOffsetMs = 0;
    LyricLines rawLines;
    for (QString rawLine : text.split(QLatin1Char('\n'))) {
        if (rawLine.endsWith(QLatin1Char('\r'))) {
            rawLine.chop(1);
        }
        const auto offsetMatch = offsetRe.match(rawLine);
        if (offsetMatch.hasMatch()) {
            embeddedOffsetMs = offsetMatch.capturedView(1).toInt();
            continue;
        }
        QList<qint64> starts;
        auto stampIt = lineStampRe.globalMatch(rawLine);
        while (stampIt.hasNext()) {
            const auto match = stampIt.next();
            starts.append(timestampToMs(match.capturedView(1), match.capturedView(2),
                                        match.capturedView(3)));
        }
        if (starts.isEmpty()) {
            continue;
        }
        const QString body = QString(rawLine).remove(lineStampRe);
        auto wordIt = wordTagRe.globalMatch(body);
        if (!wordIt.hasNext()) {
            const QString plain = body.trimmed();
            if (plain.isEmpty()) {
                continue;
            }
            for (const qint64 start : starts) {
                rawLines.append({.startMs = start,
                                 .endMs = 0,
                                 .text = plain,
                                 .translation = std::nullopt,
                                 .romanization = std::nullopt,
                                 .words = std::nullopt,
                                 .credit = false});
            }
            continue;
        }

        struct RawWord {
            qint64 startMs = 0;
            QString text;
        };
        QList<RawWord> tokens;
        qint64 explicitEndMs = 0;
        bool haveTag = false;
        qint64 currentStart = 0;
        qsizetype textFrom = 0;
        while (wordIt.hasNext()) {
            const auto tag = wordIt.next();
            const qint64 stampMs = timestampToMs(tag.capturedView(1), tag.capturedView(2),
                                                 tag.capturedView(3));
            if (haveTag) {
                const QString piece = body.mid(textFrom, tag.capturedStart() - textFrom);
                if (!piece.isEmpty()) {
                    tokens.append({currentStart, piece});
                }
            }
            haveTag = true;
            currentStart = stampMs;
            textFrom = tag.capturedEnd();
        }
        if (haveTag) {
            const QString tail = body.mid(textFrom);
            if (!tail.isEmpty()) {
                tokens.append({currentStart, tail});
            } else {
                explicitEndMs = currentStart;
            }
        }
        if (tokens.isEmpty()) {
            continue;
        }

        QList<LyricWord> words;
        words.reserve(tokens.size());
        QString plain;
        for (qsizetype i = 0; i < tokens.size(); ++i) {
            qint64 endMs = 0;
            if (i + 1 < tokens.size()) {
                endMs = std::max(tokens[i].startMs, tokens[i + 1].startMs);
            } else if (explicitEndMs > tokens[i].startMs) {
                endMs = explicitEndMs;
            }
            plain += tokens[i].text;
            words.append(LyricWord{.startMs = tokens[i].startMs,
                                   .endMs = endMs,
                                   .text = tokens[i].text,
                                   .romanization = std::nullopt});
        }
        const QString trimmed = plain.trimmed();
        if (trimmed.isEmpty()) {
            continue;
        }
        const qint64 baseStart = starts.first();
        for (const qint64 start : starts) {
            const qint64 delta = start - baseStart;
            QList<LyricWord> shifted = words;
            for (auto &word : shifted) {
                word.startMs = std::max<qint64>(0, word.startMs + delta);
                if (word.endMs > 0) {
                    word.endMs = std::max(word.startMs, word.endMs + delta);
                }
            }
            rawLines.append({.startMs = start,
                             .endMs = explicitEndMs > baseStart
                                 ? std::max(start, explicitEndMs + delta) : 0,
                             .text = trimmed,
                             .translation = std::nullopt,
                             .romanization = std::nullopt,
                             .words = std::move(shifted),
                             .credit = false});
        }
    }

    if (rawLines.isEmpty()) {
        return std::nullopt;
    }

    std::stable_sort(rawLines.begin(), rawLines.end(), [](const LyricLine &a, const LyricLine &b) {
        return a.startMs < b.startMs;
    });
    if (embeddedOffsetMs != 0) {
        for (auto &line : rawLines) {
            line.startMs = std::max<qint64>(0, line.startMs + embeddedOffsetMs);
            if (line.endMs > 0) {
                line.endMs = std::max(line.startMs, line.endMs + embeddedOffsetMs);
            }
            if (line.words) {
                for (auto &word : *line.words) {
                    word.startMs = std::max<qint64>(0, word.startMs + embeddedOffsetMs);
                    if (word.endMs > 0) {
                        word.endMs = std::max(word.startMs, word.endMs + embeddedOffsetMs);
                    }
                }
            }
        }
    }

    LyricLines collapsed;
    collapsed.reserve(rawLines.size());
    qsizetype index = 0;
    while (index < rawLines.size()) {
        qsizetype runEnd = index + 1;
        while (runEnd < rawLines.size() && rawLines[runEnd].startMs == rawLines[index].startMs) {
            ++runEnd;
        }
        const qsizetype runLength = runEnd - index;
        if (runLength == 1) {
            collapsed.append(std::move(rawLines[index]));
        } else {
            const auto &first = rawLines[index];
            const auto &second = rawLines[index + 1];
            if (first.credit || second.credit || looksLikeCredit(first) || looksLikeCredit(second)) {
                for (qsizetype offset = 0; offset < runLength; ++offset) {
                    collapsed.append(std::move(rawLines[index + offset]));
                }
            } else {
                auto line = first;
                if (second.text.simplified().compare(first.text.simplified(), Qt::CaseInsensitive) != 0) {
                    line.translation = second.text;
                }
                collapsed.append(std::move(line));
            }
        }
        index = runEnd;
    }

    finalizeEndTimes(collapsed);
    bool hasWords = false;
    for (auto &line : collapsed) {
        if (!line.words || line.words->isEmpty()) {
            continue;
        }
        auto &words = *line.words;
        if (words.last().endMs <= words.last().startMs && line.endMs > words.last().startMs) {
            words.last().endMs = line.endMs;
        }
        const bool lineHasDuration = std::any_of(words.cbegin(), words.cend(), [](const LyricWord &w) {
            return w.endMs > w.startMs;
        });
        if (lineHasDuration) {
            hasWords = true;
        } else {
            line.words.reset();
        }
    }
    if (!hasWords) {
        return std::nullopt;
    }
    return LyricDocument{.lines = std::move(collapsed),
                         .offsetMs = 0,
                         .hasWords = true,
                         .metadata = {{QStringLiteral("source"), QStringLiteral("mpris")},
                                      {QStringLiteral("format"), QStringLiteral("elrc")}}};
}

} // namespace

QString MprisProvider::id() const
{
    return QStringLiteral("mpris");
}

bool MprisProvider::isConfigured() const
{
    return true;
}

bool MprisProvider::isLiveSource() const
{
    return true;
}

std::optional<LyricDocument> MprisProvider::parseStructuredLyrics(QStringView json,
                                                                  qint64 *songIdOut)
{
    if (songIdOut) {
        *songIdOut = 0;
    }
    const QString trimmed = json.trimmed().toString();
    if (trimmed.isEmpty()) {
        return std::nullopt;
    }
    QJsonParseError parseError;
    const QJsonDocument parsed = QJsonDocument::fromJson(trimmed.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !parsed.isObject()) {
        return std::nullopt;
    }
    const QJsonObject root = parsed.object();
    const int version = root.value(QStringLiteral("version")).toInt(0);
    if (version != 1) {
        return std::nullopt;
    }
    const QJsonArray rawLines = root.value(QStringLiteral("lines")).toArray();
    if (rawLines.isEmpty()) {
        return std::nullopt;
    }

    const qint64 songId = root.value(QStringLiteral("songId")).toInteger(0);
    if (songIdOut) {
        *songIdOut = songId;
    }

    LyricLines lines;
    lines.reserve(rawLines.size());
    bool hasWords = false;

    for (const QJsonValue &entry : rawLines) {
        if (!entry.isObject()) {
            continue;
        }
        const QJsonObject obj = entry.toObject();
        const QJsonValue startVal = obj.value(QStringLiteral("startMs"));
        const QString text = obj.value(QStringLiteral("text")).toString();
        if (!startVal.isDouble() || text.trimmed().isEmpty()) {
            continue;
        }
        const qint64 startMs = startVal.toInteger(-1);
        if (startMs < 0) {
            continue;
        }

        LyricLine line;
        line.startMs = startMs;
        line.endMs = std::max<qint64>(0, obj.value(QStringLiteral("endMs")).toInteger(0));
        line.text = text;
        line.credit = obj.value(QStringLiteral("credit")).toBool(false);
        line.background = obj.value(QStringLiteral("background")).toBool(false);

        const QString translation = obj.value(QStringLiteral("translation")).toString().trimmed();
        if (!translation.isEmpty()
            && translation.simplified().compare(text.trimmed().simplified(), Qt::CaseInsensitive) != 0) {
            line.translation = translation;
        }
        const QString romanization = obj.value(QStringLiteral("romanization")).toString();
        if (!romanization.trimmed().isEmpty()) {
            line.romanization = romanization;
        }

        const QJsonValue wordsVal = obj.value(QStringLiteral("words"));
        if (wordsVal.isArray()) {
            QList<LyricWord> words;
            bool lineHasDuration = false;
            qint64 lastWordEndMs = startMs;
            for (const QJsonValue &wv : wordsVal.toArray()) {
                if (!wv.isObject()) {
                    continue;
                }
                const QJsonObject wobj = wv.toObject();
                const QJsonValue ws = wobj.value(QStringLiteral("startMs"));
                const QString wtext = wobj.value(QStringLiteral("text")).toString();
                if (!ws.isDouble() || wtext.isEmpty()) {
                    continue;
                }
                const qint64 wStart = ws.toInteger(-1);
                if (wStart < 0) {
                    continue;
                }
                const qint64 wEnd = std::max(wStart, wobj.value(QStringLiteral("endMs")).toInteger(wStart));
                if (wEnd > wStart) {
                    lineHasDuration = true;
                }
                lastWordEndMs = std::max(lastWordEndMs, wEnd);
                LyricWord word{.startMs = wStart,
                               .endMs = wEnd,
                               .text = wtext,
                               .romanization = std::nullopt};
                const QString wRoma = wobj.value(QStringLiteral("romanization")).toString();
                if (!wRoma.trimmed().isEmpty()) {
                    word.romanization = wRoma;
                }
                words.append(std::move(word));
            }
            if (lineHasDuration && !words.isEmpty()) {
                hasWords = true;
                if (line.endMs <= line.startMs && lastWordEndMs > line.startMs) {
                    line.endMs = lastWordEndMs;
                }
                line.words = std::move(words);
            }
        }
        lines.append(std::move(line));
    }

    if (lines.isEmpty()) {
        return std::nullopt;
    }

    std::stable_sort(lines.begin(), lines.end(), [](const LyricLine &a, const LyricLine &b) {
        if (a.startMs != b.startMs) {
            return a.startMs < b.startMs;
        }
        return !a.background && b.background;
    });
    finalizeEndTimes(lines);

    QJsonObject metadata{{QStringLiteral("source"), QStringLiteral("mpris")},
                         {QStringLiteral("format"), QStringLiteral("yunting-v1")}};
    if (songId > 0) {
        metadata.insert(QStringLiteral("songId"), songId);
    }
    return LyricDocument{.lines = std::move(lines),
                         .offsetMs = 0,
                         .hasWords = hasWords,
                         .metadata = std::move(metadata)};
}

std::optional<LyricDocument> MprisProvider::parseAsText(QStringView asText)
{
    if (asText.trimmed().isEmpty()) {
        return std::nullopt;
    }
    if (auto enhanced = parseEnhancedLrc(asText)) {
        return enhanced;
    }
    auto document = LrcParser::parseBilingual(asText);
    if (document.lines.isEmpty()) {
        return std::nullopt;
    }
    document.metadata.insert(QStringLiteral("source"), QStringLiteral("mpris"));
    document.metadata.insert(QStringLiteral("format"), QStringLiteral("asText"));
    return document;
}

void MprisProvider::search(const TrackQuery &query, SearchCallback callback)
{
    qint64 songId = 0;
    auto document = parseStructuredLyrics(query.mprisStructuredLyrics, &songId);
    if (!document) {
        const StructuredStatus status = parseStructuredStatus(query.mprisStructuredLyrics);
        if (status == StructuredStatus::PureMusic) {
            callback({.candidates = {}, .error = {}, .transportFailed = false,
                      .cacheVersion = cacheVersion(), .cacheableMiss = false,
                      .pending = false, .emptyLyric = true});
            return;
        }
        if (status == StructuredStatus::Pending) {
            callback({.candidates = {}, .error = {}, .transportFailed = false,
                      .cacheVersion = cacheVersion(), .cacheableMiss = false,
                      .pending = true, .emptyLyric = false});
            return;
        }
        songId = 0;
        document = parseAsText(query.mprisAsText);
    }
    if (!document || document->lines.isEmpty()) {
        callback({.candidates = {}, .error = {}, .transportFailed = false,
                  .cacheVersion = cacheVersion(), .cacheableMiss = false,
                  .pending = false, .emptyLyric = false});
        return;
    }
    if (isInstrumentalPlaceholder(document->lines)) {
        callback({.candidates = {}, .error = {}, .transportFailed = false,
                  .cacheVersion = cacheVersion(), .cacheableMiss = false,
                  .pending = false, .emptyLyric = true});
        return;
    }

    if (!query.mprisService.isEmpty()) {
        document->metadata.insert(QStringLiteral("service"), query.mprisService);
    }
    const QString trackId = stableTrackId(query, songId);
    const QString contentId = QStringLiteral("mpris-live-%1").arg(++m_nextContentId);
    m_pending.insert(contentId, std::move(*document));
    m_pendingOrder.append(contentId);
    while (m_pendingOrder.size() > maxPendingDocuments) {
        m_pending.remove(m_pendingOrder.takeFirst());
    }

    qCDebug(lcMprisProvider).noquote()
        << QStringLiteral("matched mpris lyrics trackId=%1 service=%2")
               .arg(trackId, query.mprisService);

    Candidate candidate;
    candidate.trackId = trackId;
    candidate.contentId = contentId;
    candidate.title = query.title;
    candidate.artists = query.artists;
    candidate.album = query.album;
    candidate.lengthMs = query.lengthMs;
    callback({{std::move(candidate)}, {}, false, cacheVersion(), false});
}

void MprisProvider::fetch(const QString &contentId, FetchCallback callback)
{
    const auto it = m_pending.find(contentId);
    if (it == m_pending.end()) {
        callback({std::nullopt, QStringLiteral("MPRIS lyrics payload expired"), false});
        return;
    }
    LyricDocument document = std::move(it.value());
    m_pending.erase(it);
    m_pendingOrder.removeAll(contentId);
    callback({std::move(document), {}, false});
}

} // namespace PlasmaLyrics
