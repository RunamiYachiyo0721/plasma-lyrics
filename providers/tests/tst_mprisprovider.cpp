#include "providers/mpris/mprisprovider.h"

#include <QTest>

using namespace PlasmaLyrics;

class MprisProviderTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void parsesYuntingStructuredWordByWordJson()
    {
        const QString payload = QStringLiteral(
            R"json({"version":1,"songId":2151515528,"hasWords":true,"lines":[)json"
            R"json({"startMs":1000,"endMs":3000,"text":"Hello world","translation":"你好世界",)json"
            R"json("romanization":"he lo wo rld","words":[)json"
            R"json({"startMs":1000,"endMs":1800,"text":"Hello "},)json"
            R"json({"startMs":1800,"endMs":3000,"text":"world"}]},)json"
            R"json({"startMs":1000,"endMs":2800,"text":"(ooh)","background":true,)json"
            R"json("words":[{"startMs":1000,"endMs":2800,"text":"(ooh)"}]},)json"
            R"json({"startMs":3500,"endMs":5000,"text":"我歌你可曾聆听","translation":"我歌你可曾聆听",)json"
            R"json("words":[{"startMs":3500,"endMs":5000,"text":"我歌你可曾聆听"}]}]})json");

        MprisProvider provider;
        QVERIFY(provider.isLiveSource());
        TrackQuery query;
        query.title = QStringLiteral("Test Song");
        query.artists = {QStringLiteral("Artist")};
        query.lengthMs = 180000;
        query.mprisService = QStringLiteral("org.mpris.MediaPlayer2.yunting");
        query.mprisStructuredLyrics = payload;

        ProviderSearchResult searchResult;
        provider.search(query, [&](ProviderSearchResult r) { searchResult = std::move(r); });
        QVERIFY(searchResult.error.isEmpty());
        QVERIFY(!searchResult.cacheableMiss);
        QCOMPARE(searchResult.candidates.size(), 1);
        QCOMPARE(searchResult.candidates.first().trackId, QStringLiteral("yunting:2151515528"));

        ProviderFetchResult fetchResult;
        provider.fetch(searchResult.candidates.first().contentId,
                       [&](ProviderFetchResult r) { fetchResult = std::move(r); });
        QVERIFY(fetchResult.document.has_value());
        const LyricDocument &doc = *fetchResult.document;
        QVERIFY(doc.hasWords);
        QCOMPARE(doc.lines.size(), 3);
        QVERIFY(!doc.lines[0].background);
        QCOMPARE(doc.lines[0].startMs, 1000);
        QCOMPARE(doc.lines[0].endMs, 3000);
        QCOMPARE(doc.lines[0].text, QStringLiteral("Hello world"));
        QCOMPARE(doc.lines[0].translation, std::optional<QString>(QStringLiteral("你好世界")));
        QCOMPARE(doc.lines[0].romanization, std::optional<QString>(QStringLiteral("he lo wo rld")));
        QVERIFY(doc.lines[0].words.has_value());
        QCOMPARE(doc.lines[0].words->size(), 2);
        QCOMPARE(doc.lines[0].words->at(0).text, QStringLiteral("Hello "));
        QCOMPARE(doc.lines[0].words->at(1).endMs, 3000);
        QVERIFY(doc.lines[1].background);
        QCOMPARE(doc.lines[1].text, QStringLiteral("(ooh)"));
        QVERIFY(!doc.lines[2].translation.has_value());
    }

    void fallsBackToEnhancedAndPlainAsText()
    {
        MprisProvider provider;
        TrackQuery enhancedQuery;
        enhancedQuery.title = QStringLiteral("Song");
        enhancedQuery.artists = {QStringLiteral("Singer")};
        enhancedQuery.mprisService = QStringLiteral("org.mpris.MediaPlayer2.other");
        enhancedQuery.mprisAsText = QStringLiteral(
            "[00:01.00]<00:01.00>Hel<00:01.50>lo<00:02.20>\n"
            "[00:01.00]你好\n");

        ProviderSearchResult searchResult;
        provider.search(enhancedQuery, [&](ProviderSearchResult r) { searchResult = std::move(r); });
        QCOMPARE(searchResult.candidates.size(), 1);
        QVERIFY(searchResult.candidates.first().trackId.startsWith(QStringLiteral("mpris:")));

        ProviderFetchResult fetchResult;
        provider.fetch(searchResult.candidates.first().contentId,
                       [&](ProviderFetchResult r) { fetchResult = std::move(r); });
        QVERIFY(fetchResult.document.has_value());
        QVERIFY(fetchResult.document->hasWords);
        QCOMPARE(fetchResult.document->lines.size(), 1);
        QCOMPARE(fetchResult.document->lines.first().text, QStringLiteral("Hello"));
        QCOMPARE(fetchResult.document->lines.first().translation,
                 std::optional<QString>(QStringLiteral("你好")));
        QVERIFY(fetchResult.document->lines.first().words.has_value());
        QCOMPARE(fetchResult.document->lines.first().words->size(), 2);
        QCOMPARE(fetchResult.document->lines.first().words->at(0).endMs, 1500);
        QCOMPARE(fetchResult.document->lines.first().words->at(1).endMs, 2200);

        TrackQuery plainQuery = enhancedQuery;
        plainQuery.mprisAsText = QStringLiteral("[00:02.00]Plain line\n[00:02.00]普通译文\n");
        provider.search(plainQuery, [&](ProviderSearchResult r) { searchResult = std::move(r); });
        QCOMPARE(searchResult.candidates.size(), 1);
        provider.fetch(searchResult.candidates.first().contentId,
                       [&](ProviderFetchResult r) { fetchResult = std::move(r); });
        QVERIFY(fetchResult.document.has_value());
        QVERIFY(!fetchResult.document->hasWords);
        QCOMPARE(fetchResult.document->lines.size(), 1);
        QCOMPARE(fetchResult.document->lines.first().translation,
                 std::optional<QString>(QStringLiteral("普通译文")));
    }

    void emptyMetadataReturnsUncacheableMiss()
    {
        MprisProvider provider;
        TrackQuery query;
        query.title = QStringLiteral("Empty");
        ProviderSearchResult result;
        provider.search(query, [&](ProviderSearchResult r) { result = std::move(r); });
        QVERIFY(result.candidates.isEmpty());
        QVERIFY(result.error.isEmpty());
        QVERIFY(!result.cacheableMiss);
        QVERIFY(!result.pending);
        QVERIFY(!result.emptyLyric);
    }

    void recognizesPendingPureMusicAndInstrumentalPlaceholder()
    {
        MprisProvider provider;
        TrackQuery pendingQuery;
        pendingQuery.title = QStringLiteral("Loading Song");
        pendingQuery.mprisStructuredLyrics = QStringLiteral(
            R"({"version":1,"songId":42,"status":"pending","lines":[]})");
        ProviderSearchResult pendingResult;
        provider.search(pendingQuery, [&](ProviderSearchResult r) { pendingResult = std::move(r); });
        QVERIFY(pendingResult.candidates.isEmpty());
        QVERIFY(pendingResult.pending);
        QVERIFY(!pendingResult.emptyLyric);

        TrackQuery pureQuery = pendingQuery;
        pureQuery.mprisStructuredLyrics = QStringLiteral(
            R"({"version":1,"songId":42,"status":"pure-music","pureMusic":true,"lines":[]})");
        ProviderSearchResult pureResult;
        provider.search(pureQuery, [&](ProviderSearchResult r) { pureResult = std::move(r); });
        QVERIFY(pureResult.candidates.isEmpty());
        QVERIFY(!pureResult.pending);
        QVERIFY(pureResult.emptyLyric);

        TrackQuery placeholderQuery;
        placeholderQuery.title = QStringLiteral("Fragmented World");
        placeholderQuery.mprisStructuredLyrics = QStringLiteral(
            R"({"version":1,"songId":1295981667,"hasWords":false,"lines":[{"startMs":5940000,"text":"纯音乐，请欣赏"}]})");
        ProviderSearchResult placeholderResult;
        provider.search(placeholderQuery, [&](ProviderSearchResult r) { placeholderResult = std::move(r); });
        QVERIFY(placeholderResult.candidates.isEmpty());
        QVERIFY(!placeholderResult.pending);
        QVERIFY(placeholderResult.emptyLyric);
    }
};

QTEST_GUILESS_MAIN(MprisProviderTest)
#include "tst_mprisprovider.moc"
