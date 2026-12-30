#pragma once

#include "lyricmodel.h"

#include <optional>

namespace PlasmaLyrics {

void finalizeEndTimes(LyricLines &lines, qint64 maximumDisplayMs = 10000);
/// When lines[index] moves into the current place, in lyric time (offset not
/// applied), with the next line lead `leadMs` of DESIGN.md decision 81:
/// `leadMs` before its start, but not before the line ahead of its group ends
/// nor after its own start. The line ahead is the last one starting strictly
/// earlier, so every line of a group shares one entry.
qint64 lineEntryMs(const LyricLines &lines, qsizetype index, int leadMs);
/// The line in the current place at the offset-adjusted position: the last
/// non-background line entered by then (lineEntryMs()), or an active
/// background line only when no main line is singing, or -1 once ended.
int currentLineIndex(const LyricLines &lines, qint64 positionMs, int offsetMs = 0, int leadMs = 0);
/// The line coming up (DESIGN.md decision 80): the first non-background line
/// to enter after the offset-adjusted position (falling back to all lines only
/// when the document consists solely of background lines), or -1 when every
/// line has entered.
int nextLineIndex(const LyricLines &lines, qint64 positionMs, int offsetMs = 0, int leadMs = 0);
/// An earlier main (non-background) line still singing concurrently with (or
/// outliving) the latest entered main line during an overlapping duet, or -1.
int companionLineIndex(const LyricLines &lines, qint64 positionMs, int offsetMs = 0, int leadMs = 0);
/// The latest active background vocal line (`background == true`) that is not
/// already occupying the primary slot via currentLineIndex(), or -1.
int backgroundLineIndex(const LyricLines &lines, qint64 positionMs, int offsetMs = 0, int leadMs = 0);
/// The next position at which currentLineIndex(), nextLineIndex(),
/// companionLineIndex(), or backgroundLineIndex() can return something else,
/// or nullopt once the timeline has nothing left to switch to.
/// A superset of the real change points: waking on a boundary that leaves both
/// indices alone costs one no-op recomputation, missing one would freeze the
/// display.
std::optional<qint64> nextBoundaryMs(const LyricLines &lines, qint64 positionMs, int offsetMs = 0,
                                     int leadMs = 0);
/// True when the provider flagged the line (LyricLine::credit) or its text
/// has the shape of a production credit. See DESIGN.md 6.1 for the verified
/// formats and known false-positive shapes.
bool looksLikeCredit(const LyricLine &line);
LyricLines filterLeadingCredits(const LyricLines &lines, qint64 introLimitMs = 30000);

} // namespace PlasmaLyrics

