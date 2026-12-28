#include <gtest/gtest.h>

#include <QSignalSpy>
#include <QSqlQuery>
#include <QTest>
#include <QVBoxLayout>
#include <QWidgetAction>

#include "library/basetrackcache.h"
#include "library/coverartcache.h"
#include "library/overviewcache.h"
#include "library/dao/trackschema.h"
#include "library/librarytablemodel.h"
#include "library/playlisttablemodel.h"
#include "mixer/playerinfo.h"
#include "test/librarytest.h"
#include "widget/wtracktableview.h"
#include "widget/wtracktableviewheader.h"

class HeaderReuseTest : public LibraryTest {
  protected:
    void SetUp() override {
        for (auto k : {ConfigKey("[Master]", "crossfader"), ConfigKey("[App]", "num_decks"),
                     ConfigKey("[Controls]", "touch_shift"),
                     ConfigKey("[Waveform]", "WaveformOverviewType"),
                     ConfigKey("[App]", "num_samplers"), ConfigKey("[App]", "num_preview_decks"),
                     ConfigKey("[App]", "gui_tick_50ms_period_s"),
                     ConfigKey("[Library]", "sort_column"), ConfigKey("[Library]", "sort_order")}) {
            m_cos.push_back(std::make_unique<ControlObject>(k));
        }
        OverviewCache::createInstance(config(), dbConnectionPooler());
        PlayerInfo::create();
        QStringList columns = {LIBRARYTABLE_ID, LIBRARYTABLE_PLAYED, LIBRARYTABLE_TIMESPLAYED,
                LIBRARYTABLE_LAST_PLAYED_AT, LIBRARYTABLE_ALBUMARTIST, LIBRARYTABLE_ALBUM,
                LIBRARYTABLE_ARTIST, LIBRARYTABLE_TITLE, LIBRARYTABLE_YEAR, LIBRARYTABLE_RATING,
                LIBRARYTABLE_GENRE, LIBRARYTABLE_COMPOSER, LIBRARYTABLE_GROUPING,
                LIBRARYTABLE_TRACKNUMBER, LIBRARYTABLE_KEY, LIBRARYTABLE_KEY_ID,
                LIBRARYTABLE_TUNING_FREQUENCY, LIBRARYTABLE_BPM, LIBRARYTABLE_BPM_LOCK,
                LIBRARYTABLE_BEATS_VERSION, LIBRARYTABLE_DURATION, LIBRARYTABLE_BITRATE,
                LIBRARYTABLE_REPLAYGAIN, LIBRARYTABLE_FILETYPE, LIBRARYTABLE_DATETIMEADDED,
                TRACKLOCATIONSTABLE_LOCATION, TRACKLOCATIONSTABLE_DIRECTORY,
                TRACKLOCATIONSTABLE_FSDELETED, LIBRARYTABLE_COMMENT, LIBRARYTABLE_MIXXXDELETED,
                LIBRARYTABLE_COLOR, LIBRARYTABLE_COVERART_SOURCE, LIBRARYTABLE_COVERART_TYPE,
                LIBRARYTABLE_COVERART_LOCATION, LIBRARYTABLE_COVERART_COLOR,
                LIBRARYTABLE_COVERART_DIGEST, LIBRARYTABLE_COVERART_HASH,
                LIBRARYTABLE_WAVESUMMARYHEX};
        QStringList q;
        for (const auto& c : columns) {
            q << mixxx::trackschema::tableForColumn(c) + '.' + c;
        }
        QSqlQuery query(internalCollection()->database());
        ASSERT_TRUE(query.exec("CREATE TEMPORARY VIEW IF NOT EXISTS library_cache_view AS SELECT " +
                q.join(",") +
                " FROM library INNER JOIN track_locations ON library.location = "
                "track_locations.id"));
        m_cache = QSharedPointer<BaseTrackCache>(new BaseTrackCache(internalCollection(),
                "library_cache_view", LIBRARYTABLE_ID, std::move(columns),
                {LIBRARYTABLE_ARTIST}, true));
        internalCollection()->connectTrackSource(m_cache);
        m_lib = std::make_unique<LibraryTableModel>(
                nullptr, trackCollectionManager(), "mixxx.db.model.library");
        m_pl = std::make_unique<PlaylistTableModel>(
                nullptr, trackCollectionManager(), "mixxx.db.model.playlist");
        auto& dao = internalCollection()->getPlaylistDAO();
        m_pl->selectPlaylist(dao.createPlaylist("p"));
        m_window = std::make_unique<QWidget>();
        m_view = new WTrackTableView(m_window.get(), config(), nullptr, 1.0);
        (new QVBoxLayout(m_window.get()))->addWidget(m_view);
        m_window->resize(800, 400);
        m_window->show();
    }
    void TearDown() override {
        m_window.reset();
        m_pl.reset();
        m_lib.reset();
        internalCollection()->disconnectTrackSource();
        PlayerInfo::destroy();
        OverviewCache::destroy();
    }
    QHeaderView* header() { return m_view->horizontalHeader(); }
    QString sortName() {
        return name(header()->sortIndicatorSection()) +
                (header()->sortIndicatorOrder() == Qt::AscendingOrder ? " asc" : " desc");
    }
    QString name(int li) {
        return m_view->model()->headerData(li, Qt::Horizontal, TrackModel::kHeaderNameRole).toString();
    }
    QString layout() {
        QStringList l;
        for (int v = 0; v < header()->count(); ++v) {
            int li = header()->logicalIndex(v);
            if (!header()->isSectionHidden(li)) {
                l << name(li);
            }
        }
        return l.join(",");
    }
    std::vector<std::unique_ptr<ControlObject>> m_cos;
    QSharedPointer<BaseTrackCache> m_cache;
    std::unique_ptr<LibraryTableModel> m_lib;
    std::unique_ptr<PlaylistTableModel> m_pl;
    std::unique_ptr<QWidget> m_window;
    WTrackTableView* m_view;
};

