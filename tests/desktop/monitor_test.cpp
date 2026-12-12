#include "i18n.h"
#include "integration.h"
#include "ipc.h"
#include "service_client.h"
#include "service_host.h"
#include "transport_router.h"
#include "usb_transport.h"
#include "history_operation_fixture.h"
#include "archive_fixture.h"
#include "../../core/src/HistoryWire.h"
#include "../../core/src/HistorySample.h"
#include "../../core/src/HistoryExport.h"
#include "../../core/src/BleDisconnectLog.h"
#include "window.h"
#include "monitor_application.h"
#include "runtime_log.h"
#include <QAbstractItemView>
#include <QBuffer>
#include <QApplication>
#include <QButtonGroup>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>
#include <QProcess>
#include <QScopeGuard>
#include <QScreen>
#include <QScrollBar>
#include <QSignalSpy>
#include <QSqlDatabase>
#include <QSqlDriver>
#include <QSqlQuery>
#include <QDialog>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTextBlock>
#include <QUuid>
#include <QWheelEvent>
#include <algorithm>
#include <memory>

// Use SQLite's supported per-connection trace hook without depending on private
// Qt headers or adding performance counters to the product API.
struct sqlite3;
extern "C" int sqlite3_trace_v2(sqlite3 *, unsigned,
                               int (*)(unsigned, void *, void *, void *), void *);
extern "C" int sqlite3_set_authorizer(
    sqlite3 *, int (*)(void *, int, const char *, const char *, const char *, const char *), void *);
extern "C" void sqlite3_progress_handler(sqlite3 *, int, int (*)(void *), void *);

static HistoryFormat::Record archiveRecord(quint32 sequence){
  auto r=HistoryFormat::example();r.magic=HistoryFormat::header(0x7f,3);
  r.sequence=sequence;r.session=7;r.uptimeSeconds=sequence;
  r.epochSeconds=quint32(QDateTime::currentSecsSinceEpoch()-60);r.flags|=HistoryFormat::Clock;
  r.crc=HistoryFormat::crc32(&r,offsetof(HistoryFormat::Record,crc));return r;
}
#include <QSaveFile>
#include <windows.h>

class ScriptedBleChannel : public BleChannel {
public:
  quint64 generation=0;
  int attempts=0, closes=0, writes=0, scans=0;
  bool readyImmediately=true;
  void scan() override { ++scans; }
  void connectToDevice(const QString &,quint64 epoch) override {
    ++attempts;generation=epoch;
    if(readyImmediately) emit ready(epoch);
  }
  void close() override { ++closes; }
  void write(const QByteArray &) override { ++writes; }
  void feed(const QByteArray &bytes) { emit received(generation,bytes); }
};
class ReportTransport : public TelemetryTransport {
  bool running=false;
public:
  int attempts=0, discoveries=0, stops=0;
  using TelemetryTransport::TelemetryTransport;
  bool active() const override { return running; }
  bool connected() const override { return running; }
  bool scanning() const override { return false; }
  QString address() const override { return "02:00:00:00:00:01"; }
  QString phase() const override { return running ? "connected" : "stopped"; }
  QJsonObject diagnostics() const override {
    return {{"active",running},{"connected",running},{"discovery_attempts",discoveries},
      {"connection_attempts",attempts},{"connections",attempts},
      {"bluetooth_used",attempts>0 || discoveries>0},{"stops",stops}};
  }
  void scan() override { ++discoveries; }
  void start(const QString &,int) override { running=true;++attempts; }
  void resume(const QString &id,const QString &,int model) override {
    scan();start(id,model);
    QTimer::singleShot(0,this,[this]{stop();});
  }
  void stop() override { running=false;++stops;emit stateChanged(); }
};
class FlushFailureTransaction : public HistoryCsvTransaction {
  class Sink : public QIODevice {
  public:
    int writes=0;
    Sink() { open(WriteOnly); }
    qint64 readData(char *,qint64) override { return -1; }
    qint64 writeData(const char *,qint64) override { ++writes;return -1; }
  } sink;
  QSaveFile staged;
  QString *openedPath;
public:
  explicit FlushFailureTransaction(QString *path) : openedPath(path) {}
  bool open(const QString &path) override {
    *openedPath=path;staged.setFileName(path);staged.setDirectWriteFallback(false);
    return staged.open(QIODevice::WriteOnly);
  }
  QIODevice &device() override { return sink; }
  bool commit() override { return staged.commit(); }
  void cancel() override { staged.cancelWriting(); }
};

class FakeUsbChannel : public UsbChannel {
public:
  QByteArray writes;
  QString openedPort;
  int closes = 0;
  void open(const QString &port) override {
    openedPort = port;
    emit opened();
  }
  void close() override {
    closes++;
  }
  void write(const QByteArray &data) override {
    writes += data;
  }
  void feed(const QByteArray &data) {
    emit received(data);
  }
};
static QList<UsbPort> fakeUsbPorts() {
  return {{"R2500-000000000001", "COM987", "Synthetic Waveshare USB"}};
}
static QByteArray usbCycle(const QString &board = "waveshare-147", int frames = 10) {
  const QList<QJsonObject> rows = {
      {{"adapter", "UPSDEV"},
       {"version", "R"},
       {"fresh", true},
       {"gatt_connected", true},
       {"soc", 50},
       {"charge_w", 0},
       {"output_w", 150},
       {"runtime_s", 1800},
       {"source", "battery"},
       {"source_raw", 65535},
       {"ac_output", true},
       {"usb_output", false},
       {"dc_output", false},
       {"valid_frames", frames},
       {"invalid_frames", 0}},
      {{"station_name", "AP R2500 V2.0"}, {"station_address", "02:00:00:00:00:03"}},
      {{"telemetry_known", 895}, {"protocol", 3}, {"ups_source_known", true}},
      {{"graph_live_latest_s", 120}},
      {{"history_ready", true},
       {"history_records", 1},
       {"history_latest", 1},
       {"history_oldest", 1},
       {"history_export_version", 3}, {"history_nonce_bits", 128}, {"history_generation", 10},
       {"history_session", 7},
       {"history_clock", false}},
      {{"board", board}}};
  QByteArray data;
  for (const auto &o : rows)
    data += QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n';
  return data;
}
static QByteArray usbNonceCycle(const QJsonValue &capability=QJsonValue(QJsonValue::Undefined)) {
  QByteArray bytes;
  for(const auto &line:usbCycle().split('\n')){
    if(line.isEmpty())continue;
    auto row=QJsonDocument::fromJson(line).object();
    if(row.contains("history_ready")){
      row["history_export_version"]=3;row["history_generation"]=10;
      if(!capability.isUndefined())row["history_nonce_bits"]=capability;
    }
    bytes+=QJsonDocument(row).toJson(QJsonDocument::Compact)+'\n';
  }
  return bytes;
}

