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
            R"({"version":1,"songId":2151515528,"hasWords":true,"lines":[)"
            R"({"startMs":1000,"endMs":3000,"text":"Hello world","translation":"你好世界",)"
            R"("romanization":"he lo wo rld","words":[)"
            R"({"startMs":1000,"endMs":1800,"text":"Hello "},)"
            R"({"startMs":1800,"endMs":3000,"text":"world"}]},)"
            R"({"startMs":3500,"endMs":5000,"text":"我歌你可曾聆听","translation":"我歌你可曾聆听",)"
            R"("words":[{"startMs":3500,"endMs":5000,"text":"我歌你可曾聆听"}]}]})");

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
        QCOMPARE(doc.lines.size(), 2);
        QCOMPARE(doc.lines.first().startMs, 1000);
        QCOMPARE(doc.lines.first().endMs, 3000);
        QCOMPARE(doc.lines.first().text, QStringLiteral("Hello world"));
        QCOMPARE(doc.lines.first().translation, std::optional<QString>(QStringLiteral("你好世界")));
        QCOMPARE(doc.lines.first().romanization, std::optional<QString>(QStringLiteral("he lo wo rld")));
        QVERIFY(doc.lines.first().words.has_value());
        QCOMPARE(doc.lines.first().words->size(), 2);
        QCOMPARE(doc.lines.first().words->at(0).text, QStringLiteral("Hello "));
        QCOMPARE(doc.lines.first().words->at(1).endMs, 3000);
        QVERIFY(!doc.lines[1].translation.has_value());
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
    }
};

QTEST_GUILESS_MAIN(MprisProviderTest)
#include "tst_mprisprovider.moc"