// Playlist opened for the first time, with and without a customised Tracks view before it
TEST_F(HeaderReuseTest, FirstOpenUsesDefaults) {
    m_view->loadTrackModel(m_pl.get());
    const QString wantSort = sortName(), wantLayout = layout();
    // forget it again
    m_view->loadTrackModel(m_lib.get());
    QSqlQuery q(internalCollection()->database());
    ASSERT_TRUE(q.exec("DELETE FROM settings WHERE name LIKE 'mixxx.db.model.%'"));
    delete m_view;
    m_view = new WTrackTableView(m_window.get(), config(), nullptr, 1.0);
    m_window->layout()->addWidget(m_view);
    m_view->show();

    m_view->loadTrackModel(m_lib.get());
    // user sorts by BPM descending, hides Title, moves Artist to the end
    int bpm = m_lib->fieldIndex("bpm");
    header()->setSortIndicator(bpm, Qt::DescendingOrder);
    header()->hideSection(m_lib->fieldIndex("title"));
    header()->moveSection(header()->visualIndex(m_lib->fieldIndex("artist")), header()->count() - 1);
    m_view->loadTrackModel(m_pl.get());
    EXPECT_EQ(sortName().toStdString(), wantSort.toStdString());
    EXPECT_EQ(layout().toStdString(), wantLayout.toStdString());
}

// No customisation at all: fresh profile, Tracks, then a playlist
TEST_F(HeaderReuseTest, FreshProfile) {
    m_view->loadTrackModel(m_pl.get());
    const QString wantSort = sortName(), wantLayout = layout();
    m_view->loadTrackModel(m_lib.get());
    QSqlQuery q(internalCollection()->database());
    ASSERT_TRUE(q.exec("DELETE FROM settings WHERE name LIKE 'mixxx.db.model.%'"));
    delete m_view;
    m_view = new WTrackTableView(m_window.get(), config(), nullptr, 1.0);
    m_window->layout()->addWidget(m_view);
    m_view->show();
    m_view->loadTrackModel(m_lib.get());
    m_view->loadTrackModel(m_pl.get());
    EXPECT_EQ(sortName().toStdString(), wantSort.toStdString());
    EXPECT_EQ(layout().toStdString(), wantLayout.toStdString());
}