class FailingCsvDevice : public QIODevice {
public:
  int writes=0;
  FailingCsvDevice() { open(QIODevice::WriteOnly); }
  qint64 readData(char *,qint64) override { return -1; }
  qint64 writeData(const char *,qint64) override { ++writes;return -1; }
};
class PresentationTransport : public TelemetryTransport {
public:
  bool usbMode = false, remoteMode = true, connectedState = true;
  QString station = "02:00:00:00:00:01", board = "synthetic-board", status = "connected";
  QJsonObject fields;
  bool active() const override { return true; }
  bool connected() const override { return connectedState; }
  bool scanning() const override { return false; }
  bool remote() const override { return remoteMode; }
  bool usb() const override { return usbMode; }
  QString address() const override { return station; }
  QString endpoint() const override { return usbMode ? board : station; }
  QString phase() const override { return status; }
  QJsonObject diagnostics() const override {
    auto result = fields;
    result["name"] = "Synthetic presentation";
    result["profile"] = 3;
    result["phase"] = status;
    result["active"] = true;
    result["connected"] = connectedState;
    return result;
  }
  void scan() override {}
  void start(const QString &, int) override {}
  void resume(const QString &, const QString &, int) override {}
  void stop() override {}
};
class StyleChangeCounter : public QObject {
public:
  int changes = 0;
  bool eventFilter(QObject *object, QEvent *event) override {
    if (event->type() == QEvent::StyleChange)
      ++changes;
    return QObject::eventFilter(object, event);
  }
};
class PresentationHistoryWorker : public HistoryWorker {
public:
  void open(const QString &) override { emit opened(); }
};
class MonitorTests : public QObject {
  Q_OBJECT
  QTemporaryDir temp;
private slots:
  void usbUnknownValuesAndStationChangeRemainExplicit() {
    auto *io = new FakeUsbChannel;
    UsbTransport usb(nullptr, false, io, fakeUsbPorts);
    QSignalSpy snapshots(&usb, &TelemetryTransport::snapshot);
    usb.start(fakeUsbPorts().first().serial, 0);
    auto send = [&](const QJsonObject &row) {
      io->feed(QJsonDocument(row).toJson(QJsonDocument::Compact) + '\n');
    };
    for (const auto &line : usbCycle().split('\n')) {
      if (line.isEmpty()) continue;
      auto row = QJsonDocument::fromJson(line).object();
      if (row.contains("adapter")) {
        row.remove("ac_output"); row.remove("usb_output"); row.remove("dc_output");
        row["source"] = "unknown"; row["runtime_s"] = double(0x80000000u);
      }
      if (row.contains("telemetry_known")) row["ups_source_known"] = false;
      send(row);
    }
    QVERIFY(usb.connected());
    const auto unknown = qvariant_cast<ap_snapshot>(snapshots.last()[0]);
    QCOMPARE(unknown.source, 0u);
    QVERIFY(!(unknown.known & (AllpowersModels::AcOutput | AllpowersModels::UsbOutput |
        AllpowersModels::DcOutput | AllpowersModels::MainsSource | AllpowersModels::RuntimeMinutes)));
    QCOMPARE(unknown.soc, 50u); // unrelated known telemetry is retained
    io->feed(usbCycle());
    usb.requestHistory(); QVERIFY(usb.diagnostics()["usb_history_busy"].toBool());
    auto status = QJsonDocument::fromJson(usbCycle().split('\n').first()).object();
    send(status);
    send({{"station_address", "02:00:00:00:00:02"}, {"station_name", "Other fixture"}});
    QCOMPARE(usb.address(), QString("02:00:00:00:00:02"));
    QCOMPARE(usb.diagnostics()["usb_history_result"].toString(), QString("partial"));
    QVERIFY(!usb.diagnostics()["usb_history_busy"].toBool());
    const int bad = usb.diagnostics()["usb_bad_lines"].toInt();
    send(status); send({{"station_address", "not an address"}});
    QCOMPARE(usb.address(), QString("02:00:00:00:00:02"));
    QCOMPARE(usb.diagnostics()["usb_bad_lines"].toInt(), bad + 1);
    QJsonArray tooMany;
    for (int i=0; i<65; ++i) tooMany.append(QJsonObject{{"label", "x"}, {"value", "y"}});
    send({{"diagnostic", true}, {"rows", tooMany}});
    QCOMPARE(usb.diagnostics()["usb_bad_lines"].toInt(), bad + 2);
    send({{"board", "unsupported-board"}});
    QVERIFY(!usb.connected()); QVERIFY(!usb.diagnostics()["error"].toString().isEmpty());
  }
  void usbRejectsMalformedStatusAndRecovers_data() {
    QTest::addColumn<QString>("field");
    QTest::addColumn<QJsonValue>("value");
    QTest::newRow("product") << QString("adapter") << QJsonValue("foreign");
    QTest::newRow("version-type") << QString("version") << QJsonValue(1);
    QTest::newRow("fresh-type") << QString("fresh") << QJsonValue("true");
    QTest::newRow("charge-range") << QString("soc") << QJsonValue(101);
    QTest::newRow("fractional-watts") << QString("charge_w") << QJsonValue(1.5);
    QTest::newRow("negative-runtime") << QString("runtime_s") << QJsonValue(-1);
  }
  void usbRejectsMalformedStatusAndRecovers() {
    QFETCH(QString, field); QFETCH(QJsonValue, value);
    auto *io = new FakeUsbChannel;
    UsbTransport usb(nullptr, false, io, fakeUsbPorts);
    QSignalSpy snapshots(&usb, &TelemetryTransport::snapshot);
    usb.start(fakeUsbPorts().first().serial, 0);
    io->feed(usbCycle()); QVERIFY(usb.connected());
    auto bad = QJsonDocument::fromJson(usbCycle().split('\n').first()).object();
    bad[field] = value;
    const int before = snapshots.count();
    io->feed(QJsonDocument(bad).toJson(QJsonDocument::Compact) + '\n');
    QCOMPARE(snapshots.count(), before);
    QCOMPARE(usb.diagnostics()["usb_bad_lines"].toInt(), 1);
    io->feed(usbCycle("waveshare-147", 11));
    QCOMPARE(qvariant_cast<ap_snapshot>(snapshots.last()[0]).valid_frames, 11u);
    QVERIFY(usb.connected());
  }
  void usbFramingDeadlinesAndLateCallbacks() {
    auto *io = new FakeUsbChannel; qint64 now = 0;
    UsbTransport usb(nullptr, false, io, fakeUsbPorts, [&] { return now; });
    QSignalSpy snapshots(&usb, &TelemetryTransport::snapshot);
    usb.start(fakeUsbPorts().first().serial, 0);
    io->feed(QByteArray(65537, 'x'));
    io->feed(QByteArray(8193, 'x') + '\n');
    io->feed(QByteArray(8193, 'x'));
    io->feed("not json\n[]\n\n");
    QCOMPARE(usb.diagnostics()["usb_bad_lines"].toInt(), 5);
    const auto cycle = usbCycle();
    io->feed(cycle.left(20)); QVERIFY(!usb.connected());
    io->feed(cycle.mid(20)); QVERIFY(usb.connected());
    usb.requestHistory(); QVERIFY(usb.diagnostics()["usb_history_busy"].toBool());
    now = 180001; usb.refresh();
    QCOMPARE(usb.diagnostics()["usb_history_result"].toString(), QString("error"));
    QVERIFY(!usb.diagnostics()["usb_history_complete"].toBool());
    QVERIFY(!usb.diagnostics()["usb_history_error"].toString().isEmpty());
    usb.refresh(); QVERIFY(!usb.connected()); // stale status closes the port
    const int closed = io->closes;
    now += 2000; usb.refresh(); io->feed(usbCycle("waveshare-147", 12));
    QVERIFY(usb.connected()); QCOMPARE(io->closes, closed);
    usb.requestHistory(); emit io->failed("synthetic cable removal");
    QVERIFY(!usb.connected()); QCOMPARE(usb.diagnostics()["error"].toString(), QString("synthetic cable removal"));
    QCOMPARE(usb.diagnostics()["usb_history_result"].toString(), QString("error"));
    usb.stop(); const auto writes = io->writes; const int count = snapshots.count();
    emit io->opened(); emit io->failed("late failure"); io->feed(cycle); usb.refresh();
    QCOMPARE(io->writes, writes); QCOMPARE(snapshots.count(), count); QVERIFY(!usb.active());
  }
  void historyCacheDoesNotReloadEverySample() {
    QTemporaryDir dir;
    const auto path = dir.filePath("history.sqlite3");
    const auto previousConnections = QSqlDatabase::connectionNames();
    HistoryStore store(path);
    QVERIFY(store.valid());
    auto connections = QSqlDatabase::connectionNames();
    for (const auto &previous : previousConnections)
      connections.removeAll(previous);
    QCOMPARE(connections.size(), 1);
    auto database = QSqlDatabase::database(connections.first(), false);
    auto handle = database.driver()->handle();
    QCOMPARE(QByteArray(handle.typeName()), QByteArray("sqlite3*"));
    auto *sqlite = *static_cast<sqlite3 **>(handle.data());
    QVERIFY(sqlite);
    struct Trace { int fullReads = 0, metadataReads = 0; } trace;
    const auto callback = [](unsigned, void *context, void *, void *statement) -> int {
      auto &counts = *static_cast<Trace *>(context);
      const auto sql = QString::fromUtf8(static_cast<const char *>(statement));
      if (sql.startsWith("SELECT rowid,* FROM ") || sql.startsWith("SELECT * FROM "))
        ++counts.fullReads;
      if (sql.startsWith("SELECT MIN(rowid) FROM "))
        ++counts.metadataReads;
      return 0;
    };
    QCOMPARE(sqlite3_trace_v2(sqlite, 1u, callback, &trace), 0); // SQLITE_TRACE_STMT
    const auto detach = qScopeGuard([&] { sqlite3_trace_v2(sqlite, 0, nullptr, nullptr); });
    ap_snapshot sample{}; sample.known = 1; sample.soc = 40;
    QVERIFY(store.record("fixture", sample, 10000, 1));
    QCOMPARE(store.points("fixture", 9999).size(), 0);
    QCOMPARE(trace.fullReads, 2); // One raw load of each table, independent of the first window.
    QCOMPARE(store.points("fixture", 10000).size(), 1);
    QCOMPARE(trace.fullReads, 2);
    sample.soc = 41;
    QVERIFY(store.record("fixture", sample, 10001, 2));
    QCOMPARE(trace.metadataReads, 2);
    const auto points = store.points("fixture", 10001);
    QCOMPARE(points.size(), 2);
    QCOMPARE(points.last().data.soc, 41u);
    QCOMPARE(trace.fullReads, 2); // A committed sample updates rows without SELECT * decoding.
    HistoryStore external(path);
    sample.soc = 77;
    QVERIFY(external.record("fixture", sample, 10002, 3));
    QCOMPARE(store.points("fixture", 10002).last().data.soc, 77u);
    QCOMPARE(trace.fullReads, 4); // An external commit invalidates and reloads both raw tables.
    struct Authorize { bool denyMetadata = true, denyRawRead = false; int metadataFailures = 0; } auth;
    const auto authorize = [](void *context, int action, const char *, const char *second,
                              const char *, const char *) -> int {
      auto &state = *static_cast<Authorize *>(context);
      if (action == 31 && state.denyMetadata && second && qstricmp(second, "min") == 0) {
        ++state.metadataFailures;
        return 1; // SQLITE_DENY for the optional MIN(rowid) metadata, not the actual write.
      }
      if (action == 20 && state.denyRawRead && second && qstricmp(second, "ROWID") == 0)
        return 1; // Force the cache loader to use the legacy SELECT * fallback.
      return 0;
    };
    QCOMPARE(sqlite3_set_authorizer(sqlite, authorize, &auth), 0);
    const auto detachAuthorizer = qScopeGuard([&] { sqlite3_set_authorizer(sqlite, nullptr, nullptr); });
    sample.soc = 78;
    QVERIFY(store.record("fixture", sample, 10003, 4));
    QCOMPARE(auth.metadataFailures, 2);
    QCOMPARE(trace.fullReads, 4);
    auth.denyMetadata = false;
    auth.denyRawRead = true;
    const auto fallback = store.points("fixture", 10003);
    QCOMPARE(fallback.size(), 4);
    QCOMPARE(fallback.last().data.soc, 78u);
    QCOMPARE(trace.fullReads, 6); // Both fallback SELECT * reads must be visible to the assertion.
    auth.denyRawRead = false;
    QCOMPARE(store.points("fixture", 10003).size(), 4);
    QCOMPARE(trace.fullReads, 8); // Failed cache loading must not install a partial/empty cache.
  }
  void historyCacheMatchesSqlAfterRetentionAndClockChanges_data() {
    QTest::addColumn<int>("liveLimit");
    QTest::addColumn<int>("minuteLimit");
    QTest::newRow("empty") << 0 << 0;
    QTest::newRow("one-each") << 1 << 1;
    QTest::newRow("global-retention") << 3 << 2;
    QTest::newRow("live-only") << 2 << 0;
    QTest::newRow("minutes-only") << 0 << 2;
  }
  void historyCacheMatchesSqlAfterRetentionAndClockChanges() {
    QFETCH(int, liveLimit);
    QFETCH(int, minuteLimit);
    QTemporaryDir dir;
    const auto path = dir.filePath("history.sqlite3");
    HistoryStore cached(path, liveLimit, minuteLimit);
    // This connection never receives cached's incremental updates. Its
    // data_version changes force a fresh SQL read after every committed write.
    HistoryStore sqlReader(path, liveLimit, minuteLimit);
    QVERIFY(cached.valid() && sqlReader.valid());
    auto compare = [&](const QString &address, qint64 now) {
      const auto actual = cached.points(address, now);
      const auto expected = sqlReader.points(address, now);
      QByteArray actualCsv, expectedCsv;
      QBuffer actualBuffer(&actualCsv), expectedBuffer(&expectedCsv);
      QVERIFY(actualBuffer.open(QIODevice::WriteOnly));
      QVERIFY(expectedBuffer.open(QIODevice::WriteOnly));
      QVERIFY(writeHistoryCsv(actual, actualBuffer));
      QVERIFY(writeHistoryCsv(expected, expectedBuffer));
      QCOMPARE(actualCsv, expectedCsv);
      for (const auto &point : actual) {
        QCOMPARE(point.data.runtime_s, 0u); // Unpersisted telemetry must not leak through the cache.
        QCOMPARE(point.data.abi_version, 0u);
        QVERIFY(!point.bridgeFromPrevious);
      }
    };
    constexpr qint64 base = 1800010000;
    const QList<QPair<QString, qint64>> writes{
        {"a", 0}, {"a", 1}, {"b", 60}, {"a", 61}, {"b", 2}, {"a", 120},
        {"a", 120}, {"b", 121}, {"a", 172921}, {"b", 172922}, {"a", 3}, {"b", 4}};
    ap_snapshot sample{};
    sample.abi_version = 1; sample.runtime_s = 999; sample.fresh = 1; sample.known = 895;
    sample.soc = 40; sample.input_w = 100; sample.output_w = 80; sample.source = 2;
    sample.ac_output = 1; sample.usb_output = 1; sample.dc_output = 1;
    for (qsizetype i = 0; i < writes.size(); ++i) {
      const auto &[address, offset] = writes[i];
      const auto wall = base + offset;
      cached.newSession(); // Includes replacing an identical wall/bucket in another session.
      sample.soc = quint32(40 + i);
      QVERIFY(cached.record(address, sample, wall, i, "synthetic", 7));
      for (const auto &id : {QString("a"), QString("b")}) {
        compare(id, wall - 1); // Seed with a window which does not yet include the new point.
        compare(id, wall);
        compare(id, wall + 172801);
        compare(id, base + 200000); // Arbitrary forward/backward reads retain SQL semantics.
      }
    }
    // A different connection may write the same database. Never keep stale data
    // merely because this connection did not perform the write itself.
    sample.soc = 99;
    sqlReader.newSession();
    QVERIFY(sqlReader.record("a", sample, base + 6, 500));
    compare("a", base + 6);
    compare("b", base + 200000);
    if (liveLimit || minuteLimit) {
      const auto latest = cached.points("a", base + 6);
      QVERIFY(!latest.isEmpty());
      QCOMPARE(latest.last().data.soc, 99u);
    }
    cached.newSession();
    sample.soc = 76;
    QVERIFY(cached.record("b", sample, base + 7, 501));
    compare("a", base + 7);
    compare("b", base + 7);
  }
  void historyBufferedFlushUsesFullDurabilityAndOneCleanup() {
    QTemporaryDir dir;
    const auto previous = QSqlDatabase::connectionNames();
    HistoryStore store(dir.filePath("history.sqlite3"));
    QVERIFY(store.setBuffered(true));
    auto connections = QSqlDatabase::connectionNames();
    for (const auto &name : previous) connections.removeAll(name);
    QCOMPARE(connections.size(), 1);
    auto database = QSqlDatabase::database(connections.first(), false);
    QSqlQuery sync(database); QVERIFY(sync.exec("PRAGMA synchronous")); QVERIFY(sync.next());
    QCOMPARE(sync.value(0).toInt(), 2); // SQLITE_SYNC_FULL, not the immediate-mode NORMAL.
    sync.finish();
    auto handle = database.driver()->handle();
    QCOMPARE(QByteArray(handle.typeName()), QByteArray("sqlite3*"));
    auto *sqlite = *static_cast<sqlite3 **>(handle.data()); QVERIFY(sqlite);
    struct Trace { int begin = 0, commit = 0, cleanup = 0, writes = 0; } trace;
    const auto callback = [](unsigned, void *context, void *, void *statement) -> int {
      auto &counts = *static_cast<Trace *>(context);
      const auto sql = QString::fromUtf8(static_cast<const char *>(statement));
      if (sql.startsWith("BEGIN")) ++counts.begin;
      if (sql.startsWith("COMMIT")) ++counts.commit;
      if (sql.startsWith("DELETE FROM ")) ++counts.cleanup;
      if (sql.startsWith("INSERT OR REPLACE INTO ")) ++counts.writes;
      return 0;
    };
    QCOMPARE(sqlite3_trace_v2(sqlite, 1u, callback, &trace), 0);
    const auto detach = qScopeGuard([&] { sqlite3_trace_v2(sqlite, 0, nullptr, nullptr); });
    ap_snapshot sample{}; sample.soc = 42;
    for (int i = 0; i < 60; ++i)
      QVERIFY(store.stage("fixture", sample, 10000 + i, i));
    QCOMPARE(trace.begin, 0); QCOMPARE(trace.writes, 0); QCOMPARE(trace.cleanup, 0);
    QVERIFY(store.flush());
    QCOMPARE(trace.begin, 1); QCOMPARE(trace.commit, 1);
    QCOMPARE(trace.writes, 120); QCOMPARE(trace.cleanup, 2);
    QVERIFY(store.setBuffered(false));
    QVERIFY(sync.exec("PRAGMA synchronous")); QVERIFY(sync.next());
    QCOMPARE(sync.value(0).toInt(), 1); // Immediate consumers retain NORMAL.
  }
  void historyBufferedWorkerPublishesBeforeFlushAndRetries() {
    QTemporaryDir dir;
    const auto path = dir.filePath("history.sqlite3");
    HistoryWorker worker;
    worker.setBuffered(true); // Widget enables buffering before opening on its worker thread.
    worker.open(path);
    HistoryStore disk(path);
    QSignalSpy loaded(&worker, &HistoryWorker::loaded);
    QSignalSpy states(&worker, &HistoryWorker::bufferStateChanged);
    QSignalSpy errors(&worker, &HistoryWorker::problem);
    QSignalSpy finished(&worker, &HistoryWorker::sampleFinished);
    ap_snapshot sample{}; sample.fresh = 1; sample.soc = 40;
    worker.sampleUsb("fixture", sample, 10000, 1, "synthetic", 7);
    worker.newSession();
    sample.soc = 41;
    worker.sampleUsb("fixture", sample, 10001, 2, "synthetic", 8);
    QCOMPARE(finished.count(), 2);
    QCOMPARE(disk.stats()["live"].toInt(), 0);
    const auto ram = qvariant_cast<HistoryPoints>(loaded.last()[1]);
    QCOMPARE(ram.size(), 2);
    QCOMPARE(historyEpoch(ram.first()), 7u);
    QCOMPARE(historyEpoch(ram.last()), 8u);
    QVERIFY(ram.first().session != ram.last().session);
    QCOMPARE(states.last()[0].toInt(), 2);
    const auto csv = dir.filePath("before-flush.csv");
    worker.exportFile("fixture", 10001, csv);
    QFile exported(csv); QVERIFY(exported.open(QIODevice::ReadOnly));
    QVERIFY(exported.readAll().contains("10001,2,"));
    const auto connection = QUuid::createUuid().toString();
    {
      auto db = QSqlDatabase::addDatabase("QSQLITE", connection);
      db.setDatabaseName(path); QVERIFY(db.open());
      QSqlQuery query(db);
      QVERIFY(query.exec("CREATE TRIGGER reject_batch BEFORE INSERT ON minutes BEGIN "
                         "SELECT RAISE(ABORT, 'synthetic batch failure'); END"));
      QVERIFY(!worker.flush());
      QCOMPARE(disk.stats()["live"].toInt(), 0); // First table also rolled back.
      QCOMPARE(states.last()[0].toInt(), 2);
      QVERIFY(!states.last()[1].toString().isEmpty());
      QCOMPARE(errors.count(), 1);
      QVERIFY(!worker.flush()); QCOMPARE(errors.count(), 1); // Repeated failures do not spam logs.
      worker.load("fixture", 10001);
      QCOMPARE(qvariant_cast<HistoryPoints>(loaded.last()[1]).size(), 2);
      QVERIFY(query.exec("DROP TRIGGER reject_batch"));
      QVERIFY(worker.flush());
      QCOMPARE(states.last()[0].toInt(), 0);
      QVERIFY(states.last()[1].toString().isEmpty());
      QCOMPARE(disk.points("fixture", 10001).size(), 2);
      QVERIFY(worker.flush()); // Explicit shutdown flush is also safe when empty.
      db.close();
    }
    QSqlDatabase::removeDatabase(connection);
    // The periodic timer runs on Qt's monotonic event dispatcher. Shorten its
    // interval here without adding a clock/test-only hook to product code.
    auto *timer = worker.findChild<QTimer *>(); QVERIFY(timer);
    QCOMPARE(timer->interval(), 60000); QCOMPARE(timer->timerType(), Qt::PreciseTimer);
    worker.sample("fixture", sample, 10002, 3);
    timer->setInterval(1);
    QTRY_COMPARE(disk.points("fixture", 10002).size(), 3);
  }
  void historyBufferedBatchMatchesImmediateRetention_data() {
    historyCacheMatchesSqlAfterRetentionAndClockChanges_data();
    QTest::newRow("negative-offset") << -1 << -1;
  }
  void historyBufferedBatchMatchesImmediateRetention() {
    QFETCH(int, liveLimit); QFETCH(int, minuteLimit);
    QTemporaryDir dir;
    HistoryStore ram(dir.filePath("buffered.sqlite3"), liveLimit, minuteLimit);
    HistoryStore immediate(dir.filePath("immediate.sqlite3"), liveLimit, minuteLimit);
    QVERIFY(ram.setBuffered(true));
    const auto identity = [](const HistoryPoints &points) {
      QByteArray result;
      for (const auto &p : points)
        result += QString("%1/%2/%3/%4/%5/%6/%7;").arg(p.address).arg(p.wall).arg(p.tick)
                      .arg(p.stride).arg(p.data.soc).arg(historyBoard(p)).arg(historyEpoch(p)).toUtf8();
      return result;
    };
    constexpr qint64 base = 1800010000;
    const QList<QPair<QString, qint64>> writes{
        {"a", 0}, {"b", 60}, {"a", 0}, {"a", 61}, {"b", 2},
        {"a", 172921}, {"b", 172922}, {"a", 3}, {"b", 4}};
    ap_snapshot sample{}; sample.fresh = 1;
    for (qsizetype i = 0; i < writes.size(); ++i) {
      const auto &[address, offset] = writes[i]; sample.soc = quint32(40 + i);
      ram.newSession(); immediate.newSession();
      QVERIFY(ram.stage(address, sample, base + offset, i, "synthetic", 7));
      QVERIFY(immediate.record(address, sample, base + offset, i, "synthetic", 7));
      for (const auto &id : {QString("a"), QString("b")})
        for (const auto now : {base + offset, base + 200000, base + 10})
          QCOMPARE(identity(ram.points(id, now)), identity(immediate.points(id, now)));
    }
    // Rebase the pending batch over an external writer at commit time, without
    // overwriting rows for unrelated addresses or using a stale cached snapshot.
    HistoryStore external(dir.filePath("buffered.sqlite3"), liveLimit, minuteLimit);
    sample.soc = 99;
    QVERIFY(external.record("outside", sample, base + 5, 100));
    // Replay the buffered batch on the same external seed for a SQL oracle.
    HistoryStore expected(dir.filePath("external-oracle.sqlite3"), liveLimit, minuteLimit);
    QVERIFY(expected.record("outside", sample, base + 5, 100));
    for (qsizetype i = 0; i < writes.size(); ++i) {
      const auto &[address, offset] = writes[i]; sample.soc = quint32(40 + i);
      expected.newSession();
      QVERIFY(expected.record(address, sample, base + offset, i, "synthetic", 7));
    }
    QVERIFY(ram.flush()); QCOMPARE(ram.pendingCount(), 0);
    for (const auto &id : {QString("a"), QString("b"), QString("outside")})
      for (const auto now : {base + 4, base + 200000}) {
        QCOMPARE(identity(ram.points(id, now)), identity(expected.points(id, now)));
        QCOMPARE(identity(external.points(id, now)), identity(expected.points(id, now)));
      }
  }
  void historyBufferedCapacityRejectsExplicitlyWithoutDroppingAcceptedPoints() {
    QTemporaryDir dir;
    const auto path = dir.filePath("history.sqlite3");
    HistoryStore store(path);
    QVERIFY(store.setBuffered(true));
    ap_snapshot sample{}; sample.soc = 42;
    for (int i = 0; i < 3600; ++i)
      QVERIFY(store.stage("fixture", sample, 10000 + i, i));
    QCOMPARE(store.pendingCount(), 3600);
    QVERIFY(!store.stage("fixture", sample, 13600, 3600));
    QCOMPARE(store.pendingCount(), 3600);
    QCOMPARE(store.points("fixture", 13600).size(), 3600);
    QVERIFY(store.flush());
    QVERIFY(store.stage("fixture", sample, 13600, 3600));
    QVERIFY(store.flush());
    HistoryStore disk(path);
    const auto points = disk.points("fixture", 13600);
    QCOMPARE(points.size(), 3600);
    QCOMPARE(points.first().wall, 10001);
    QCOMPARE(points.last().wall, 13600);
  }
  void historyBufferedTransactionAndReadFailuresKeepAcceptedPoints() {
    QTemporaryDir dir;
    const auto path = dir.filePath("history.sqlite3");
    const auto previous = QSqlDatabase::connectionNames();
    HistoryStore store(path);
    auto connections = QSqlDatabase::connectionNames();
    for (const auto &name : previous) connections.removeAll(name);
    QCOMPARE(connections.size(), 1);
    auto database = QSqlDatabase::database(connections.first(), false);
    auto handle = database.driver()->handle();
    QCOMPARE(QByteArray(handle.typeName()), QByteArray("sqlite3*"));
    auto *sqlite = *static_cast<sqlite3 **>(handle.data()); QVERIFY(sqlite);
    struct Fault { QString transaction; bool sync = false, rawRead = false, count = false; } fault;
    const auto authorize = [](void *context, int action, const char *first, const char *second,
                              const char *, const char *) -> int {
      const auto &f = *static_cast<Fault *>(context);
      if (action == 22 && first && f.transaction == QLatin1String(first)) return 1;
      if (action == 19 && first && f.sync && qstricmp(first, "synchronous") == 0) return 1;
      if (action == 20 && second && f.rawRead && qstricmp(second, "ROWID") == 0) return 1;
      if (action == 31 && second && f.count && qstricmp(second, "count") == 0) return 1;
      return 0;
    };
    QCOMPARE(sqlite3_set_authorizer(sqlite, authorize, &fault), 0);
    const auto detach = qScopeGuard([&] { sqlite3_set_authorizer(sqlite, nullptr, nullptr); });
    ap_snapshot sample{}; sample.fresh = 1; sample.soc = 42;
    fault.sync = true;
    QVERIFY(!store.setBuffered(true));
    QVERIFY(!store.stage("fixture", sample, 10000, 1));
    fault.sync = false;
    QVERIFY(store.setBuffered(true));
    fault.rawRead = true;
    QVERIFY(!store.stage("fixture", sample, 10000, 1));
    QCOMPARE(store.pendingCount(), 0);
    fault.rawRead = false; fault.count = true;
    QVERIFY(!store.stage("fixture", sample, 10000, 1));
    fault.count = false;
    QVERIFY(store.stage("fixture", sample, 10000, 1));
    HistoryStore disk(path);
    for (const auto &transaction : {QString("BEGIN"), QString("COMMIT")}) {
      fault.transaction = transaction;
      QVERIFY(!store.flush());
      QCOMPARE(store.pendingCount(), 1);
      QCOMPARE(store.points("fixture", 10000).size(), 1);
      QCOMPARE(disk.stats()["live"].toInt(), 0);
      fault.transaction.clear();
    }
    fault.rawRead = true;
    QVERIFY(!store.flush());
    QCOMPARE(store.pendingCount(), 1);
    QCOMPARE(store.points("fixture", 10000).size(), 1); // Last accepted RAM view survives rebase failure.
    fault.rawRead = false;
    QVERIFY(store.flush());
    QCOMPARE(store.pendingCount(), 0);
    QCOMPARE(disk.points("fixture", 10000).size(), 1);
  }
  void historyBufferedPartialReadDoesNotInstallTruncatedModel() {
    QTemporaryDir dir;
    const auto previous = QSqlDatabase::connectionNames();
    HistoryStore store(dir.filePath("history.sqlite3"));
    ap_snapshot sample{}; sample.soc = 42;
    for (int i = 0; i < 100; ++i) QVERIFY(store.record("fixture", sample, 10000 + i, i));
    QVERIFY(store.setBuffered(true));
    auto connections = QSqlDatabase::connectionNames();
    for (const auto &name : previous) connections.removeAll(name);
    QCOMPARE(connections.size(), 1);
    auto database = QSqlDatabase::database(connections.first(), false);
    auto handle = database.driver()->handle();
    auto *sqlite = *static_cast<sqlite3 **>(handle.data()); QVERIFY(sqlite);
    struct Interrupt { sqlite3 *database; int steps = 0, interruptions = 0; } interrupt{sqlite};
    const auto trace = [](unsigned, void *context, void *, void *statement) -> int {
      auto *state = static_cast<Interrupt *>(context);
      if (QString::fromUtf8(static_cast<const char *>(statement)).startsWith("SELECT rowid,* FROM live"))
        sqlite3_progress_handler(state->database, 1, [](void *context) -> int {
          auto &state = *static_cast<Interrupt *>(context);
          if (++state.steps == 70) { ++state.interruptions; return 1; }
          return 0;
        }, state);
      return 0;
    };
    QCOMPARE(sqlite3_trace_v2(sqlite, 1u, trace, &interrupt), 0);
    const auto detach = qScopeGuard([&] {
      sqlite3_progress_handler(sqlite, 0, nullptr, nullptr);
      sqlite3_trace_v2(sqlite, 0, nullptr, nullptr);
    });
    QVERIFY(!store.stage("fixture", sample, 10100, 100));
    QCOMPARE(interrupt.interruptions, 1);
    QCOMPARE(store.pendingCount(), 0);
    sqlite3_progress_handler(sqlite, 0, nullptr, nullptr);
    sqlite3_trace_v2(sqlite, 0, nullptr, nullptr);
    QVERIFY(store.stage("fixture", sample, 10100, 100));
    QCOMPARE(store.points("fixture", 10100).size(), 101);
    QVERIFY(store.flush());
  }
  void historyBufferedFlushPreservesUnrelatedExternalWriter() {
    QTemporaryDir dir;
    const auto path = dir.filePath("history.sqlite3");
    HistoryStore store(path, 20, 20);
    QVERIFY(store.setBuffered(true));
    ap_snapshot sample{}; sample.soc = 42;
    QVERIFY(store.stage("fixture", sample, 10000, 1));
    HistoryStore external(path, 20, 20);
    sample.soc = 87;
    QVERIFY(external.record("outside", sample, 11000, 2));
    // Do not read through store before flushing: the transaction itself must
    // rebase, even when its last RAM snapshot predates the external commit.
    QVERIFY(store.flush());
    const auto outside = external.points("outside", 11000);
    QCOMPARE(outside.size(), 1); QCOMPARE(outside.first().data.soc, 87u);
    QCOMPARE(external.points("fixture", 11000).size(), 1);
  }
  void historyBufferedWorkerCapacityFailureRetriesWithoutDroppingAcceptedBatch() {
    QTemporaryDir dir;
    const auto path = dir.filePath("history.sqlite3");
    HistoryWorker worker; worker.setBuffered(true); worker.open(path);
    QSignalSpy errors(&worker, &HistoryWorker::problem);
    QSignalSpy state(&worker, &HistoryWorker::bufferStateChanged);
    QSignalSpy finished(&worker, &HistoryWorker::sampleFinished);
    ap_snapshot sample{}; sample.soc = 42;
    // Alternating keys retain a tiny plotted view while filling the admission
    // buffer; repeated arrival-order replacements still all require persistence.
    for (int i = 0; i < 3600; ++i) worker.sample(i % 2 ? "a" : "b", sample, 10000, i);
    QCOMPARE(state.last()[0].toInt(), 3600);
    worker.sample("a", sample, 10001, 3600); // Full healthy buffer flushes before accepting the next point.
    QCOMPARE(state.last()[0].toInt(), 1);
    for (int i = 0; i < 3599; ++i) worker.sample(i % 2 ? "a" : "b", sample, 10001, 3601 + i);
    QCOMPARE(state.last()[0].toInt(), 3600);
    const auto connection = QUuid::createUuid().toString();
    {
      auto db = QSqlDatabase::addDatabase("QSQLITE", connection);
      db.setDatabaseName(path); QVERIFY(db.open()); QSqlQuery query(db);
      QVERIFY(query.exec("CREATE TRIGGER reject_full_batch BEFORE INSERT ON minutes BEGIN "
                         "SELECT RAISE(ABORT, 'synthetic full-buffer failure'); END"));
      worker.sample("a", sample, 10002, 7200);
      QCOMPARE(finished.count(), 7201); QCOMPARE(state.last()[0].toInt(), 3600);
      QCOMPARE(errors.count(), 1); QVERIFY(!state.last()[1].toString().isEmpty());
      QVERIFY(query.exec("SELECT COUNT(*) FROM live")); QVERIFY(query.next());
      QCOMPARE(query.value(0).toInt(), 2); query.finish();
      QVERIFY(query.exec("DROP TRIGGER reject_full_batch"));
      QVERIFY(worker.flush()); QCOMPARE(state.last()[0].toInt(), 0);
      QVERIFY(query.exec("SELECT COUNT(*) FROM live")); QVERIFY(query.next());
      QCOMPARE(query.value(0).toInt(), 4); query.finish();
      worker.sample("a", sample, 10002, 7200); // Rejected sample was not silently acknowledged as stored.
      QCOMPARE(state.last()[0].toInt(), 1);
      QVERIFY(worker.flush());
      QVERIFY(query.exec("SELECT COUNT(*) FROM live")); QVERIFY(query.next());
      QCOMPARE(query.value(0).toInt(), 5); query.finish();
      db.close();
    }
    QSqlDatabase::removeDatabase(connection);
  }
  void historyTransactionsRollbackAndRecover() {
    QTemporaryDir dir;
    const auto path = dir.filePath("history.sqlite3");
    auto sql = [&](const QString &statement) {
      const auto connection = QUuid::createUuid().toString();
      bool ok = false;
      {
        auto db = QSqlDatabase::addDatabase("QSQLITE", connection);
        db.setDatabaseName(path);
        if (db.open()) { QSqlQuery query(db); ok = query.exec(statement); }
        db.close();
      }
      QSqlDatabase::removeDatabase(connection);
      return ok;
    };
    HistoryStore store(path);
    QVERIFY(store.valid());
    ap_snapshot sample{}; sample.abi_version = 1; sample.soc = 42;
    // A failure of the second write must roll back the first table as well.
    QVERIFY(sql("CREATE TRIGGER reject_minutes BEFORE INSERT ON minutes BEGIN "
                "SELECT RAISE(ABORT, 'synthetic write failure'); END"));
    QVERIFY(!store.record("fixture", sample, 10000, 1));
    QCOMPARE(store.stats()["live"].toInt(), 0);
    QVERIFY(sql("DROP TRIGGER reject_minutes"));
    QVERIFY(store.record("fixture", sample, 10000, 1));
    QCOMPARE(store.points("fixture", 10000).size(), 1);

    HistoryPoint point;
    point.address = "usb-board:synthetic"; point.session = "usb-1";
    point.wall = 1800009960; point.tick = 60; point.stride = 60; point.data = sample;
    auto invalid = point; invalid.wall = 1800010000; invalid.tick = 120; invalid.data.soc = 101;
    QVERIFY(!store.importPoints({point, invalid}, 1800010000));
    QVERIFY(store.points(point.address, 1800010000).isEmpty());
    QVERIFY(sql("CREATE TRIGGER reject_archive BEFORE INSERT ON usb_minutes BEGIN "
                "SELECT RAISE(ABORT, 'synthetic archive failure'); END"));
    QVERIFY(!store.importPoints({point}, 1800010000));
    QVERIFY(sql("DROP TRIGGER reject_archive"));
    QVERIFY(store.importPoints({point}, 1800010000));
    QCOMPARE(store.points(point.address, 1800010000).size(), 1);
    QCOMPARE(store.points("fixture", 10000).size(), 1);
  }
  void settingsSavePreservesPreviousFileOnFailure() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("settings.json");
    const QJsonObject previous{{"page", "history"}, {"custom", 42}};
    const QJsonObject replacement{{"page", "overview"}, {"custom", 43}};
    HistoryWorker worker;
    QSignalSpy problems(&worker, &HistoryWorker::problem);
    worker.saveSettings(path, previous);
    QCOMPARE(problems.count(), 0);
    QFile reader(path);
    QVERIFY(reader.open(QIODevice::ReadOnly));
    const auto original = reader.readAll();
    QCOMPARE(QJsonDocument::fromJson(original).object(), previous);
#ifdef Q_OS_WIN
    // QFile's Windows read handle disallows atomic replacement while open.
    worker.saveSettings(path, replacement);
    QCOMPARE(problems.count(), 1);
    const auto prefix = QCoreApplication::translate("Allpowers", "Could not save settings") + ": ";
    const auto error = problems.last().first().toString();
    QVERIFY(error.startsWith(prefix));
    QVERIFY(error.size() > prefix.size());
    QVERIFY(reader.seek(0));
    QCOMPARE(reader.readAll(), original);
#endif
    reader.close();
    problems.clear();
    worker.saveSettings(path, replacement);
    QCOMPARE(problems.count(), 0);
    QVERIFY(reader.open(QIODevice::ReadOnly));
    QCOMPARE(QJsonDocument::fromJson(reader.readAll()).object(), replacement);
  }
  void historyWorkerReportsFailuresAndRotatesLogs() {
    QTemporaryDir dir;
    HistoryWorker unopened;
    QSignalSpy problems(&unopened, &HistoryWorker::problem);
    QSignalSpy exported(&unopened, &HistoryWorker::exported);
    QSignalSpy finished(&unopened, &HistoryWorker::sampleFinished);
    unopened.log("ignored before open");
    unopened.newSession();
    unopened.sample("fixture", {}, 1, 1);
    QCOMPARE(finished.count(), 1);
    unopened.importPoints({}, 1); QCOMPARE(problems.count(), 1);
    unopened.exportFile("fixture", 1, dir.filePath("missing.csv"));
    QCOMPARE(exported.count(), 1); QVERIFY(!exported.last()[1].toBool());
    unopened.exportPoints({}, dir.filePath("empty.csv"));
    QCOMPARE(exported.count(), 2); QVERIFY(exported.last()[1].toBool());
    unopened.saveSettings(dir.path(), {}); QCOMPARE(problems.count(), 2);
    {
      HistoryWorker broken;
      QSignalSpy errors(&broken, &HistoryWorker::problem);
      broken.open(dir.path()); // A directory cannot be a SQLite database.
      QCOMPARE(errors.count(), 1);
    }
    {
      QFile corrupt(dir.filePath("corrupt.sqlite3"));
      QVERIFY(corrupt.open(QIODevice::WriteOnly)); corrupt.write(QByteArray(512, 'x')); corrupt.close();
      HistoryStore broken(corrupt.fileName()); QVERIFY(!broken.valid());
    }
    HistoryWorker worker;
    worker.open(dir.filePath("history.sqlite3"));
    QSignalSpy errors(&worker, &HistoryWorker::problem);
    ap_snapshot sample{}; sample.abi_version = 1;
    worker.sample("fixture", sample, 1000, 1);
    worker.sample("fixture", sample, 1000, 1);
    QCOMPARE(errors.count(), 1); // duplicate write reports failure and still completes
    worker.newSession(); worker.sample("fixture", sample, 1000, 1);
    QCOMPARE(errors.count(), 1);
    QFile log(dir.filePath("monitor.log")), old(dir.filePath("monitor.log.1"));
    QVERIFY(log.open(QIODevice::WriteOnly)); log.write(QByteArray(1024*1024+1, 'a')); log.close();
    QVERIFY(old.open(QIODevice::WriteOnly)); old.write("previous log"); old.close();
    worker.log("rotation marker");
    QCOMPARE(QFileInfo(old).size(), qint64(1024*1024+1));
    QFile older(dir.filePath("monitor.log.2")); QVERIFY(older.open(QIODevice::ReadOnly));
    QCOMPARE(older.readAll(), QByteArray("previous log"));
    QVERIFY(log.open(QIODevice::ReadOnly)); QVERIFY(log.readAll().contains("rotation marker"));
  }
  void usbDiagnosticsUpdateWithoutDuplicateRowsAndOfflineIntegrationIsDisabled() {
    auto *io = new FakeUsbChannel;
    auto *usb = new UsbTransport(nullptr, false, io, fakeUsbPorts);
    MonitorWindow window(true, nullptr, usb);
    window.show();
    usb->start(fakeUsbPorts().first().serial, 0);
    io->feed(usbCycle());
    auto *pages = window.findChild<QStackedWidget *>(); QVERIFY(pages);
    pages->setCurrentIndex(2);
    window.findChild<QTabWidget *>("diagnosticTabs")->setCurrentIndex(1);
    auto *table = window.findChild<QTableWidget *>("diagnosticState"); QVERIFY(table);
    auto send = [&](QString value) {
      io->feed(QJsonDocument(QJsonObject{{"diagnostic", true}, {"rows", QJsonArray{
        QJsonObject{{"label", "test counter"}, {"value", value}}}}}).toJson(QJsonDocument::Compact) + '\n');
      io->feed(usbCycle());
    };
    auto cell = [&]() -> QTableWidgetItem * {
      for (int row=0; row<table->rowCount(); ++row) {
        auto *item = table->item(row, 1);
        if (item && item->data(Qt::UserRole) == "usb_detail:test counter") return item;
      }
      return nullptr;
    };
    send("first"); QTRY_VERIFY(cell()); QTRY_COMPARE(cell()->text(), QString("first"));
    const int rows = table->rowCount();
    send("second"); QTRY_COMPARE(cell()->text(), QString("second"));
    QCOMPARE(table->rowCount(), rows); QCOMPARE(cell()->toolTip(), QString("second"));
    auto *button = window.findChild<QPushButton *>("integrationManagement"); QVERIFY(button);
    button->click();
    auto *dialog = window.findChild<QDialog *>(); QVERIFY(dialog); QVERIFY(dialog->isVisible());
    const auto actions = dialog->findChildren<QPushButton *>(); QCOMPARE(actions.size(), 4);
    for (auto *action : actions) QVERIFY(!action->isEnabled());
    dialog->close();
  }
  void chartInteractionPreservesLiveViewAndShowsDetails() {
    HistoryChart chart;
    chart.resize(800, 360);
    const qint64 now = 1700000000;
    HistoryPoints points;
    for (int i = 0; i < 3; ++i) {
      HistoryPoint p;
      p.address = "usb-board:synthetic";
      p.session = "chart-test";
      p.wall = now - 60 + i * 20;
      p.tick = i * 20;
      p.stride = 1;
      p.data.fresh = i != 0;
      p.data.known = i ? 7 : 0;
      p.data.source = i;
      p.data.soc = 40 + i;
      p.data.input_w = 100;
      p.data.output_w = 50;
      points.append(p);
    }
    chart.setHorizon(90);
    chart.setPoints(points, now);
    chart.show();
    QVERIFY(QTest::qWaitForWindowExposed(&chart));
    QSignalSpy changed(&chart, &HistoryChart::viewChanged);
    auto move = [&](QPointF position, Qt::MouseButtons buttons = Qt::NoButton) {
      QMouseEvent event(QEvent::MouseMove, position, chart.mapToGlobal(position),
                        Qt::NoButton, buttons, Qt::NoModifier);
      QApplication::sendEvent(&chart, &event);
    };
    const auto base = chart.grab().toImage();
    for (int x : {280, 420, 590, 730}) {
      move(QPointF(x, 100));
      QVERIFY(chart.grab().toImage() != base); // crosshair and nearest sample details
    }
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(&chart, &leave);
    QCOMPARE(chart.grab().toImage(), base);
    QTest::mousePress(&chart, Qt::LeftButton, Qt::NoModifier, QPoint(400, 150));
    move(QPointF(300, 150), Qt::LeftButton);
    QTest::mouseRelease(&chart, Qt::LeftButton, Qt::NoModifier, QPoint(300, 150));
    QVERIFY(!chart.following()); QVERIFY(changed.count() > 0);
    chart.setPoints(points, now + 1); QVERIFY(!chart.following());
    auto wheel = [&](QPointF position, int delta) {
      QWheelEvent event(position, chart.mapToGlobal(position), {}, QPoint(0, delta),
                        Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
      QApplication::sendEvent(&chart, &event);
      return event.isAccepted();
    };
    const int before = changed.count();
    QVERIFY(!wheel(QPointF(2, 2), 120)); QCOMPARE(changed.count(), before);
    for (bool logarithmic : {false, true}) {
      chart.setLogarithmic(logarithmic);
      QVERIFY(wheel(QPointF(400, 150), 120));
      QVERIFY(!chart.following());
      chart.followLive(); QVERIFY(chart.following());
    }
    chart.setSeries(-1, false); chart.setSeries(3, false);
    for (int i = 0; i < 3; ++i) chart.setSeries(i, false);
    const auto hidden = chart.grab().toImage();
    for (int i = 0; i < 3; ++i) chart.setSeries(i, true);
    QVERIFY(chart.grab().toImage() != hidden);
  }
  void chartReusesSharedInputAndObservesCowChanges() {
    constexpr qint64 now = 1800000000;
    HistoryPoints points;
    for (int i = 0; i < 120; ++i) {
      HistoryPoint point;
      point.address = "synthetic"; point.session = "live";
      point.wall = point.tick = now - 120 + i;
      point.data.fresh = 1; point.data.known = 7;
      point.data.soc = 50; point.data.input_w = 100; point.data.output_w = 60;
      points.append(point);
    }
    HistoryChart chart;
    chart.resize(800, 360); chart.setHorizon(180); chart.setPoints(points, now);
    auto image = [](HistoryChart &view) {
      QImage result(view.size(), QImage::Format_ARGB32_Premultiplied);
      result.fill(Qt::transparent); view.render(&result); return result;
    };
    const auto before = image(chart);
    // Sorted, dated input must remain shared through preprocessing and paint;
    // otherwise a no-op clock update silently repeats full history copies.
    QCOMPARE(chart.sourcePoints().constData(), points.constData());
    QCOMPARE(chart.points().constData(), points.constData());
    chart.setPoints(points, now);
    chart.setLogarithmic(false); chart.setSeries(2, true);
    QCOMPARE(image(chart), before);
    QCOMPARE(chart.points().constData(), points.constData());
    points[118].data.output_w = 400; // A real caller update detaches the QList.
    QCOMPARE(chart.points().at(118).data.output_w, 60u);
    chart.setPoints(points, now);
    QVERIFY(image(chart) != before);
    HistoryChart reference;
    reference.resize(chart.size()); reference.setHorizon(180); reference.setPoints(points, now);
    QCOMPARE(image(chart), image(reference));
    chart.setPoints(points, now + 1); reference.setPoints(points, now + 1);
    QCOMPARE(image(chart), image(reference));
    QMouseEvent press(QEvent::MouseButtonPress, {400, 120}, {400, 120},
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QMouseEvent move(QEvent::MouseMove, {300, 120}, {300, 120},
                     Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease, {300, 120}, {300, 120},
                        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&chart, &press); QApplication::sendEvent(&chart, &move);
    QApplication::sendEvent(&chart, &release);
    QEvent leave(QEvent::Leave); QApplication::sendEvent(&chart, &leave);
    QVERIFY(!chart.following());
    const auto panned = image(chart);
    chart.setPoints(points, now + 10);
    QCOMPARE(image(chart), panned); // Clock updates do not move a detached view.
    chart.followLive();
    reference.setPoints(points, now + 10);
    QCOMPARE(image(chart), image(reference));
    QCOMPARE(chart.points().constData(), points.constData());
  }
  void chartCachedEpochAndUndatedInputKeepTheirProvenance() {
    constexpr qint64 now = 1800000000;
    HistoryPoints input;
    for (int i = 0; i < 5; ++i) {
      HistoryPoint point;
      point.address = i < 3 ? "usb-board:synthetic-a" : "usb-board:synthetic-b";
      point.session = i < 3 ? "usb-7" : "usb-8";
      point.wall = i == 0 ? 0 : i == 4 ? -1 : now - 20 + (i == 2 ? 1 : i);
      point.tick = 60 + i * 60; point.sequence = i + 1; point.stride = 60;
      point.data.fresh = 1; point.data.known = 7; point.data.output_w = 40 + i;
      input.append(point);
    }
    HistoryChart chart;
    chart.resize(800, 360); chart.setHorizon(180); chart.setPoints(input, now);
    QCOMPARE(chart.sourcePoints().size(), 5);
    QCOMPARE(chart.points().size(), 3);
    QCOMPARE(chart.sourcePoints().first().wall, qint64(-1));
    QCOMPARE(chart.points()[0].sequence, 2u);
    QCOMPARE(chart.points()[1].sequence, 3u); // Stable order at equal wall timestamps.
    chart.setEpochMode(true); chart.setPoints(input, now);
    QCOMPARE(chart.sourcePoints().size(), 5); QCOMPARE(chart.points().size(), 5);
    const auto source = chart.sourcePoints();
    const auto plotted = chart.points();
    const auto epochs = chart.axisTicks();
    for (qsizetype i = 0; i < source.size(); ++i) {
      QVERIFY(plotted[i].wall > 0);
      QCOMPARE(plotted[i].session, source[i].session);
      QCOMPARE(plotted[i].tick, source[i].tick);
      QCOMPARE(plotted[i].sequence, source[i].sequence);
    }
    chart.setPoints(input, now + 100);
    QCOMPARE(chart.sourcePoints().constData(), source.constData());
    QCOMPARE(chart.points().constData(), plotted.constData());
    QCOMPARE(chart.axisTicks(), epochs);
    QMouseEvent hover(QEvent::MouseMove, {400, 100}, {400, 100},
                      Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&chart, &hover);
    chart.grab();
    QCOMPARE(chart.sourcePoints().constData(), source.constData()); // Tooltip reads cannot detach.
    chart.setEpochMode(false); chart.setHorizon(180); chart.setPoints(input, now);
    QCOMPARE(chart.points().size(), 3);
    QCOMPARE(input.first().wall, qint64(0)); QCOMPARE(input.last().wall, qint64(-1));
    chart.setEpochMode(true); chart.setPoints({}, now);
    QVERIFY(chart.points().isEmpty()); QVERIFY(chart.sourcePoints().isEmpty());
    chart.setEpochMode(false); chart.setPoints({}, now + 1);
    QVERIFY(chart.points().isEmpty());
  }
  void chartCachedRasterRespondsToLanguageChanges() {
    UiLanguage english("en"); QVERIFY(english.valid());
    HistoryChart chart;
    chart.resize(800, 360); chart.setPoints({}, 1800000000);
    const auto before = chart.grab().toImage();
    UiLanguage russian("ru"); QVERIFY(russian.valid());
    QEvent language(QEvent::LanguageChange); QApplication::sendEvent(&chart, &language);
    HistoryChart reference;
    reference.resize(chart.size()); reference.setPoints({}, 1800000000);
    const auto changed = chart.grab().toImage();
    QVERIFY(changed != before);
    QCOMPARE(changed, reference.grab().toImage());
  }
  void bleDegradationRunsRealRecoveryLifecycle() {
    const auto main=QByteArray::fromHex("a565b1000108010264000000e696006f");
    const auto settings=QByteArray::fromHex("a565b10001060300010000030275");
    for(bool mainOnly : {true,false}) {
      qint64 now=0;
      auto *io=new ScriptedBleChannel;
      BleTransport transport(nullptr,false,true,io,[&]{return now;});
      QSignalSpy snapshots(&transport,&TelemetryTransport::snapshot);
      transport.resume("02:00:00:00:00:01","Synthetic R2500",3);
      QCOMPARE(io->attempts,1);QVERIFY(transport.connected());
      for(now=0;now<=10000;now+=1000) {
        io->feed(main);io->feed(settings);transport.refresh();
        QVERIFY(qvariant_cast<ap_snapshot>(snapshots.last()[0]).fresh);
      }
      // First healthy, then a continuous stream containing only one group.
      for(now=11000;now<=70000;now+=1000) {
        io->feed(mainOnly ? main : settings);transport.refresh();
        QCOMPARE(bool(qvariant_cast<ap_snapshot>(snapshots.last()[0]).fresh),now<=25000);
        QCOMPARE(io->attempts,1);
        QVERIFY(transport.connected());
      }
      now=70001;transport.refresh();
      QVERIFY(!transport.connected());
      QCOMPARE(transport.diagnostics()["drops"].toInteger(),1);
      QCOMPARE(transport.diagnostics()["retry_at_ms"].toInteger(),72001);
      now=72000;transport.refresh();QCOMPARE(io->attempts,1);
      now=72001;transport.refresh();QCOMPARE(io->attempts,2);
      QVERIFY(transport.connected());
      QVERIFY(!qvariant_cast<ap_snapshot>(snapshots.last()[0]).fresh);
      const auto oldGeneration=io->generation-2;
      emit io->received(oldGeneration,main); // Previous connection cannot refill the new state.
      io->feed(main);io->feed(settings);transport.refresh();
      QVERIFY(qvariant_cast<ap_snapshot>(snapshots.last()[0]).fresh);
      QVERIFY(io->writes>=4); // Read-only polling continued before reconnect.
    }
    qint64 now=0;
    auto *io=new ScriptedBleChannel;io->readyImmediately=false;
    BleTransport transport(nullptr,false,true,io,[&]{return now;});
    transport.resume("02:00:00:00:00:01",{},3);
    now=29999;transport.refresh();QCOMPARE(transport.diagnostics()["drops"].toInteger(),0);
    now=30000;transport.refresh();QCOMPARE(transport.diagnostics()["drops"].toInteger(),1);
    now=32000;transport.refresh();QCOMPARE(io->attempts,2);
    // A subscribed channel with no first usable snapshot has its own bounded
    // telemetry grace period rather than remaining connected indefinitely.
    now=0;
    auto *silent=new ScriptedBleChannel;
    BleTransport noFirstSnapshot(nullptr,false,true,silent,[&]{return now;});
    noFirstSnapshot.resume("02:00:00:00:00:02",{},3);
    now=45000;noFirstSnapshot.refresh();QVERIFY(noFirstSnapshot.connected());
    now=45001;noFirstSnapshot.refresh();QVERIFY(!noFirstSnapshot.connected());
    QCOMPARE(noFirstSnapshot.diagnostics()["retry_at_ms"].toInteger(),47001);
    now=47001;noFirstSnapshot.refresh();QCOMPARE(silent->attempts,2);
  }
  void directVerificationCliRejectsOwnersBeforeTransportCreation() {
    QTemporaryDir dir;
    const auto oldDirectory=qgetenv("ALLPOWERS_DATA_DIR");
    auto restore=qScopeGuard([&]{qputenv("ALLPOWERS_DATA_DIR",oldDirectory);});
    qputenv("ALLPOWERS_DATA_DIR",dir.path().toUtf8());
    QFile settings(dir.filePath("settings.json"));QVERIFY(settings.open(QIODevice::WriteOnly));
    settings.write("{\"address\":\"02:00:00:00:00:01\",\"profile\":3}");settings.close();
    for(bool installed : {false,true}) {
      MonitorRuntime runtime;
      runtime.leaseKey="ALLPOWERS.Test.Cli."+QUuid::createUuid().toString();
      ConnectionLease owner(runtime.leaseKey);
      if(!installed) QVERIFY(owner.acquire());
      int constructed=0,serviceQueries=0;
      runtime.serviceInstalled=[&]{++serviceQueries;return installed;};
      runtime.makeTransport=[&](QObject *parent,bool){++constructed;return new ReportTransport(parent);};
      const auto report=dir.filePath(installed ? "service.json" : "lease.json");
      QCOMPARE(runMonitorApplication(*qobject_cast<QApplication *>(qApp),
        {"AllpowersMonitor","--verify-station","10","--report",report},runtime),5);
      QCOMPARE(serviceQueries,1);QCOMPARE(constructed,0);
      QFile file(report);QVERIFY(file.open(QIODevice::ReadOnly));
      const auto result=QJsonDocument::fromJson(file.readAll()).object();
      QCOMPARE(result["status"].toString(),QString("BUSY"));
      QVERIFY(!result["bluetooth_used"].toBool());
    }
  }
  void timedCliReportRetainsStoppedTransportActivity() {
    QTemporaryDir dir;
    const auto oldDirectory=qgetenv("ALLPOWERS_DATA_DIR");
    const bool oldQuit=qApp->quitOnLastWindowClosed();
    auto restore=qScopeGuard([&]{qputenv("ALLPOWERS_DATA_DIR",oldDirectory);qApp->setQuitOnLastWindowClosed(oldQuit);});
    qApp->setQuitOnLastWindowClosed(false);
    qputenv("ALLPOWERS_DATA_DIR",dir.path().toUtf8());
    QFile settings(dir.filePath("settings.json"));QVERIFY(settings.open(QIODevice::WriteOnly));
    settings.write("{\"address\":\"02:00:00:00:00:01\",\"profile\":3}");settings.close();
    MonitorRuntime runtime;
    runtime.makeTransport=[](QObject *parent,bool){return new ReportTransport(parent);};
    const auto report=dir.filePath("timed.json");
    QCOMPARE(runMonitorApplication(*qobject_cast<QApplication *>(qApp),
      {"AllpowersMonitor","--test-seconds","1","--report",report},runtime),0);
    QFile file(report);QVERIFY(file.open(QIODevice::ReadOnly));
    const auto result=QJsonDocument::fromJson(file.readAll()).object();
    QCOMPARE(result["requested_mode"].toString(),QString("normal"));
    QCOMPARE(result["status"].toString(),QString("PASS"));
    QVERIFY(result["bluetooth_used"].toBool());
    QVERIFY(!result["active"].toBool());
    QCOMPARE(result["discovery_attempts"].toInteger(),1);
    QCOMPARE(result["connection_attempts"].toInteger(),1);
    QVERIFY(result["stops"].toInteger()>=1);
  }
  void csvFailuresPreserveSameExistingDestination() {
    QTemporaryDir dir;
    const auto path=dir.filePath("history.csv");
    HistoryPoint old;old.address="previous-good-export";old.wall=1;
    QVERIFY(exportHistoryCsv({old},path));
    auto read=[&]{QFile file(path);if(!file.open(QIODevice::ReadOnly)) return QByteArray();return file.readAll();};
    const auto good=read();QVERIFY(good.contains("previous-good-export"));
    QString opened;
    QVERIFY(!exportHistoryCsv({},path,std::make_unique<FlushFailureTransaction>(&opened)));
    QCOMPARE(opened,path);QCOMPARE(read(),good);
    // Windows sharing denial allows temporary writes but rejects replacement
    // of this same existing destination at the real QSaveFile::commit boundary.
    HANDLE lock=CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()),GENERIC_READ,
      FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    QVERIFY(lock!=INVALID_HANDLE_VALUE);
    auto close=qScopeGuard([&]{CloseHandle(lock);});
    QSaveFile probe(path);probe.setDirectWriteFallback(false);
    QVERIFY(probe.open(QIODevice::WriteOnly | QIODevice::Text));
    QVERIFY(writeHistoryCsv({},probe));
    QCOMPARE(probe.error(),QFileDevice::NoError);
    QVERIFY(!probe.commit()); // Failure is replacement, not opening/writing.
    QCOMPARE(read(),good);
    QVERIFY(!exportHistoryCsv({},path));
    QCOMPARE(read(),good);
  }
  void initTestCase() {
    QApplication::setStyle("Fusion");
    qputenv("ALLPOWERS_DATA_DIR", temp.path().toUtf8());
    auto fonts = QDir(qEnvironmentVariable("SystemRoot") + "/Fonts");
    for (const QString &name : {QString("segoeui.ttf"), QString("segoeuib.ttf")})
      QFontDatabase::addApplicationFont(fonts.filePath(name));
  }
  void failedDemoIsolationStopsBeforeDataAccess() {
    QTemporaryDir dir;
    const auto invalidTemp=dir.filePath("not-a-directory");
    QFile blocker(invalidTemp);
    QVERIFY(blocker.open(QIODevice::WriteOnly));
    blocker.write("invalid temporary root");blocker.close();
    const auto data=dir.filePath("real-data");
    QVERIFY(QDir().mkpath(data));
    QFile settings(data+"/settings.json");
    QVERIFY(settings.open(QIODevice::WriteOnly));
    settings.write("sentinel");settings.close();
    for(const auto &mode : {"--demo","--self-test"}) {
      QProcess child;
      auto env=QProcessEnvironment::systemEnvironment();
      env.insert("TEMP",invalidTemp);env.insert("TMP",invalidTemp);
      env.insert("QT_QPA_PLATFORM","offscreen");
      env.insert("ALLPOWERS_DATA_DIR",data);
      child.setProcessEnvironment(env);
      child.start(QCoreApplication::applicationDirPath()+"/AllpowersMonitor.exe",
                  {mode,"--test-seconds","1","--report",dir.filePath("report.json")});
      QVERIFY(child.waitForFinished(10000));
      QCOMPARE(child.exitCode(),3);
      QVERIFY(!QFile::exists(dir.filePath("report.json")));
      QVERIFY(!QFile::exists(data+"/history.sqlite3"));
      QVERIFY(settings.open(QIODevice::ReadOnly));
      QCOMPARE(settings.readAll(),QByteArray("sentinel"));settings.close();
    }
  }
  void boundedHistoryAndCompletion() {
    HistorySampleQueue queue;
    HistoryPoint point;point.wall=1;
    QVERIFY(queue.submit(point).has_value());
    for(int i=2;i<=10000;++i){
      point.wall=i;
      QVERIFY(!queue.submit(point).has_value());
    }
    QVERIFY(queue.busy() && queue.waiting());
    const auto next=queue.complete();
    QVERIFY(next.has_value());
    QCOMPARE(next->wall,10000);
    QVERIFY(queue.busy() && !queue.waiting());
    QVERIFY(!queue.complete().has_value());
    QVERIFY(!queue.busy());
    HistoryWorker worker;
    QSignalSpy completed(&worker,&HistoryWorker::sampleFinished);
    worker.sample("test",{},1,1); // No store is still a completed job.
    QCOMPARE(completed.size(),1);
    QTemporaryDir dir;
    worker.open(dir.path()); // A directory cannot be opened as a SQLite file.
    worker.sample("test",{},2,2);
    QCOMPARE(completed.size(),2);
  }
  void csvFlushAndAtomicReplacement() {
    QTemporaryDir dir;
    const auto path=dir.filePath("history.csv");
    QFile original(path);
    QVERIFY(original.open(QIODevice::WriteOnly));
    QCOMPARE(original.write("old content"),11);
    original.close();
    QVERIFY(exportHistoryCsv({},path)); // Short CSV is buffered until flush.
    QVERIFY(original.open(QIODevice::ReadOnly));
    const auto bytes=original.readAll();
    QVERIFY(bytes.contains("address,wall,tick,session"));
    QVERIFY(!bytes.contains("old content"));
    original.close();
    FailingCsvDevice failed;
    QVERIFY(!writeHistoryCsv({},failed));
    QCOMPARE(failed.writes,1); // Failure of the final buffered write.
    QVERIFY(!exportHistoryCsv({},dir.path()));
    QVERIFY(original.open(QIODevice::ReadOnly));
    QCOMPARE(original.readAll(),bytes);
  }
  void sharedDecoderAndGeneration() {
    Session session;
    auto token = session.reset(3);
    QVERIFY(session.receive(token, QByteArray::fromHex("a565b1000108010264000000e696006f"), 100));
    QVERIFY(session.receive(token, QByteArray::fromHex("a565b10001060300010000030275"), 200));
    auto s = session.snapshot(201);
    QCOMPARE(s.soc, 100u);
    QCOMPARE(s.output_w, 230u);
    QCOMPARE(s.runtime_s, 2304000u);
    QVERIFY(s.fresh);
    QCOMPARE(s.source, 2u);
    session.reset(3);
    QVERIFY(!session.receive(token, QByteArray::fromHex("a565b1000108010264000000e696006f"), 300));
    QVERIFY(!session.snapshot(301).main_seen);
  }
  void usbTelemetryArchiveAndStaleData() {
    QTemporaryDir logDirectory;
    RuntimeLog log(logDirectory.path());
    qint64 now = 0;
    auto *io = new FakeUsbChannel;
    UsbTransport usb(nullptr, false, io, fakeUsbPorts, [&] { return now; },deterministicHistoryEntropy());
    QSignalSpy data(&usb, &TelemetryTransport::snapshot),
        archive(&usb, &TelemetryTransport::historyImported);
    usb.resume("R2500-000000000001", {}, 0);
    QCOMPARE(io->openedPort, QString("COM987"));
    auto cycle = usbCycle();
    for (char c : cycle)
      io->feed(QByteArray(1, c)); // Arbitrary USB packet fragmentation.
    QVERIFY(usb.connected());
    QCOMPARE(usb.address(), QString("02:00:00:00:00:03"));
    auto snapshot = qvariant_cast<ap_snapshot>(data.last()[0]);
    QCOMPARE(snapshot.soc, 50u);
    QCOMPARE(snapshot.output_w, 150u);
    QCOMPARE(snapshot.source, 1u);
    QVERIFY(snapshot.fresh);
    QVERIFY(snapshot.ac_output);
    usb.requestHistory();
    QVERIFY(io->writes.contains("HISTORY-EXPORT 1 01000000000000000000000000000000\n"));
    auto record=archiveRecord(1);record.magic=HistoryFormat::header(15,3);
    record.uptimeSeconds=100;record.epochSeconds=0;record.flags=HistoryFormat::Fresh|HistoryFormat::Battery;
    io->feed(archiveBytes(io,{record}));
    QCOMPARE(archive.size(), 1);
    auto points = qvariant_cast<HistoryPoints>(archive.first()[0]);
    QCOMPARE(points.size(), 1);
    QCOMPARE(points.first().address, QString("usb-board:R2500-000000000001"));
    QCOMPARE(points.first().data.known & quint32(16 | 32 | 64), 0u); // AHP1 has no output provenance.
    QVERIFY(qAbs(points.first().wall - (QDateTime::currentSecsSinceEpoch() - 20)) <= 1);
    QCOMPARE(usb.diagnostics()["usb_history_undated"].toInt(), 0); // Duplicate sequence is discarded before timestamp mapping.
    QCOMPARE(usb.diagnostics()["usb_history_received"].toInt(), 1);
    QCOMPARE(usb.diagnostics()["usb_history_bad"].toInt(), 0);
    QTemporaryDir dir;
    HistoryStore store(dir.filePath("history.sqlite3"));
    QVERIFY2(store.valid(),qPrintable(store.error()));
    QVERIFY2(store.importPoints(points, QDateTime::currentSecsSinceEpoch()),qPrintable(store.error()));
    QVERIFY(store.importPoints(points, QDateTime::currentSecsSinceEpoch()));
    QCOMPARE(store.stats()["usb_minutes"].toInt(), 1);
    auto shifted = points;
    shifted.first().wall -= 60;
    QVERIFY(store.importPoints(shifted, QDateTime::currentSecsSinceEpoch()));
    QCOMPARE(store.stats()["usb_minutes"].toInt(), 1);
    QCOMPARE(store.stats()["minutes"].toInt(), 0);
    QCOMPARE(store.points(usb.address(), QDateTime::currentSecsSinceEpoch()).size(), 0);
    for (now = 1000; now <= 16000; now += 1000)
      io->feed(cycle);
    snapshot = qvariant_cast<ap_snapshot>(data.last()[0]);
    QVERIFY(!snapshot.fresh);
    io->feed(usbCycle("pocket-096", 11));
    snapshot = qvariant_cast<ap_snapshot>(data.last()[0]);
    QVERIFY(snapshot.fresh);
    QCOMPARE(usb.diagnostics()["usb_board"].toString(), QString("pocket-096"));
    io->feed("broken json\n" + QByteArray(10000, 'x') + '\n');
    QVERIFY(usb.diagnostics()["usb_bad_lines"].toInt() >= 2);
    io->feed("{\"diagnostic\":true,\"rows\":[{\"label\":\"HEAP\",\"value\":\"123456\"}]}\n");
    QCOMPARE(usb.diagnostics()["usb_diagnostics"].toObject()["HEAP"].toString(), QString("123456"));
    BleDisconnects::Log drops;
    const uint8_t peer[6]={2,0,0,0,0,1};
    drops.connected(1,2,peer,7);drops.disconnected({12345,20,100,true,true,-89,-95});
    QVERIFY(drops.reason(1,2,peer,0x08));
    char diagnosticRows[4096];
    const int rowBytes=BleDisconnects::appendDiagnosticRows(diagnosticRows,sizeof(diagnosticRows),drops.snapshot());
    QVERIFY(rowBytes>0);
    // Production firmware serializer -> actual USB parser -> existing UI data.
    io->feed("{\"diagnostic\":true,\"rows\":[{\"label\":\"LINK DBM\",\"value\":\"-78\"}"
             +QByteArray(diagnosticRows,rowBytes)+"]}\n");
    QCOMPARE(usb.diagnostics()["usb_diagnostics"].toObject()["LINK DBM"].toString(), QString("-78"));
    const auto drop=usb.diagnostics()["usb_diagnostics"].toObject()["BLE DROP 1"].toString();
    QVERIFY(drop.contains("up_ms=12345")&&drop.contains("reason=0x0008 CONNECTION_TIMEOUT"));
    QVERIFY(drop.contains("request=none")&&drop.contains("main_ms=20 cfg_ms=100 scan_dbm=-89 link_dbm=-95"));
    const auto receivedBytes = usb.diagnostics()["usb_bytes"].toInteger();
    QVERIFY(receivedBytes > 0);
    QCOMPARE(usb.diagnostics()["usb_status_age_ms"].toInteger(), qint64(0));
    QCOMPARE(usb.diagnostics()["usb_bytes_age_ms"].toInteger(), qint64(0));
    now += 7000;
    QTRY_VERIFY(!usb.connected());
    QFile recorded(RuntimeLog::path());
    QVERIFY(recorded.open(QIODevice::ReadOnly));
    const auto incidents = recorded.readAll();
    QVERIFY(incidents.contains("board.ble_drop"));
    QVERIFY(incidents.contains("CONNECTION_TIMEOUT"));
    QVERIFY(incidents.contains("usb.failure"));
    QVERIFY(incidents.contains("\"usb_status_age_ms\":7000"));
    usb.stop();
    QVERIFY(!usb.active());
    QVERIFY(!io->writes.contains("BOOT"));
    QVERIFY(!io->writes.contains("TIME "));
    QVERIFY(!io->writes.contains("SELECT"));
    QVERIFY(!io->writes.contains("RETRY"));
  }
  void transportSelectionAndDriverPlacement() {
    QTemporaryDir dir;
    qputenv("ALLPOWERS_DATA_DIR", dir.path().toUtf8());
    const auto restore =
        qScopeGuard([this] { qputenv("ALLPOWERS_DATA_DIR", temp.path().toUtf8()); });
    auto factory = [](const QString &mode, QObject *parent) -> TelemetryTransport * {
      if (mode == "usb")
        return new UsbTransport(parent, true);
      return new BleTransport(parent, true, false);
    };
    auto *router = new TransportRouter(nullptr, true, false, "bluetooth", factory);
    MonitorWindow window(true, nullptr, router);
    window.show();
    auto *mode = window.findChild<QComboBox *>("transportMode");
    QVERIFY(mode->isEnabled());
    mode->setCurrentIndex(1);
    QVERIFY(router->usb());
    QVERIFY(!window.findChild<QComboBox *>("profile")->isVisible());
    QVERIFY(window.findChild<QComboBox *>("historySource")->isVisible() ==
            (window.findChild<QStackedWidget *>()->currentIndex() == 1));
    auto *driver = window.findChild<QPushButton *>("integrationManagement");
    QVERIFY(driver);
    QVERIFY(!driver->isVisible());
    window.findChild<QButtonGroup *>()->button(2)->click();
    QVERIFY(driver->isVisible());
    mode->setCurrentIndex(0);
    QVERIFY(!router->usb());
    window.close();
  }
  void usbArchiveRecoversGapsAndPreservesUnknownOutputs() {
    for (int mode=0;mode<3;++mode) {
      auto *io=new FakeUsbChannel;
      UsbTransport usb(nullptr,false,io,fakeUsbPorts,{},deterministicHistoryEntropy());
      QSignalSpy archive(&usb,&TelemetryTransport::historyImported);
      usb.resume("R2500-000000000001",{},0);
      io->feed(usbCycle());
      io->feed("{\"history_ready\":true,\"history_records\":2,\"history_latest\":3,\"history_oldest\":1,\"history_export_version\":3,\"history_nonce_bits\":128,\"history_generation\":10,\"history_session\":7}\n");
      usb.requestHistory();
      QVERIFY(io->writes.contains("HISTORY-EXPORT 1 01000000000000000000000000000000\n"));
      QByteArray memory(int(HistoryFormat::kBytes),0);
      HistoryFormat::MemoryFlash flash(reinterpret_cast<uint8_t*>(memory.data()));
      HistoryFormat::Ring ring(flash);
      QVERIFY(ring.recover());
      auto r=HistoryFormat::example();
      r.magic=HistoryFormat::header(1|2|4|8|16|32|(mode?64:0),2);
      r.flags=HistoryFormat::Fresh|HistoryFormat::Clock|(mode==2?HistoryFormat::UsbOutput:0);
      r.epochSeconds=quint32(QDateTime::currentSecsSinceEpoch()-120);
      r.uptimeSeconds=100;r.session=7;
      QVERIFY(ring.append(r));
      HistoryFormat::Record records[2]={r,{}};
      flash.partial=8;QVERIFY(!ring.append(r));
      HistoryFormat::Ring recovered(flash);QVERIFY(recovered.recover());
      r.epochSeconds+=60;r.uptimeSeconds+=60;
      QVERIFY(recovered.append(r));QCOMPARE(r.sequence,3u);records[1]=r;
      io->feed(archiveBytes(io,{records[0],records[1]}));
      QCOMPARE(archive.size(),1);
      const auto points=qvariant_cast<HistoryPoints>(archive.first()[0]);
      QCOMPARE(points.size(),2);
      for(const auto &p:points){
        QCOMPARE(p.data.model,2u);
        QCOMPARE(bool(p.data.known&64),mode!=0);
        QCOMPARE(bool(p.data.usb_output),mode==2);
      }
    }
  }
  void usbDecodedOutputsSurviveArchiveRoundTrip() {
    for(int protocol:{1,2,3})for(bool on:{false,true}){
      Telemetry telemetry;auto model=AllpowersModels::Model(protocol);
      QByteArray main=protocol==1?QByteArray::fromHex("0f32006400c800070441"):
                                   QByteArray::fromHex("a565b1000108010264000000e696006f");
      if(protocol==1)main[0]=on?7:0;
      else {
        main[7]=on?3:0;main[main.size()-1]=0;quint8 sum=0;
        for(char byte:main)sum^=quint8(byte);main[main.size()-1]=char(sum);
      }
      QVERIFY(decodeStationTelemetry(telemetry,reinterpret_cast<const uint8_t*>(main.constData()),size_t(main.size()),100,model));
      if(protocol==3){
        auto settings=QByteArray::fromHex("a565b10001060300010000030275");
        settings[7]=on?0x10:0;settings[settings.size()-1]=0;quint8 sum=0;
        for(char byte:settings)sum^=quint8(byte);settings[settings.size()-1]=char(sum);
        QVERIFY(decodeStationTelemetry(telemetry,reinterpret_cast<const uint8_t*>(settings.constData()),size_t(settings.size()),100,model));
      }
      // This is the exact conversion used by HistoryStore::makeRecord.
      auto record=HistoryFormat::sample(telemetry,101);
      record.session=7;record.uptimeSeconds=100;
      record.epochSeconds=quint32(QDateTime::currentSecsSinceEpoch()-60);record.flags|=HistoryFormat::Clock;
      QByteArray memory(int(HistoryFormat::kBytes),0);
      HistoryFormat::MemoryFlash flash(reinterpret_cast<uint8_t*>(memory.data()));
      HistoryFormat::Ring ring(flash);QVERIFY(ring.recover());QVERIFY(ring.append(record));
      char line[512];int length=HistoryFormat::serialize(record,line,sizeof(line));
      QVERIFY(length>0&&size_t(length)<sizeof(line));
      auto *io=new FakeUsbChannel;UsbTransport usb(nullptr,false,io,fakeUsbPorts,{},deterministicHistoryEntropy());
      QSignalSpy archive(&usb,&TelemetryTransport::historyImported);
      usb.resume("R2500-000000000001",{},0);io->feed(usbCycle());usb.requestHistory();
      io->feed(archiveBytes(io,{record}));
      QCOMPARE(archive.size(),1);const auto points=qvariant_cast<HistoryPoints>(archive.first()[0]);
      QCOMPARE(points.size(),1);const auto &s=points.first().data;
      QCOMPARE(s.model,quint32(protocol));
      QVERIFY(s.known&AllpowersModels::AcOutput);QVERIFY(s.known&AllpowersModels::DcOutput);
      QCOMPARE(bool(s.ac_output),on);QCOMPARE(bool(s.dc_output),on);
      QCOMPARE(bool(s.known&AllpowersModels::UsbOutput),protocol!=2);
      QCOMPARE(bool(s.usb_output),on&&protocol!=2);
    }
  }
  void usbEarlyArchiveDoneCannotClaimComplete() {
    auto *io=new FakeUsbChannel;UsbTransport usb(nullptr,false,io,fakeUsbPorts,{},deterministicHistoryEntropy());
    usb.resume("R2500-000000000001",{},0);io->feed(usbCycle());usb.requestHistory();
    io->feed("{\"history_dump_done\":true}\n");
    QCOMPARE(usb.diagnostics()["usb_history_result"].toString(),QString("reading"));
  }
  void usbInvalidAndEmptyInventoriesCannotClaimComplete() {
    for(const auto &inventory:QList<QByteArray>{
      "{\"history_ready\":true,\"history_records\":2,\"history_latest\":0,\"history_session\":7}\n",
      "{\"history_ready\":true,\"history_records\":0,\"history_latest\":4,\"history_session\":7}\n",
      "{\"history_ready\":true,\"history_records\":0,\"history_latest\":0,\"history_session\":0}\n",
      "{\"history_ready\":true,\"history_records\":2,\"history_latest\":4,\"history_oldest\":0,\"history_export_version\":3,\"history_nonce_bits\":128,\"history_generation\":10,\"history_session\":7}\n",
      "{\"history_ready\":true,\"history_records\":0,\"history_latest\":0,\"history_oldest\":4,\"history_export_version\":3,\"history_nonce_bits\":128,\"history_generation\":10,\"history_session\":7}\n"}){
      auto *io=new FakeUsbChannel;UsbTransport usb(nullptr,false,io,fakeUsbPorts,{},deterministicHistoryEntropy());
      usb.resume("R2500-000000000001",{},0);io->feed(usbCycle());io->feed(inventory);usb.requestHistory();
      QCOMPARE(usb.diagnostics()["usb_history_result"].toString(),QString("error"));
      QVERIFY(!usb.diagnostics()["usb_history_complete"].toBool());
    }
    auto *io=new FakeUsbChannel;UsbTransport usb(nullptr,false,io,fakeUsbPorts,{},deterministicHistoryEntropy());
    usb.resume("R2500-000000000001",{},0);io->feed(usbCycle());
    const QByteArray empty="{\"history_ready\":true,\"history_records\":0,\"history_latest\":0,\"history_oldest\":0,\"history_session\":7,\"history_export_version\":3,\"history_nonce_bits\":128,\"history_generation\":10}\n";
    io->feed(empty);io->writes.clear();usb.requestHistory();
    QCOMPARE(usb.diagnostics()["usb_history_result"].toString(),QString("reading"));
    io->feed(archiveBytes(io,{}));
    QCOMPARE(usb.diagnostics()["usb_history_result"].toString(),QString("complete"));
  }

  void usbHistoryOverlayKeepsProvenanceAndPrefersStation() {
    HistoryPoint live;
    live.address = "02:00:00:00:00:03";
    live.wall = 600;
    live.tick = 10;
    live.session = "desktop";
    live.data.fresh = 1;
    HistoryPoint archive = live;
    archive.address = "usb-board:R2500-000000000001";
    archive.session = "board";
    archive.stride = 60;
    archive.wall = 540;
    archive.tick = 540;
    auto overlap = archive;
    overlap.wall = 620;
    overlap.tick = 620;
    auto result = mergeUsbHistory({live}, {overlap, archive});
    QCOMPARE(result.size(), 2);
    QCOMPARE(result.first().address, archive.address);
    QCOMPARE(result.first().wall, 540);
    QCOMPARE(result.last().address, live.address);
    QVERIFY(joinPoints(result.first(), result.last()));
    QCOMPARE(mergeUsbHistory({}, {archive}).size(), 1);
    QCOMPARE(mergeUsbHistory({live}, {}).size(), 1);
  }
  void usbHistoryDrawsOneFusedLine() {
    HistoryChart chart;
    chart.resize(720, 360);
    const qint64 now = 100000;
    HistoryPoints board;
    for (int age : {180, 120, 60}) {
      HistoryPoint p;
      p.address = "usb-board:R2500-000000000001";
      p.session = "usb-7";
      p.wall = now - age;
      p.tick = 1000 - age;
      p.stride = 60;
      p.data.fresh = 1;
      p.data.known = 5;
      p.data.soc = 40;
      p.data.output_w = 100;
      board.append(p);
    }
    HistoryPoint live = board[1];
    live.address = "02:00:00:00:00:03";
    live.session = "desktop";
    live.stride = 1;
    live.data.soc = 70;
    live.data.output_w = 200;
    const auto shown = mergeUsbHistory({live}, board);
    QCOMPARE(shown.size(), 3);
    auto coloredAt = [&](const QImage &image, int age, double fraction, bool white = false) {
      const int x = qRound(54 + (chart.width() - 116) * (1. - age / 240.));
      const int y = qRound(chart.height() - 48 - (chart.height() - 78) * fraction);
      for (int dx = -2; dx <= 2; ++dx)
        for (int dy = -2; dy <= 2; ++dy) {
          const auto color = image.pixelColor(x + dx, y + dy);
          if (white ? color.red() > 200 && color.green() > 200 && color.blue() > 200
                    : color.green() > 170 && color.red() < 140 && color.blue() < 210)
            return true;
        }
      return false;
    };
    chart.setHorizon(240);
    chart.setPoints(shown, now);
    QImage image(chart.size(), QImage::Format_ARGB32_Premultiplied);
    chart.render(&image);
    QVERIFY(joinPoints(shown[0], shown[1]));
    QVERIFY(joinPoints(shown[1], shown[2]));
    QVERIFY(coloredAt(image, 150, .55));
    QVERIFY(coloredAt(image, 90, .55));
    QVERIFY(coloredAt(image, 150, .75, true)); // A single power segment to the live sample.
    QVERIFY(!coloredAt(image, 150, .5, true)); // No second 100 W archive line underneath.
    // A real missing/stale board sample must still leave a visible gap.
    board[1].data.fresh = 0;
    chart.setPoints(mergeUsbHistory({live}, board), now);
    chart.render(&image);
    QVERIFY(!coloredAt(image, 150, .55));
    QVERIFY(!coloredAt(image, 90, .55));
    // A boot boundary must not be connected either.
    board[1].data.fresh = 1;
    board[1].session = "usb-8";
    chart.setPoints(mergeUsbHistory({live}, board), now);
    chart.render(&image);
    QVERIFY(!coloredAt(image, 150, .55));
    QVERIFY(!coloredAt(image, 90, .55));
    // The live tail can connect only to the verified current board boot.
    live.wall = board.last().wall + 65;
    auto tail = mergeUsbHistory({live}, {board.last()});
    QVERIFY(!joinPoints(tail[0], tail[1]));
    tail = mergeUsbHistory({live}, {board.last()}, "usb-7");
    QVERIFY(joinPoints(tail[0], tail[1]));
    HistoryPoint decoded = tail[1];
    QVERIFY(Ipc::point(Ipc::point(decoded), decoded));
    QVERIFY(!decoded.bridgeFromPrevious);
    tail = mergeUsbHistory({live}, {board.last()}, "usb-9");
    QVERIFY(!joinPoints(tail[0], tail[1]));
  }
  void usbWindowRecordsLiveAndMergesArchive() {
    QTemporaryDir dir;
    qputenv("ALLPOWERS_DATA_DIR", dir.path().toUtf8());
    const auto restore =
        qScopeGuard([this] { qputenv("ALLPOWERS_DATA_DIR", temp.path().toUtf8()); });
    // The retained board archive must appear immediately, before another dump.
    const auto now = QDateTime::currentSecsSinceEpoch();
    HistoryPoint old;
    old.address = "usb-board:R2500-000000000001";
    old.session = "old-board-session";
    old.wall = now - 300;
    old.tick = 10;
    old.stride = 60;
    old.data.fresh = 1;
    old.data.known = 7;
    old.data.soc = 60;
    old.data.output_w = 120;
    {
      HistoryStore store(dir.filePath("history.sqlite3"));
      QVERIFY(store.importPoints({old}, now));
    }
    auto *io = new FakeUsbChannel;
    auto *usb = new UsbTransport(nullptr, false, io, fakeUsbPorts,{},deterministicHistoryEntropy());
    MonitorWindow window(false, nullptr, usb);
    window.show();
    usb->resume("R2500-000000000001", {}, 0);
    auto liveCycle=usbCycle();
    liveCycle.replace("\"adapter\":\"UPSDEV\"", "\"adapter\":\"UPSDEV\",\"hid_live\":true,\"main_seen\":true,\"board_uptime_s\":12345");
    io->feed(liveCycle);
    QTRY_COMPARE(window.findChild<QLabel *>("chargeValue")->text(), QString("50%"));
    const auto shots = qEnvironmentVariable("ALLPOWERS_TEST_SHOTS");
    if (!shots.isEmpty()) {
      QDir().mkpath(shots);
      window.grab().save(QDir(shots).filePath("usb-overview.png"));
    }
    QTRY_VERIFY(window.diagnostics()["history"].toObject()["live"].toInt() > 0);
    window.findChild<QButtonGroup *>()->button(1)->click();
    auto *scope = window.findChild<QComboBox *>("historySource");
    QVERIFY(scope->isVisible());
    QCOMPARE(scope->currentIndex(), 0);
    auto hasOldArchive = [&] {
      const auto &shown = window.historyChart()->points();
      return std::any_of(shown.cbegin(), shown.cend(), [&](const auto &p) {
        return p.address == old.address && p.wall == old.wall;
      });
    };
    QTRY_VERIFY(hasOldArchive());
    QTRY_VERIFY(window.historyChart()->points().size() >= 2);
    QTRY_VERIFY(std::any_of(window.historyChart()->sourcePoints().cbegin(),
                           window.historyChart()->sourcePoints().cend(),[](const auto &p) {
      return p.stride==1 && historyEpoch(p)==7 && historyBoard(p)=="R2500-000000000001" && p.tick>=12345;
    }));
    QTRY_VERIFY(io->writes.contains("HISTORY-EXPORT 1 01000000000000000000000000000000\n")); // Automatic archive read.
    auto *readButton = window.findChild<QPushButton *>("usbHistoryRead");
    QVERIFY(!readButton->isEnabled());
    QCOMPARE(readButton->text(), QCoreApplication::translate("Allpowers", "Reading… %1 / %2").arg(0).arg(1));
    auto record=archiveRecord(1);record.uptimeSeconds=100;record.epochSeconds=0;record.flags&=~HistoryFormat::Clock;
    io->feed(archiveBytes(io,{record}));
    QTRY_COMPARE(window.diagnostics()["history"].toObject()["usb_minutes"].toInt(), 2);
    QVERIFY(readButton->isEnabled());
    QCOMPARE(readButton->text(), QCoreApplication::translate("Allpowers", "Read from board"));
    QVERIFY(hasOldArchive());
    QCOMPARE(window.findChild<QLabel *>("usbHistoryNote")->text(),
        QCoreApplication::translate("Allpowers","Records: %1 · live readings and archive")
          .arg(window.historyChart()->sourcePoints().size()));
    scope->setCurrentIndex(1);
    QTRY_COMPARE(window.historyChart()->points().size(), 2);
    QCOMPARE(window.historyChart()->axisTicks().last().first,window.historyChart()->points().last().wall);
    QVERIFY(window.findChild<QLabel *>("usbHistoryNote")->text().contains(
        QDateTime::fromSecsSinceEpoch(window.historyChart()->points().last().wall).toString("dd.MM.yyyy HH:mm:ss")));
    scope->setCurrentIndex(0);
    const auto canonical = [](HistoryPoints rows) {
      rows=historyByEpoch(rows,{});QBuffer csv;csv.open(QIODevice::WriteOnly);
      if(!writeHistoryCsv(rows,csv))return QByteArray{};return csv.data();
    };
    const auto shared=canonical(window.historyChart()->sourcePoints());
    QVERIFY(!shared.isEmpty());
    scope->setCurrentIndex(2);
    QCOMPARE(canonical(window.historyChart()->sourcePoints()),shared);
    QVERIFY(std::any_of(window.historyChart()->sourcePoints().cbegin(),
                        window.historyChart()->sourcePoints().cend(),
                        [](const auto &p){return p.stride==1;}));
    scope->setCurrentIndex(0);
    QCOMPARE(canonical(window.historyChart()->sourcePoints()),shared);
    QTRY_VERIFY(hasOldArchive());
    QVERIFY(std::any_of(window.historyChart()->points().cbegin(),
                        window.historyChart()->points().cend(),
                        [](const auto &p) { return !p.address.startsWith("usb-board:"); }));
    const auto writesBefore = io->writes.size();
    readButton->click();
    QVERIFY(io->writes.size() > writesBefore);
    QVERIFY(!readButton->isEnabled());
    const auto writesDuring = io->writes.size();
    readButton->click();
    QCOMPARE(io->writes.size(), writesDuring);
    io->feed(archiveBytes(io,{record}));
    QTRY_COMPARE(window.diagnostics()["history"].toObject()["usb_minutes"].toInt(), 2);
    QVERIFY(readButton->isEnabled());
    readButton->click();
    QVERIFY(!readButton->isEnabled());
    emit io->failed("synthetic interrupted archive");
    QVERIFY(!readButton->isEnabled()); // Disconnected boards cannot start another read.
    QCOMPARE(readButton->text(), QCoreApplication::translate("Allpowers", "Read from board"));
    const auto csvPath = dir.filePath("combined.csv");
    QVERIFY(exportHistoryCsv(window.historyChart()->points(), csvPath));
    QFile csv(csvPath);
    QVERIFY(csv.open(QIODevice::ReadOnly));
    const auto exported = csv.readAll();
    QVERIFY(exported.contains("usb-board:R2500-000000000001"));
    QVERIFY(exported.contains("02:00:00:00:00:03"));
    QTRY_VERIFY(window.findChild<QPushButton *>("usbHistoryRead")->isVisible());
    if (!shots.isEmpty()) {
      window.grab().save(QDir(shots).filePath("usb-history.png"));
      window.findChild<QButtonGroup *>()->button(2)->click();
      io->feed("{\"diagnostic\":true,\"rows\":[{\"label\":\"HEAP\",\"value\":\"123456\"},{"
               "\"label\":\"USB\",\"value\":\"HOST\"}]}\n");
      window.findChild<QTabWidget *>("diagnosticTabs")->setCurrentIndex(1);
      window.grab().save(QDir(shots).filePath("usb-diagnostics.png"));
    }
    usb->resume("R2500-000000000002", {}, 0);
    QTRY_VERIFY(!hasOldArchive()); // Switching boards must remove the prior overlay.
    window.close();
    QVERIFY(!usb->active());
    QVERIFY(!io->writes.contains("SELECT"));
    QVERIFY(!io->writes.contains("BOOT"));
  }
  void savedUsbResumesWithoutComputerBluetooth() {
    QTemporaryDir dir;
    qputenv("ALLPOWERS_DATA_DIR", dir.path().toUtf8());
    const auto restore =
        qScopeGuard([this] { qputenv("ALLPOWERS_DATA_DIR", temp.path().toUtf8()); });
    QFile settings(dir.filePath("settings.json"));
    QVERIFY(settings.open(QIODevice::WriteOnly));
    settings.write("{\"transport\":\"usb\",\"usb_serial\":\"R2500-000000000001\",\"address\":\"02:"
                   "00:00:00:00:02\"}");
    settings.close();
    int bluetoothCreates = 0;
    FakeUsbChannel *io = nullptr;
    auto factory = [&](const QString &mode, QObject *parent) -> TelemetryTransport * {
      if (mode == "usb") {
        io = new FakeUsbChannel;
        return new UsbTransport(parent, false, io, fakeUsbPorts,{},deterministicHistoryEntropy());
      }
      bluetoothCreates++;
      return new BleTransport(parent, true, false);
    };
    auto *router = new TransportRouter(nullptr, false, false, "usb", factory,
                                     "ALLPOWERS.Test." + dir.path().section('/', -1));
    MonitorWindow window(false, nullptr, router);
    window.show();
    QTRY_VERIFY(io && !io->openedPort.isEmpty());
    QCOMPARE(bluetoothCreates, 0);
    QVERIFY(router->usb());
    io->feed(usbCycle("pocket-096"));
    QTRY_COMPARE(window.diagnostics()["address"].toString(), QString("02:00:00:00:00:03"));
    window.close();
  }
  void switchingServiceViewerToUsbDoesNotStopSystemConnection() {
    QTemporaryDir ui, service;
    qputenv("ALLPOWERS_DATA_DIR", ui.path().toUtf8());
    const auto restore =
        qScopeGuard([this] { qputenv("ALLPOWERS_DATA_DIR", temp.path().toUtf8()); });
    const auto pipe = "AllpowersTest-" + QUuid::createUuid().toString(QUuid::Id128);
    ServiceHost host({service.path(), pipe, true, false});
    QVERIFY(host.start());
    auto factory = [&](const QString &mode, QObject *parent) -> TelemetryTransport * {
      if (mode == "usb")
        return new UsbTransport(parent, true);
      return new ServiceTransport(parent, pipe, false);
    };
    auto *router = new TransportRouter(nullptr, false, true, "bluetooth", factory);
    MonitorWindow window(false, nullptr, router);
    window.show();
    QTRY_VERIFY(router->available());
    router->resume("02:00:00:00:00:03", "Synthetic station", 3);
    QTRY_VERIFY(router->active());
    const auto sockets = host.findChildren<QLocalSocket *>();
    QCOMPARE(sockets.size(), 1);
    QSignalSpy disconnected(sockets.first(), &QLocalSocket::disconnected);
    window.findChild<QComboBox *>("transportMode")->setCurrentIndex(1);
    QVERIFY(router->usb());
    QTRY_COMPARE(disconnected.count(), 1);
    QVERIFY(host.diagnostics()["diagnostics"].toObject()["active"].toBool());
    window.close();
    QVERIFY(host.diagnostics()["diagnostics"].toObject()["active"].toBool());
  }
  void ipcRejectsInvalidAndSplitFrames() {
    auto bytes = Ipc::frame({{"v", 1}, {"op", "state"}});
    QByteArray partial = bytes.left(3);
    QList<QJsonObject> messages;
    QVERIFY(Ipc::consume(partial, messages));
    QVERIFY(messages.isEmpty());
    partial += bytes.mid(3);
    QVERIFY(Ipc::consume(partial, messages));
    QCOMPARE(messages.size(), 1);
    QByteArray bad = Ipc::frame({{"v", 2}, {"op", "state"}});
    QVERIFY(!Ipc::consume(bad, messages));
    bad = QByteArray::fromHex("ffffffff");
    QVERIFY(!Ipc::consume(bad, messages));
    ap_snapshot data{};
    data.abi_version = 1;
    data.soc = 100;
    auto json = Ipc::snapshot(data);
    ap_snapshot decoded{};
    QVERIFY(Ipc::snapshot(json, decoded));
    QCOMPARE(decoded.soc, 100u);
    json["soc"] = 101;
    QVERIFY(!Ipc::snapshot(json, decoded));
    json["soc"] = 0;
    json["runtime_s"] = -1;
    QVERIFY(!Ipc::snapshot(json, decoded));
  }
  void serviceOwnsConnectionAcrossMonitorClose() {
    QTemporaryDir ui, serverData;
    qputenv("ALLPOWERS_DATA_DIR", ui.path().toUtf8());
    const auto restore =
        qScopeGuard([this] { qputenv("ALLPOWERS_DATA_DIR", temp.path().toUtf8()); });
    const QString pipe = "AllpowersTest-" + QUuid::createUuid().toString(QUuid::Id128);
    ServiceHost host({serverData.path(), pipe, true, false});
    QVERIFY2(host.start(), qPrintable(host.error()));
    {
      auto *client = new ServiceTransport(nullptr, pipe, false);
      MonitorWindow window(false, nullptr, client);
      window.show();
      QTRY_VERIFY(client->diagnostics()["service"].toBool());
      QTRY_VERIFY(client->diagnostics().contains("application"));
      client->resume("02:00:00:00:00:03", "AP R2500 V2.0", 3);
      QTRY_VERIFY(client->active());
      QTRY_COMPARE(client->address(), QString("02:00:00:00:00:03"));
      QCOMPARE(host.diagnostics()["diagnostics"].toObject()["connections"].toInt(), 0);
      ServiceTransport second(nullptr, pipe, false);
      QTRY_VERIFY(second.active());
      window.close();
      // A reply on the same pipe follows any command issued by closeEvent.
      QSignalSpy closeBarrier(client, &ServiceTransport::historyReady);
      client->requestHistory();
      QTRY_VERIFY(!closeBarrier.isEmpty());
      QVERIFY(host.diagnostics()["diagnostics"].toObject()["active"].toBool());
      QVERIFY(second.active()); // Closing a viewer must never stop the system UPS.
      QSignalSpy historyReceived(&second, &ServiceTransport::historyReady);
      ap_snapshot sample{};
      sample.abi_version = 1;
      sample.model = 3;
      sample.fresh = sample.main_seen = sample.settings_seen = 1;
      sample.known = 1 | 512;
      sample.soc = 42;
      sample.source = 2;
      QVERIFY(host.injectLabSnapshot(sample));
      QTRY_VERIFY(!historyReceived.isEmpty());
      QTRY_VERIFY(
          host.diagnostics()["diagnostics"].toObject()["history"].toObject()["live"].toInt() > 0);
      second.stop();
      QTRY_VERIFY(!client->active());
    }
    QFile config(serverData.filePath("settings.json"));
    QVERIFY(config.open(QIODevice::ReadOnly));
    QCOMPARE(QJsonDocument::fromJson(config.readAll()).object()["profile"].toInt(), 3);
    HistoryStore localHistory(ui.filePath("history.sqlite3"));
    QCOMPARE(localHistory.stats()["live"].toInt(),
             0); // The viewer did not write a duplicate database.
    QLocalSocket malformed;
    malformed.connectToServer(pipe);
    QTRY_COMPARE(malformed.state(), QLocalSocket::ConnectedState);
    malformed.write(Ipc::frame({{"v", 99}, {"op", "select"}}));
    malformed.flush();
    QTRY_COMPARE(malformed.state(), QLocalSocket::UnconnectedState);
    QVERIFY(!host.diagnostics()["diagnostics"].toObject()["active"].toBool());
    QVERIFY(!integrationAction("not-an-operation").isEmpty());
    if (!integrationStatus()["virtual_machine"].toBool())
      QVERIFY(integrationAction("install").contains("test VM"));
  }
  void serviceAndLegacyHistoryMerge() {
    HistoryPoint minute;
    minute.address = "test";
    minute.wall = 120;
    minute.stride = 60;
    auto live = minute;
    live.wall = 125;
    live.stride = 1;
    live.data.soc = 55;
    auto duplicate = live;
    duplicate.data.soc = 56;
    auto merged = mergeHistory({minute, live}, {duplicate});
    QCOMPARE(merged.size(), 1);
    QCOMPARE(merged[0].data.soc, 56u);
    QTemporaryDir out;
    QVERIFY(exportHistoryCsv(merged, out.filePath("combined.csv")));
  }
  void failedSelectionKeepsPreviousStation() {
    QTemporaryDir data;
    const QString pipe = "AllpowersTest-" + QUuid::createUuid().toString(QUuid::Id128);
    ServiceHost host({data.path(), pipe, true, false});
    QVERIFY(host.start());
    ServiceTransport client(nullptr, pipe, false);
    QTRY_VERIFY(client.available());
    client.resume("02:00:00:00:00:01", "Synthetic station", 3);
    QTRY_VERIFY(client.active());
    QTRY_COMPARE(client.address(), QString("02:00:00:00:00:01"));
    const auto settings = data.filePath("settings.json");
    QVERIFY(QFile::rename(settings, settings + ".saved"));
    QVERIFY(QDir().mkdir(settings)); // An unwritable target must not interrupt the working UPS.
    client.resume("02:00:00:00:00:02", "Other station", 1);
    QTRY_COMPARE(client.diagnostics()["ui_messages"].toObject()["error"].toObject()["id"].toString(),
                 QString("service.save_failed"));
    QCOMPARE(client.diagnostics()["error"].toString(), QString::fromUtf8("Не удалось сохранить выбранную станцию"));
    QVERIFY(client.active());
    QCOMPARE(client.address(), QString("02:00:00:00:00:01"));
  }
  void fixtureSession() {
    QFile file(QString(FIXTURE_DIR) + "/notifications.json");
    QVERIFY(file.open(QIODevice::ReadOnly));
    auto rows = QJsonDocument::fromJson(file.readAll()).array();
    Session session;
    auto token = session.reset(3);
    int accepted = 0;
    for (int i = 0; i < rows.size(); ++i)
      accepted += session.receive(token, QByteArray::fromHex(rows[i].toString().toLatin1()),
                                  quint32(i * 100));
    QVERIFY(accepted > 20);
    QCOMPARE(session.snapshot(100000).valid_frames, quint32(accepted));
  }
  void historyBoundedCompatibleAndExport() {
    QTemporaryDir dir;
    auto path = dir.filePath("history.sqlite3");
    ap_snapshot s{};
    s.fresh = 1;
    s.known = 383;
    s.soc = 74;
    s.source = 1;
    s.output_w = 148;
    {
      HistoryStore h(path, 3, 4);
      QVERIFY(h.valid());
      for (int i = 0; i < 400; ++i)
        QVERIFY(h.record("test", s, 10000 + i, 100 + i));
      QCOMPARE(h.stats()["live"].toInt(), 3);
      QCOMPARE(h.stats()["minutes"].toInt(), 4);
      QVERIFY(!h.record("test", s, 10399, 499));
      auto points = h.points("test", 10400);
      QVERIFY(!points.isEmpty());
      QVERIFY(h.exportCsv("test", 10400, dir.filePath("out.csv")));
      h.newSession();
      QVERIFY(h.record("test", s, 9000, 500));
      QVERIFY(!h.points("test", 11000).isEmpty());
    }
    HistoryStore reloaded(path, 3, 4);
    QCOMPARE(reloaded.stats()["live"].toInt(), 3);
  }
  void transitionsAndGaps() {
    HistoryPoint a;
    a.address = "A";
    a.session = "session";
    a.wall = 100;
    a.tick = 1;
    a.data.fresh = 1;
    a.data.source = 2;
    auto b = a;
    b.wall++;
    b.tick++;
    b.data.source = 1;
    QVERIFY(joinPoints(a, b));
    QCOMPARE(sourceChange(a, b), 1);
    b.data.source = 0;
    QCOMPARE(sourceChange(a, b), 0);
    b.data.source = 1;
    b.session = "new";
    QVERIFY(!joinPoints(a, b));
    b = a;
    b.wall++;
    b.tick += 50;
    QVERIFY(!joinPoints(a, b));
    QCOMPARE(logPosition(0, 86400), 1.);
    QCOMPARE(logPosition(86400, 86400), 0.);
  }
  void settingsSurviveImmediateClose() {
    QTemporaryDir data;
    qputenv("ALLPOWERS_DATA_DIR", data.path().toUtf8());
    {
      MonitorWindow window(true);
      window.show();
      window.loadDemo();
      window.findChild<QComboBox *>("historySource")->setCurrentIndex(2);
      window.close();
    }
    qputenv("ALLPOWERS_DATA_DIR", temp.path().toUtf8());
    QFile file(data.filePath("settings.json"));
    QVERIFY(file.open(QIODevice::ReadOnly));
    auto settings = QJsonDocument::fromJson(file.readAll()).object();
    QCOMPARE(settings["page"].toString(), QString("history"));
    QCOMPARE(settings["horizon"].toInt(), 3600);
    QCOMPARE(settings["usb_history_view"].toInt(), 2);
    qputenv("ALLPOWERS_DATA_DIR", data.path().toUtf8());
    {
      const auto restore=qScopeGuard([this]{qputenv("ALLPOWERS_DATA_DIR",temp.path().toUtf8());});
      MonitorWindow reopened(true);
      QCOMPARE(reopened.findChild<QComboBox *>("historySource")->currentIndex(),2);
    }
  }
  void f11RestoresPreviousWindowMode() {
    MonitorWindow window(true);
    window.resize(1120, 820);
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&window));
    const auto originalSize = window.size();
    QTest::keyClick(&window, Qt::Key_F11);
    QTRY_VERIFY(window.isFullScreen());
    QTest::keyClick(&window, Qt::Key_F11);
    QTRY_VERIFY(!window.isFullScreen());
    QVERIFY(!window.isMaximized());
    QCOMPARE(window.size(), originalSize);
    window.showMaximized();
    QTRY_VERIFY(window.isMaximized());
    window.findChild<QButtonGroup *>()->button(2)->click();
    auto *log = window.findChild<LiveLog *>("eventLog");
    log->setFocus();
    QTest::keyClick(log, Qt::Key_F11);
    QTRY_VERIFY(window.isFullScreen());
    QTest::keyClick(log, Qt::Key_F11);
    QTRY_VERIFY(!window.isFullScreen());
    QVERIFY(window.isMaximized());
  }
  void monitorBuffersHistoryAndFlushesQueuedTailOnExit() {
    QTemporaryDir data;
    qputenv("ALLPOWERS_DATA_DIR", data.path().toUtf8());
    const auto restore = qScopeGuard([this] { qputenv("ALLPOWERS_DATA_DIR", temp.path().toUtf8()); });
    const QString address = "02:00:00:00:00:01";
    QFile settings(data.filePath("settings.json")); QVERIFY(settings.open(QIODevice::WriteOnly));
    settings.write(QJsonDocument(QJsonObject{{"address", address}, {"page", "history"}}).toJson());
    settings.close();
    const auto path = data.filePath("history.sqlite3");
    const auto now = QDateTime::currentSecsSinceEpoch();
    {
      auto *worker = new HistoryWorker;
      MonitorWindow window(false, nullptr, new ReportTransport, worker);
      window.show();
      ap_snapshot sample{}; sample.fresh = sample.main_seen = 1; sample.soc = 42;
      for (int i = 0; i < 3; ++i) emit window.historySample(address, sample, now - 6 + i, i);
      emit window.historySession();
      for (int i = 3; i < 5; ++i)
        emit window.historyUsbSample(address, sample, now - 6 + i, i, "synthetic", 7);
      QTRY_COMPARE(window.diagnostics()["history_buffered_samples"].toInt(), 5);
      QTRY_COMPARE(window.historyChart()->sourcePoints().size(), 5);
      QCOMPARE(historyEpoch(window.historyChart()->sourcePoints().last()), 7u);
      HistoryStore disk(path);
      QCOMPARE(disk.stats()["live"].toInt(), 0);
      const auto csvPath = data.filePath("ram-history.csv");
      emit window.historyExport(address, now, csvPath);
      QTRY_VERIFY(QFileInfo::exists(csvPath));
      QFile csv(csvPath); QVERIFY(csv.open(QIODevice::ReadOnly));
      QCOMPARE(csv.readAll().count('\n'), 6); // Header plus all five unflushed points.
      // Do not wait for sampleFinished/loaded on the UI thread. Destruction must
      // drain this queued job before the final worker-thread flush and quit.
      emit window.historySample(address, sample, now - 1, 5);
    }
    HistoryStore disk(path);
    const auto saved = disk.points(address, now);
    QCOMPARE(saved.size(), 6);
    QCOMPARE(saved.last().tick, 5);
    QVERIFY(saved.first().session != saved.last().session);
    QCOMPARE(historyEpoch(saved[3]), 7u);
    QCOMPARE(historyEpoch(saved[4]), 7u);
  }
  void monitorHistoryFlushDiagnosticsRecoverWithoutClearingOtherErrors() {
    QTemporaryDir data;
    qputenv("ALLPOWERS_DATA_DIR", data.path().toUtf8());
    const auto restore = qScopeGuard([this] { qputenv("ALLPOWERS_DATA_DIR", temp.path().toUtf8()); });
    auto *worker = new HistoryWorker;
    MonitorWindow window(false, nullptr, new ReportTransport, worker);
    const auto path = data.filePath("history.sqlite3");
    ap_snapshot sample{}; sample.soc = 42;
    emit window.historySample("fixture", sample, 10000, 1);
    QTRY_COMPARE(window.diagnostics()["history_buffered_samples"].toInt(), 1);
    const auto connection = QUuid::createUuid().toString();
    {
      auto db = QSqlDatabase::addDatabase("QSQLITE", connection);
      db.setDatabaseName(path); QVERIFY(db.open()); QSqlQuery query(db);
      const auto flush = [&] {
        bool ok = false;
        QMetaObject::invokeMethod(worker, [worker, &ok] { ok = worker->flush(); },
                                  Qt::BlockingQueuedConnection);
        return ok;
      };
      for (int pass = 0; pass < 2; ++pass) {
        QVERIFY(query.exec("CREATE TRIGGER reject_monitor_flush BEFORE INSERT ON minutes BEGIN "
                           "SELECT RAISE(ABORT, 'synthetic monitor flush failure'); END"));
        QVERIFY(!flush());
        QTRY_VERIFY(!window.diagnostics()["history_flush_error"].toString().isEmpty());
        QCOMPARE(window.diagnostics()["history_buffered_samples"].toInt(), 1);
        QVERIFY(!window.diagnostics()["history_error"].toString().isEmpty());
        if (pass) {
          QMetaObject::invokeMethod(worker, [worker] { emit worker->problem("synthetic archive error"); },
                                    Qt::QueuedConnection);
          QTRY_COMPARE(window.diagnostics()["history_error"].toString(), QString("synthetic archive error"));
        }
        QVERIFY(query.exec("DROP TRIGGER reject_monitor_flush"));
        QVERIFY(flush());
        QTRY_COMPARE(window.diagnostics()["history_buffered_samples"].toInt(), 0);
        QTRY_VERIFY(window.diagnostics()["history_flush_error"].toString().isEmpty());
        QCOMPARE(window.diagnostics()["history"].toObject()["pending"].toInt(), 0);
        QCOMPARE(window.diagnostics()["history_error"].toString(),
                 pass ? QString("synthetic archive error") : QString{});
        if (!pass) {
          emit window.historySample("fixture", sample, 10001, 2);
          QTRY_COMPARE(window.diagnostics()["history_buffered_samples"].toInt(), 1);
        }
      }
      QVERIFY(query.exec("SELECT COUNT(*) FROM live")); QVERIFY(query.next());
      QCOMPARE(query.value(0).toInt(), 2); query.finish(); db.close();
    }
    QSqlDatabase::removeDatabase(connection);
  }
  void monitorFinalFlushFailureReportsAndRollsBack() {
    QTemporaryDir data;
    qputenv("ALLPOWERS_DATA_DIR", data.path().toUtf8());
    const auto restore = qScopeGuard([this] { qputenv("ALLPOWERS_DATA_DIR", temp.path().toUtf8()); });
    RuntimeLog runtime(data.path());
    const auto path = data.filePath("history.sqlite3");
    const auto connection = QUuid::createUuid().toString();
    {
      auto db = QSqlDatabase::addDatabase("QSQLITE", connection);
      db.setDatabaseName(path);
      {
        MonitorWindow window(false, nullptr, new ReportTransport, new HistoryWorker);
        ap_snapshot sample{}; sample.soc = 42;
        emit window.historySample("fixture", sample, 10000, 1);
        QTRY_COMPARE(window.diagnostics()["history_buffered_samples"].toInt(), 1);
        QVERIFY(db.open()); QSqlQuery query(db);
        QVERIFY(query.exec("CREATE TRIGGER reject_monitor_exit BEFORE INSERT ON minutes BEGIN "
                           "SELECT RAISE(ABORT, 'synthetic monitor exit failure'); END"));
      }
      QSqlQuery query(db); QVERIFY(query.exec("SELECT COUNT(*) FROM live")); QVERIFY(query.next());
      QCOMPARE(query.value(0).toInt(), 0); query.finish(); db.close();
    }
    QSqlDatabase::removeDatabase(connection);
    QFile log(RuntimeLog::path()); QVERIFY(log.open(QIODevice::ReadOnly));
    QVERIFY(log.readAll().contains("history.flush_failed"));
  }
  void startupResumesSavedStationAndCanBeCancelled() {
    QTemporaryDir data;
    qputenv("ALLPOWERS_DATA_DIR", data.path().toUtf8());
    const auto restore =
        qScopeGuard([this] { qputenv("ALLPOWERS_DATA_DIR", temp.path().toUtf8()); });
    QFile file(data.filePath("settings.json"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    const QString address = "02:00:00:00:00:01"; // Synthetic, locally administered address.
    file.write(
        QJsonDocument(QJsonObject{{"address", address}, {"name", "AP R2500 V2.0"}, {"profile", 3}})
            .toJson());
    file.close();
    {
      auto *backend = new BleTransport(nullptr, true);
      MonitorWindow window(false, nullptr, backend);
      window.show();
      QTRY_VERIFY(backend->active());
      QCOMPARE(backend->address(), address);
      QVERIFY(!backend->connected());
      QCOMPARE(backend->diagnostics()["connections"].toInt(), 0);
      QCOMPARE(window.findChild<QComboBox *>("devices")->currentData().toString(), address);
      QCOMPARE(window.findChild<QComboBox *>("profile")->currentIndex(), 3);
      auto *button = window.findChild<QPushButton *>("primary");
      QVERIFY(button->isEnabled());
      QCOMPARE(button->text(), QString("Отключить"));
      emit backend->found("02:00:00:00:00:02", "AP R600 V2.0", -30, 2);
      QCOMPARE(backend->address(), address);
      button->click();
      QVERIFY(!backend->active());
      emit backend->stateChanged();
      QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
      QVERIFY(!backend->active());
      // The saved entry can be retried without a separate manual scan.
      button->click();
      QVERIFY(backend->active());
      QCOMPARE(backend->address(), address);
      button->click();
      window.close();
    }
    {
      MonitorWindow demo(true);
      demo.show();
      QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
      QVERIFY(!demo.findChild<BleTransport *>()->active());
    }
    {
      auto *backend = new BleTransport(nullptr, true);
      MonitorWindow closed(false, nullptr, backend);
      closed.show();
      closed.close();
      // Run the queued startup callback after the window has closed.
      QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
      QVERIFY(!backend->active());
    }
  }
  void startupWithoutSavedStationStaysIdle() {
    QTemporaryDir data;
    qputenv("ALLPOWERS_DATA_DIR", data.path().toUtf8());
    const auto restore =
        qScopeGuard([this] { qputenv("ALLPOWERS_DATA_DIR", temp.path().toUtf8()); });
    auto *backend = new BleTransport(nullptr, true);
    MonitorWindow window(false, nullptr, backend);
    window.show();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
    QVERIFY(!backend->active());
    QVERIFY(backend->address().isEmpty());
  }
  void overviewHasLargeSourceAndRuntimeCards() {
    MonitorWindow window(true);
    window.show();
    window.loadDemo();
    window.findChild<QButtonGroup *>()->button(0)->click();
    window.resize(930, 710);
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *source = window.findChild<QLabel *>("powerSource");
    auto *runtime = window.findChild<QLabel *>("remainingTime");
    QVERIFY(source && runtime);
    QVERIFY(source->parentWidget() != runtime->parentWidget());
    QCOMPARE(source->font().pixelSize(), 44);
    QCOMPARE(runtime->font().pixelSize(), 44);
    for (const auto &value :
         {QString("Розетка"), QString("Аккумулятор"), QString("Не определён")}) {
      source->setText(value);
      QVERIFY(source->fontMetrics().horizontalAdvance(value) <= source->contentsRect().width());
    }
    source->setText("Аккумулятор");
    for (const auto &value : {QString("6 ч 14 мин"), QString("26 д 16 ч")}) {
      runtime->setText(value);
      QVERIFY(runtime->fontMetrics().horizontalAdvance(value) <= runtime->contentsRect().width());
    }
    window.grab().save("overview-large-cards.png");
  }
  void overviewScalesWithWindow() {
    MonitorWindow window(true);
    window.show();
    window.loadDemo();
    window.findChild<QButtonGroup *>()->button(0)->click();
    window.resize(930, 710);
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *charge = window.findChild<AdaptiveLabel *>("chargeValue");
    auto *source = window.findChild<AdaptiveLabel *>("powerSource");
    auto *runtime = window.findChild<AdaptiveLabel *>("remainingTime");
    QVERIFY(charge && source && runtime);
    const int smallFont = charge->fittedFont().pixelSize();
    const int smallCard = charge->parentWidget()->height();
    for (const auto &size : {QSize(1920, 1080), QSize(3840, 2160)}) {
      window.resize(size);
      QTRY_VERIFY(charge->parentWidget()->height() > smallCard);
      QTRY_VERIFY(charge->fittedFont().pixelSize() > smallFont * 1.5);
      source->setText("Аккумулятор");
      runtime->setText("26 д 16 ч");
      for (auto *label : window.findChildren<AdaptiveLabel *>()) {
        const QFontMetrics metrics(label->fittedFont());
        QVERIFY2(metrics.horizontalAdvance(label->text()) <= label->contentsRect().width(),
                 qPrintable(label->text()));
        QVERIFY(metrics.height() <= label->contentsRect().height());
      }
      window.grab().save(QString("overview-%1x%2.png").arg(size.width()).arg(size.height()));
    }
    window.resize(930, 710);
    QTRY_COMPARE(charge->fittedFont().pixelSize(), smallFont);
    source->setText("Не определён");
    runtime->setText("999 д 23 ч");
    for (auto *label : {source, runtime}) {
      const QFontMetrics metrics(label->fittedFont());
      QVERIFY(metrics.horizontalAdvance(label->text()) <= label->contentsRect().width());
    }
  }
  void dropdownFitsVisibleRows_data() {
    QTest::addColumn<int>("items");
    QTest::addColumn<bool>("lastSelected");
    for (int count : {1, 2, 3, 4, 8, 12})
      for (bool last : {false, true})
        QTest::newRow(qPrintable(QString("%1-%2").arg(count).arg(last))) << count << last;
  }
  void dropdownFitsVisibleRows() {
    QFETCH(int, items);
    QFETCH(bool, lastSelected);
    QTemporaryDir data;
    qputenv("ALLPOWERS_DATA_DIR", data.path().toUtf8());
    const auto restoreData =
        qScopeGuard([this] { qputenv("ALLPOWERS_DATA_DIR", temp.path().toUtf8()); });
    MonitorWindow window(true);
    window.show();
    window.findChild<QComboBox *>("transportMode")->setCurrentIndex(1);
    auto *select = window.findChild<Select *>("historySource");
    const bool animate = QApplication::isEffectEnabled(Qt::UI_AnimateCombo);
    const auto restoreEffect =
        qScopeGuard([animate] { QApplication::setEffectEnabled(Qt::UI_AnimateCombo, animate); });
    QApplication::setEffectEnabled(Qt::UI_AnimateCombo, true);
    // The offscreen platform may report all UI effects unavailable.
    const bool effectiveAnimation = QApplication::isEffectEnabled(Qt::UI_AnimateCombo);
    if (items != 2) {
      select->clear();
      for (int i = 0; i < items; ++i)
        select->addItem(QString("Пункт %1 · длинная подпись").arg(i + 1));
    }
    select->setCurrentIndex(lastSelected ? items - 1 : 0);
    window.findChild<QButtonGroup *>()->button(1)->click();
    for (int attempt = 0; attempt < 2; ++attempt) {
      select->showPopup();
      // Qt's scroll effect can restore stale geometry at completion. Wait for
      // the actual effect window to disappear before checking the final rows.
      QTRY_VERIFY(([&] {
        const auto topLevels = QApplication::topLevelWidgets();
        return std::none_of(topLevels.begin(), topLevels.end(), [](QWidget *widget) {
          return widget->isVisible() && QByteArray(widget->metaObject()->className()) == "QRollEffect";
        });
      })());
      auto *view = select->view();
      QVERIFY(QTest::qWaitForWindowExposed(view->window()));
      const auto viewport = view->viewport()->rect();
      qInfo() << "Popup rows" << items << "selected" << select->currentIndex() << "popup"
              << view->window()->size() << "viewport" << viewport << "margins"
              << view->window()->contentsMargins() << "scroll"
              << view->verticalScrollBar()->minimum() << view->verticalScrollBar()->maximum();
      const auto screen = select->screen()->availableGeometry();
      const auto top = select->mapToGlobal(QPoint(0, 0)).y();
      const int space = qMax(top - screen.top(), screen.bottom() + 1 - top - select->height());
      int contentHeight = 0;
      for (int row = 0; row < items; ++row)
        contentHeight += view->sizeHintForRow(row);
      const int insets = view->window()->height() - viewport.height();
      const auto shots = qEnvironmentVariable("ALLPOWERS_TEST_SHOTS");
      if (items == 2 && attempt == 0 && !shots.isEmpty()) {
        QDir().mkpath(shots);
        auto joined = window.grab();
        {
          QPainter painter(&joined);
          painter.drawPixmap(window.mapFromGlobal(view->window()->pos()), view->window()->grab());
        }
        joined.save(QDir(shots).filePath(QString("dropdown-%1.png").arg(select->currentIndex())));
      }
      if (items <= select->maxVisibleItems() && contentHeight + insets <= space) {
        QCOMPARE(view->verticalScrollBar()->maximum(), 0);
        for (int row = 0; row < items; ++row)
          QVERIFY2(view->visualRect(select->model()->index(row, 0)).top() >= viewport.top() &&
                       view->visualRect(select->model()->index(row, 0)).bottom() <=
                           viewport.bottom(),
                   "A short popup must display each row completely");
      } else {
        QVERIFY(view->verticalScrollBar()->maximum() > 0);
        const auto selected = view->visualRect(select->model()->index(select->currentIndex(), 0));
        QVERIFY(selected.top() >= viewport.top() && selected.bottom() <= viewport.bottom());
      }
      select->hidePopup();
      QCOMPARE(QApplication::isEffectEnabled(Qt::UI_AnimateCombo), effectiveAnimation);
    }
  }
  void dropdownKeyboardAndLayout() {
    MonitorWindow window(true);
    window.show();
    auto *select = window.findChild<Select *>("profile");
    QVERIFY(select);
    select->showPopup();
    auto *view = select->view();
    QVERIFY(QTest::qWaitForWindowExposed(view->window()));
    QVERIFY(view->isVisible());
    const auto fieldTop = select->mapToGlobal(QPoint(0, 0));
    QCOMPARE(view->window()->geometry().left(), fieldTop.x());
    QCOMPARE(view->window()->geometry().top(), fieldTop.y() + select->height());
    QCOMPARE(view->window()->width(), select->width());
    QVERIFY(!view->window()->mask().contains(view->window()->rect().bottomLeft()));
    QVERIFY(view->window()->mask().contains(QPoint(0, 0)));
    QRect previous;
    for (int i = 0; i < select->count(); ++i) {
      auto row = view->visualRect(select->model()->index(i, 0));
      QCOMPARE(row.height(), 40);
      QVERIFY(row.width() >= select->width() - 12);
      QVERIFY(row.height() >= view->fontMetrics().height() + 12);
      if (i)
        QCOMPARE(row.top(), previous.bottom() + 1);
      previous = row;
    }
    QVERIFY(view->viewport()->height() >= previous.bottom());
    window.grab().save("dropdown-window.png");
    view->window()->grab().save("dropdown-popup.png");
    auto joined = window.grab();
    {
      QPainter painter(&joined);
      painter.drawPixmap(window.mapFromGlobal(view->window()->pos()), view->window()->grab());
    }
    joined.save("dropdown-joined.png");
    QTest::keyClick(view, Qt::Key_End);
    QTest::keyClick(view, Qt::Key_Return);
    QCOMPARE(select->currentIndex(), select->count() - 1);
    QVERIFY(!view->isVisible());
    select->showPopup();
    QTest::keyClick(view, Qt::Key_Home);
    QTest::keyClick(view, Qt::Key_Escape);
    QCOMPARE(select->currentIndex(), select->count() - 1);

    auto *devices = window.findChild<Select *>("devices");
    auto *transport = window.findChild<BleTransport *>();
    emit transport->found("demo-a", "AP R2500 V2", -70, 3);
    emit transport->found("demo-b", "AP R600", -80, 1);
    devices->showPopup();
    const QString first = devices->itemData(0).toString();
    emit transport->found("demo-b", "AP R600", -30, 1);
    emit transport->found("demo-c", "AP S700", -50, 1);
    QCOMPARE(devices->count(), 2);
    QCOMPARE(devices->itemData(0).toString(), first);
    devices->hidePopup();
    QCOMPARE(devices->count(), 3);
    QCOMPARE(devices->itemData(0).toString(), QString("demo-b"));
    QCOMPARE(devices->currentData().toString(), first);

    Select nearBottom;
    nearBottom.addItems({"First", "Second", "Third"});
    nearBottom.resize(250, 42);
    nearBottom.move(100, nearBottom.screen()->availableGeometry().bottom() - 60);
    nearBottom.show();
    nearBottom.showPopup();
    const auto upper = nearBottom.view()->window();
    QCOMPARE(upper->geometry().bottom() + 1, nearBottom.mapToGlobal(QPoint(0, 0)).y());
    QCOMPARE(upper->width(), nearBottom.width());
    QVERIFY(!upper->mask().contains(QPoint(0, 0)));
    QVERIFY(upper->mask().contains(upper->rect().bottomLeft()));
    nearBottom.hidePopup();
  }
  void logFollowsAndPauses() {
    LiveLog log;
    log.resize(600, 240);
    log.show();
    for (int i = 0; i < 100; ++i)
      log.appendEntry(QString("Event %1").arg(i));
    QTRY_VERIFY(log.verticalScrollBar()->maximum() > 20);
    QVERIFY(log.following());
    log.verticalScrollBar()->setValue(20);
    QVERIFY(!log.following());
    auto cursor = log.textCursor();
    cursor.setPosition(10);
    cursor.setPosition(18, QTextCursor::KeepAnchor);
    log.setTextCursor(cursor);
    const int position = log.verticalScrollBar()->value();
    const QString selected = log.textCursor().selectedText();
    log.appendEntry("Arrives while reading older entries");
    QCOMPARE(log.verticalScrollBar()->value(), position);
    QCOMPARE(log.textCursor().selectedText(), selected);
    QVERIFY(!log.following());
    log.followTail();
    QVERIFY(log.following());
    for (int i = 0; i < 2100; ++i)
      log.appendEntry(QString("Event %1").arg(i));
    QCOMPARE(log.document()->blockCount(), 2000);
    QVERIFY(log.following());
    QVERIFY(log.toPlainText().endsWith("Event 2099"));
    QVERIFY(!log.toPlainText().contains("Event 99\n"));
    log.verticalScrollBar()->setValue(400);
    const auto firstVisible = log.cursorForPosition(QPoint(4, 4)).block().text();
    for (int i = 0; i < 100; ++i)
      log.appendEntry(QString("Later %1").arg(i));
    QCOMPARE(log.cursorForPosition(QPoint(4, 4)).block().text(), firstVisible);
    QVERIFY(!log.following());
  }
  void diagnosticLogKeepsGrowing() {
    MonitorWindow window(true);
    window.show();
    auto *transport = window.findChild<BleTransport *>();
    auto *log = window.findChild<LiveLog *>("eventLog");
    QVERIFY(transport && log);
    for (int i = 0; i < 80; ++i)
      emit transport->packet(QString("test %1").arg(i), true);
    auto *pages = window.findChild<QStackedWidget *>();
    pages->setCurrentIndex(2);
    QTRY_VERIFY(log->toPlainText().endsWith("RX test 79"));
    QVERIFY(log->toPlainText().contains("RX test 0"));
    QVERIFY(log->following());
    window.grab().save("diagnostic-log.png");
    log->verticalScrollBar()->setValue(0);
    emit transport->packet("newest", false);
    QCOMPARE(log->verticalScrollBar()->value(), 0);
    auto *follow = window.findChild<QPushButton *>("logFollow");
    QVERIFY(follow->isEnabled());
    follow->click();
    QVERIFY(log->following());
    QVERIFY(!follow->isEnabled());
  }
  void diagnosticTableUpdatesInPlace() {
    MonitorWindow window(true);
    window.show();
    window.findChild<QButtonGroup *>()->button(2)->click();
    window.findChild<QTabWidget *>("diagnosticTabs")->setCurrentIndex(1);
    auto *table = window.findChild<QTableWidget *>("diagnosticState");
    QVERIFY(table);
    QCOMPARE(table->columnCount(), 2);
    QCOMPARE(table->horizontalHeaderItem(0)->text(), QString("Параметр"));
    QCOMPARE(table->editTriggers(), QAbstractItemView::NoEditTriggers);
    auto cell = [table](const QString &key) -> QTableWidgetItem * {
      for (int row = 0; row < table->rowCount(); ++row) {
        auto *item = table->item(row, 1);
        if (item && item->data(Qt::UserRole).toString() == key)
          return item;
      }
      return nullptr;
    };
    auto *fresh = cell("fresh");
    QVERIFY(fresh && cell("main_age_ms") && cell("source_raw"));
    QCOMPARE(fresh->text(), QString("Нет"));
    QCOMPARE(cell("main_age_ms")->text(), QString("—"));
    QCOMPARE(cell("source_raw")->text(), QString("—"));
    table->selectRow(fresh->row());
    table->verticalScrollBar()->setValue(10);
    const auto scroll = table->verticalScrollBar()->value();
    const auto selected = table->selectedItems().first();
    window.loadDemo();
    QCOMPARE(cell("fresh"), fresh);
    QCOMPARE(fresh->text(), QString("Да"));
    QCOMPARE(cell("main_age_ms")->text(), QString("0.1 с"));
    QCOMPARE(cell("source_raw")->text(), QString("0x0"));
    QCOMPARE(table->selectedItems().first(), selected);
    QCOMPARE(table->verticalScrollBar()->value(), scroll);
    auto *copy = window.findChild<QPushButton *>("diagnosticCopy");
    QCOMPARE(copy->text(), QString("Скопировать JSON"));
    copy->click();
    const auto copied =
        QJsonDocument::fromJson(QApplication::clipboard()->text().toUtf8()).object();
    QVERIFY(copied["fresh"].toBool());
    QCOMPARE(copied["main_age_ms"].toInt(), 100);
    window.findChild<QButtonGroup *>()->button(2)->click();
    table->verticalScrollBar()->setValue(0);
    window.grab().save("diagnostic-table.png");
  }
  void monitorPresentationCachesModelsAndUnchangedStyles() {
    QTemporaryDir data;
    qputenv("ALLPOWERS_DATA_DIR", data.path().toUtf8());
    const auto restore = qScopeGuard([this] { qputenv("ALLPOWERS_DATA_DIR", temp.path().toUtf8()); });
    auto *transport = new PresentationTransport;
    MonitorWindow window(false, nullptr, transport, new PresentationHistoryWorker);
    window.show();
    emit transport->stateChanged();
    auto *pages = window.findChild<QStackedWidget *>();
    pages->setCurrentIndex(0);
    auto *charge = window.findChild<QLabel *>("chargeValue");
    auto *chart = window.historyChart();
    HistoryPoint first;
    first.address = transport->station;
    first.session = "presentation";
    first.wall = QDateTime::currentSecsSinceEpoch() - 2;
    first.tick = 1;
    first.data.fresh = true;
    first.data.known = 7;
    first.data.soc = 40;
    auto second = first;
    ++second.wall; ++second.tick;
    HistoryPoints rows{first, second};
    emit transport->historyReady(rows);
    ap_snapshot value{};
    value.known = 383; value.fresh = true; value.main_seen = true;
    value.soc = 40; value.main_age_ms = 100;
    emit transport->snapshot(value);
    QTRY_COMPARE(charge->text(), QString("40%"));
    QTRY_COMPARE(chart->sourcePoints().size(), 2);
    const auto *originalData = chart->sourcePoints().constData();
    // A burst updates the merged/chart model once at the next event-loop turn.
    for (int i = 41; i <= 80; ++i) {
      rows[1].data.soc = i;
      emit transport->historyReady(rows);
      value.soc = i;
      emit transport->snapshot(value);
    }
    QCOMPARE(chart->sourcePoints().constData(), originalData);
    QTRY_COMPARE(chart->sourcePoints().last().data.soc, quint32(80));
    QTRY_COMPARE(charge->text(), QString("80%"));
    const auto *cachedData = chart->sourcePoints().constData();
    QCoreApplication::processEvents();
    StyleChangeCounter styles;
    for (auto *label : window.findChildren<QLabel *>())
      label->installEventFilter(&styles);
    for (int i = 0; i < 100; ++i) {
      value.valid_frames = i;
      value.main_age_ms = 100 + i; // Refresh freshness text while visual styles stay unchanged.
      emit transport->snapshot(value);
      emit transport->stateChanged();
    }
    QCoreApplication::processEvents();
    QCOMPARE(chart->sourcePoints().constData(), cachedData);
    QCOMPARE(styles.changes, 0);
    QCOMPARE(window.diagnostics()["valid_frames"].toInt(), 99);
    // A hidden chart must expose the newest data without selecting History.
    pages->setCurrentIndex(2);
    rows.append(second);
    rows.last().wall += 1; rows.last().tick += 1;
    rows.last().data.soc = 91;
    emit transport->historyReady(rows);
    value.soc = 91;
    emit transport->snapshot(value);
    QTRY_COMPARE(chart->sourcePoints().size(), 3);
    QCOMPARE(chart->sourcePoints().last().data.soc, quint32(91));
    QCOMPARE(charge->text(), QString("80%"));
    pages->setCurrentIndex(0);
    QCOMPARE(charge->text(), QString("91%"));
    // Showing the window likewise catches up its intentionally lazy labels.
    window.hide(); value.soc = 92;
    emit transport->snapshot(value);
    QCoreApplication::processEvents();
    QCOMPARE(charge->text(), QString("91%"));
    window.show();
    QCOMPARE(charge->text(), QString("92%"));
    auto *log = window.findChild<LiveLog *>("eventLog");
    QCOMPARE(log->toPlainText().count("connected"), 1);
    transport->station = "02:00:00:00:00:02";
    emit transport->stateChanged();
    QCOMPARE(log->toPlainText().count("connected"), 2);
    emit transport->packet("duplicate packet", true);
    emit transport->packet("duplicate packet", true);
    QCOMPARE(log->toPlainText().count("RX duplicate packet"), 2);
  }
  void monitorAgeFormattingBoundariesStayFresh() {
    QTemporaryDir data;
    qputenv("ALLPOWERS_DATA_DIR", data.path().toUtf8());
    const auto restore = qScopeGuard([this] { qputenv("ALLPOWERS_DATA_DIR", temp.path().toUtf8()); });
    auto *transport = new PresentationTransport;
    MonitorWindow window(false, nullptr, transport, new PresentationHistoryWorker);
    window.show();
    auto *pages = window.findChild<QStackedWidget *>();
    auto *tabs = window.findChild<QTabWidget *>("diagnosticTabs");
    auto *table = window.findChild<QTableWidget *>("diagnosticState");
    auto cell = [&](const QString &key) -> QTableWidgetItem * {
      for (int row = 0; row < table->rowCount(); ++row) {
        auto *item = table->item(row, 1);
        if (item && item->data(Qt::UserRole) == key)
          return item;
      }
      return nullptr;
    };
    ap_snapshot value{};
    value.fresh = value.main_seen = value.settings_seen = true;
    for (quint32 age : {149u, 150u, 151u, 249u, 250u, 251u}) {
      pages->setCurrentIndex(0);
      value.main_age_ms = value.settings_age_ms = age;
      emit transport->snapshot(value);
      const auto expected = QCoreApplication::translate("Allpowers", "Data fresh · updated %1 s ago")
                                .arg(age / 1000., 0, 'f', 1);
      auto hasFreshness = [&] {
        for (auto *label : window.findChildren<QLabel *>())
          if (label->text() == expected)
            return true;
        return false;
      };
      QTRY_VERIFY(hasFreshness());
      pages->setCurrentIndex(2);
      tabs->setCurrentIndex(1);
      const auto display = QString::number(age / 1000., 'f', 1) +
                           QCoreApplication::translate("Allpowers", " s");
      QVERIFY(cell("main_age_ms") && cell("settings_age_ms"));
      QCOMPARE(cell("main_age_ms")->text(), display);
      QCOMPARE(cell("settings_age_ms")->text(), display);
      qInfo() << "Age formatting" << age << display;
    }
    for (double ms : {.1449, .145, .1451, .1499, .15, .1501, .1549, .155, .1551})
      qInfo() << "Render formatting" << ms << QString::number(ms, 'f', 2);
  }
  void monitorDiagnosticsFollowVisibleTabAndCopyLiveJson() {
    QTemporaryDir data;
    qputenv("ALLPOWERS_DATA_DIR", data.path().toUtf8());
    const auto restore = qScopeGuard([this] { qputenv("ALLPOWERS_DATA_DIR", temp.path().toUtf8()); });
    auto *transport = new PresentationTransport;
    transport->fields["usb_diagnostics"] = QJsonObject{{"synthetic counter", "first"}};
    MonitorWindow window(false, nullptr, transport, new PresentationHistoryWorker);
    window.show();
    auto *pages = window.findChild<QStackedWidget *>();
    auto *tabs = window.findChild<QTabWidget *>("diagnosticTabs");
    auto *table = window.findChild<QTableWidget *>("diagnosticState");
    auto cell = [&]() -> QTableWidgetItem * {
      for (int row = 0; row < table->rowCount(); ++row) {
        auto *item = table->item(row, 1);
        if (item && item->data(Qt::UserRole) == "usb_detail:synthetic counter")
          return item;
      }
      return nullptr;
    };
    pages->setCurrentIndex(0);
    emit transport->stateChanged();
    QCoreApplication::processEvents();
    QVERIFY(!cell());
    pages->setCurrentIndex(2);
    tabs->setCurrentIndex(1);
    QVERIFY(cell());
    auto *counter = cell();
    QCOMPARE(counter->text(), QString("first"));
    table->selectRow(counter->row());
    const auto *selected = table->selectedItems().first();
    const auto rowCount = table->rowCount();
    tabs->setCurrentIndex(0);
    transport->fields["usb_diagnostics"] = QJsonObject{{"synthetic counter", "second"}};
    emit transport->stateChanged();
    QCoreApplication::processEvents();
    QCOMPARE(counter->text(), QString("first"));
    tabs->setCurrentIndex(1);
    QCOMPARE(counter->text(), QString("second"));
    QCOMPARE(cell(), counter);
    QCOMPARE(table->rowCount(), rowCount);
    QCOMPARE(table->selectedItems().first(), selected);
    transport->fields["usb_diagnostics"] = QJsonObject{{"synthetic counter", "newest"}};
    window.findChild<QPushButton *>("diagnosticCopy")->click();
    const auto copied = QJsonDocument::fromJson(QApplication::clipboard()->text().toUtf8()).object();
    QCOMPARE(copied["usb_diagnostics"].toObject()["synthetic counter"].toString(), QString("newest"));
  }
  void nativeControlsAndChart() {
    MonitorWindow window(true);
    window.resize(1120, 820);
    window.show();
    window.loadDemo();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto *connect = window.findChild<QPushButton *>("primary");
    QVERIFY(connect);
    QVERIFY(!connect->isEnabled());
    QVERIFY(!connect->toolTip().isEmpty());
    auto *chart = window.historyChart();
    QVERIFY(chart->following());
    HistoryPoints full;
    auto now = QDateTime::currentSecsSinceEpoch();
    for (int i = 0; i < 6480; ++i) {
      HistoryPoint p;
      p.address = "test";
      p.session = "benchmark";
      p.wall = i < 2880 ? now - (2880 - i) * 60 - 3600 : now - 3599 + i - 2880;
      p.tick = p.wall;
      p.stride = i < 2880 ? 60 : 1;
      p.data.fresh = 1;
      p.data.known = 383;
      p.data.soc = quint32(50 + i % 50);
      p.data.input_w = quint32(i % 300);
      p.data.output_w = quint32(i % 2000);
      full.append(p);
    }
    chart->setPoints(full, now);
    chart->setHorizon(172800);
    QImage image(chart->size(), QImage::Format_ARGB32_Premultiplied);
    double worst = 0;
    QList<double> timings;
    for (int i = 0; i < 30; ++i) {
      chart->render(&image);
      worst = qMax(worst, chart->renderMs());
      timings.append(chart->renderMs());
    }
    std::sort(timings.begin(), timings.end());
    qInfo() << "Chart (6480 samples): median" << timings[15] << "ms; p95" << timings[28]
            << "ms; cold worst" << worst << "ms; vertices:" << chart->vertices();
    QList<double> redrawn;
    for (int i = 0; i < 20; ++i) {
      chart->setHorizon(172800 - i * 100);
      chart->render(&image);
      redrawn.append(chart->renderMs());
    }
    std::sort(redrawn.begin(), redrawn.end());
    qInfo() << "Full chart redraw: median" << redrawn[10] << "ms; p95" << redrawn[18] << "ms; max"
            << redrawn.last() << "ms";
    QFile benchmark("render-benchmark.json");
    if (benchmark.open(QIODevice::WriteOnly))
      benchmark.write(QJsonDocument(QJsonObject{{"samples", 6480},
                                                {"cached_median_ms", timings[15]},
                                                {"cached_p95_ms", timings[28]},
                                                {"full_median_ms", redrawn[10]},
                                                {"full_p95_ms", redrawn[18]},
                                                {"full_max_ms", redrawn.last()}})
                          .toJson());
    QVERIFY(chart->vertices() <= chart->width() * 12);
    QVERIFY(worst < 250);
    QPointF center = chart->rect().center();
    QWheelEvent wheel(center, chart->mapToGlobal(center.toPoint()), QPoint(), QPoint(0, 120),
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(chart, &wheel);
    QVERIFY(!chart->following());
    chart->followLive();
    QVERIFY(chart->following());
  }
};
int main(int argc, char **argv) {
  QApplication app(argc, argv);
  UiLanguage language("ru");
  MonitorTests tests;
  return QTest::qExec(&tests, argc, argv);
}
#include "monitor_test.moc"
