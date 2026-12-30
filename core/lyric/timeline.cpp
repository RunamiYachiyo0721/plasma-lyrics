#include "timeline.h"

#include <QRegularExpression>
#include <algorithm>

namespace PlasmaLyrics {

namespace {

constexpr qint64 kMinDuetOverlapMs = 50;

bool hasMainLines(const LyricLines &lines)
{
    return std::any_of(lines.cbegin(), lines.cend(), [](const LyricLine &line) {
        return !line.background;
    });
}

qsizetype latestEnteredMainIndex(const LyricLines &lines, qint64 adjustedPosition, int leadMs)
{
    for (qsizetype index = lines.size(); index > 0; --index) {
        const qsizetype i = index - 1;
        if (lines[i].background) {
            continue;
        }
        if (lineEntryMs(lines, i, leadMs) <= adjustedPosition) {
            return i;
        }
    }
    return -1;
}

} // namespace

void finalizeEndTimes(LyricLines &lines, qint64 maximumDisplayMs)
{
    for (qsizetype index = 0; index < lines.size(); ++index) {
        if (lines[index].endMs > lines[index].startMs) {
            continue;
        }
        qint64 nextStart = lines[index].startMs + maximumDisplayMs;
        for (qsizetype next = index + 1; next < lines.size(); ++next) {
            if (lines[next].startMs > lines[index].startMs
                && (lines[index].background || !lines[next].background)) {
                nextStart = lines[next].startMs;
                break;
            }
        }
        lines[index].endMs = std::min(nextStart, lines[index].startMs + maximumDisplayMs);
    }
}

qint64 lineEntryMs(const LyricLines &lines, qsizetype index, int leadMs)
{
    // Background vocals enter strictly at their own start rather than leading
    // into a silence ahead of them.
    const qint64 startMs = lines[index].startMs;
    if (lines[index].background) {
        return startMs;
    }
    // DESIGN.md decision 81. Lines are in start order, so the line ahead is
    // the last non-background line before this line's start group. Taking the
    // later of its end and `startMs - lead` moves a line in as soon as the one
    // ahead is sung when the gap between them is shorter than the lead; capping
    // at the line's own start keeps an overlapping line, whose predecessor ends
    // after it starts, from being held back.
    const qint64 lead = std::max(leadMs, 0);
    qsizetype prev = index - 1;
    while (prev >= 0 && (lines[prev].startMs == startMs || lines[prev].background)) {
        --prev;
    }
    if (prev < 0) {
        return startMs - lead;
    }
    return std::min(startMs, std::max(lines[prev].endMs, startMs - lead));
}

int companionLineIndex(const LyricLines &lines, qint64 positionMs, int offsetMs, int leadMs)
{
    const qint64 adjustedPosition = positionMs - offsetMs;
    const qsizetype lastEntered = latestEnteredMainIndex(lines, adjustedPosition, leadMs);
    if (lastEntered <= 0) {
        return -1;
    }
    const qint64 anchorStartMs = lines[lastEntered].startMs;
    for (qsizetype index = lastEntered; index > 0; --index) {
        const auto &line = lines[index - 1];
        if (line.background) {
            continue;
        }
        if (line.startMs <= adjustedPosition && adjustedPosition < line.endMs
            && line.endMs > anchorStartMs + kMinDuetOverlapMs) {
            return static_cast<int>(index - 1);
        }
    }
    return -1;
}

int currentLineIndex(const LyricLines &lines, qint64 positionMs, int offsetMs, int leadMs)
{
    // Entries rise strictly from one main group to the next: the main line
    // ahead of a group ends after its own start, which no earlier entry is
    // later than. So the first entered main line found from the back is the
    // last line of the latest main group to enter.
    const qint64 adjustedPosition = positionMs - offsetMs;
    const qsizetype lastMain = latestEnteredMainIndex(lines, adjustedPosition, leadMs);
    if (lastMain >= 0 && adjustedPosition < lines[lastMain].endMs) {
        return static_cast<int>(lastMain);
    }
    // Only fall back to a solo background vocal when no main line is singing
    // (including a longer-lasting overlapping companion main line).
    if (companionLineIndex(lines, positionMs, offsetMs, leadMs) >= 0) {
        return -1;
    }
    for (qsizetype index = lines.size(); index > 0; --index) {
        const auto &line = lines[index - 1];
        if (line.background && line.startMs <= adjustedPosition && adjustedPosition < line.endMs) {
            return static_cast<int>(index - 1);
        }
    }
    return -1;
}

int backgroundLineIndex(const LyricLines &lines, qint64 positionMs, int offsetMs, int leadMs)
{
    const qint64 adjustedPosition = positionMs - offsetMs;
    const int current = currentLineIndex(lines, positionMs, offsetMs, leadMs);
    for (qsizetype index = lines.size(); index > 0; --index) {
        const auto &line = lines[index - 1];
        if (line.background && line.startMs <= adjustedPosition && adjustedPosition < line.endMs) {
            const int candidate = static_cast<int>(index - 1);
            return candidate == current ? -1 : candidate;
        }
    }
    return -1;
}

int nextLineIndex(const LyricLines &lines, qint64 positionMs, int offsetMs, int leadMs)
{
    // Lines are in start order (every parser stable-sorts them), the same
    // assumption currentLineIndex() makes. Skip background lines when main
    // lines exist so the next-line preview tracks the main vocal sequence.
    const qint64 adjustedPosition = positionMs - offsetMs;
    const bool skipBackground = hasMainLines(lines);
    for (qsizetype index = 0; index < lines.size(); ++index) {
        if (skipBackground && lines[index].background) {
            continue;
        }
        if (lineEntryMs(lines, index, leadMs) > adjustedPosition) {
            qsizetype lastInGroup = index;
            for (qsizetype next = index + 1; next < lines.size() && lines[next].startMs == lines[index].startMs;
                 ++next) {
                if (!skipBackground || !lines[next].background) {
                    lastInGroup = next;
                }
            }
            return static_cast<int>(lastInGroup);
        }
    }
    return -1;
}

std::optional<qint64> nextBoundaryMs(const LyricLines &lines, qint64 positionMs, int offsetMs,
                                     int leadMs)
{
    // Every index change happens on some line's entry or end, but ends are not
    // ordered -- an overlapping line can end after the next one begins -- so the
    // whole list is scanned rather than stopping at the first later start. With
    // no lead every entry is a start, and the candidates are starts and ends
    // alone (DESIGN.md decision 38); a lead adds each main line's entry (decision 81).
    const qint64 adjustedPosition = positionMs - offsetMs;
    std::optional<qint64> boundary;
    const auto consider = [&](qint64 candidate) {
        if (candidate > adjustedPosition && (!boundary || candidate < *boundary)) {
            boundary = candidate;
        }
    };
    for (qsizetype index = 0; index < lines.size(); ++index) {
        consider(lines[index].startMs);
        consider(lines[index].endMs);
        if (leadMs > 0 && !lines[index].background) {
            consider(lineEntryMs(lines, index, leadMs));
        }
    }
    if (!boundary) {
        return std::nullopt;
    }
    return *boundary + offsetMs;
}

bool looksLikeCredit(const LyricLine &line)
{
    // Credits reach us in two shapes. NetEase's structured entries are flagged
    // during parsing, which is authoritative. Plain timestamped lines such as
    // "[00:02.80]编曲/伴奏混音：闹闹丶" only have their shape to go on, and the
    // padding around the colon varies by endpoint -- /api/song/lyric renders the
    // same credit as "作词 : 爆音常安" -- so it is collapsed before matching.
    // See DESIGN.md 6.1 for the verified formats and the known gaps.
    static const QRegularExpression creditExpression(QStringLiteral(R"(^[^\s：:]{1,12}[：:]\s*.+$)"));
    static const QRegularExpression colonPadding(QStringLiteral(R"(\s*([：:])\s*)"));
    if (line.credit) {
        return true;
    }
    const QString collapsed = QString(line.text).replace(colonPadding, QStringLiteral("\\1"));
    return creditExpression.match(collapsed).hasMatch();
}

LyricLines filterLeadingCredits(const LyricLines &lines, qint64 introLimitMs)
{
    qsizetype firstLyric = 0;
    while (firstLyric < lines.size()) {
        const auto &line = lines[firstLyric];
        if (line.startMs > introLimitMs) {
            break;
        }
        if (!looksLikeCredit(line)) {
            break;
        }
        ++firstLyric;
    }
    return lines.sliced(firstLyric);
}

} // namespace PlasmaLyrics