// Every Tracks sort column, then first opening of a playlist
TEST_F(HeaderReuseTest, SortCarriedOver) {
    QSqlQuery q(internalCollection()->database());
    int bad = 0, n = 0;
    for (int c = 0; c < m_lib->columnCount(); ++c) {
        if (m_lib->sortColumnIdFromColumnIndex(c) == TrackModel::SortColumnId::Invalid) {
            continue;
        }
        m_view->loadTrackModel(m_lib.get());
        ASSERT_TRUE(q.exec("DELETE FROM settings WHERE name LIKE 'mixxx.db.model.playlist%'"));
        header()->setSortIndicator(c, Qt::DescendingOrder);
        const QString from = sortName();
        m_view->loadTrackModel(m_pl.get());
        ++n;
        if (sortName() != "position asc") {
            ++bad;
            printf("Tracks by %s -> new playlist by %s\n", qPrintable(from), qPrintable(sortName()));
        }
    }
    printf("%d of %d wrong\n", bad, n);
    EXPECT_EQ(bad, 0);
}

// Same for the stored sort of the view being left
TEST_F(HeaderReuseTest, OldModelSortOverwritten) {
    int bad = 0, n = 0;
    for (int c = 0; c < m_pl->columnCount(); ++c) {
        if (m_pl->sortColumnIdFromColumnIndex(c) == TrackModel::SortColumnId::Invalid) {
            continue;
        }
        m_view->loadTrackModel(m_pl.get());
        header()->setSortIndicator(c, Qt::DescendingOrder);
        const QString pl = sortName();
        m_view->loadTrackModel(m_lib.get());
        header()->setSortIndicator(m_lib->fieldIndex("artist"), Qt::AscendingOrder);
        const QString before = m_lib->getModelSetting("ColumnsSorting");
        m_view->loadTrackModel(m_pl.get());
        const QString after = m_lib->getModelSetting("ColumnsSorting");
        ++n;
        if (before != after || sortName() != pl) {
            ++bad;
            printf("playlist %s: Tracks sort '%s' -> '%s'; playlist now %s\n", qPrintable(pl),
                    qPrintable(before), qPrintable(after), qPrintable(sortName()));
        }
    }
    printf("%d of %d wrong\n", bad, n);
    EXPECT_EQ(bad, 0);
}

// Switching away must not re-sort the model that is being left
TEST_F(HeaderReuseTest, OldModelNotResorted) {
    m_view->loadTrackModel(m_pl.get());
    header()->setSortIndicator(m_pl->fieldIndex("bpm"), Qt::DescendingOrder);
    m_view->loadTrackModel(m_lib.get());
    header()->setSortIndicator(m_lib->fieldIndex("artist"), Qt::AscendingOrder);
    const QString before = m_lib->getModelSetting("ColumnsSorting");
    QSignalSpy libResets(m_lib.get(), &QAbstractItemModel::modelReset);
    QSignalSpy plResets(m_pl.get(), &QAbstractItemModel::modelReset);
    m_view->loadTrackModel(m_pl.get());
    printf("selects: left model %d, entered model %d; sort now %s\n",
            int(libResets.count()), int(plResets.count()), qPrintable(sortName()));
    EXPECT_EQ(m_lib->getModelSetting("ColumnsSorting").toStdString(), before.toStdString());
    EXPECT_EQ(libResets.count(), 0);
}

TEST_F(HeaderReuseTest, MenuActionsDontPileUp) {
    auto count = [&] { return m_view->findChildren<QWidgetAction*>().size(); };
    m_view->loadTrackModel(m_lib.get());
    m_view->loadTrackModel(m_pl.get());
    const auto first = count();
    for (int i = 0; i < 10; ++i) {
        m_view->loadTrackModel(m_lib.get());
        m_view->loadTrackModel(m_pl.get());
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    EXPECT_LE(count(), first);
}

// As at startup: skin style first, view created below it, then font, then model
TEST_F(HeaderReuseTest, HeaderHeight) {
    m_window.reset(new QWidget);
    m_window->setStyleSheet(
            "WTrackTableViewHeader::section { padding: 9px 2px; border: 1px solid red; }");
    m_view = new WTrackTableView(m_window.get(), config(), nullptr, 1.0);
    QFont f = m_view->font();
    f.setPixelSize(20);
    m_view->setTrackTableFont(f);
    (new QVBoxLayout(m_window.get()))->addWidget(m_view);
    m_window->show();
    m_view->loadTrackModel(m_lib.get());
    QCoreApplication::processEvents();
    const int atStart = header()->height();
    m_view->setTrackTableFont(f);
    QCoreApplication::processEvents();
    EXPECT_EQ(atStart, header()->height());
}
