#include "consoleDock.h"
#include "comboPopupFilter.h"
#include "solveProgress.h"
#include "appState.h"
#include "surfaceInput.h"
#include "demFootprint.h"
#include "mapBridge.h"
#include "pointInitializationInput.h"
#include "weatherModelInput.h"
#include <QWebChannel>
#include <QWebEngineView>
#include <QtTest>
#include <QScopeGuard>
#include <QSemaphore>
#include <cpl_vsi.h>
#include <ogrsf_frmts.h>

class GuiTest : public QObject {
  Q_OBJECT

  QMainWindow window;
  Ui::MainWindow ui;
  MapBridge bridge;
  AppState &state = AppState::instance();

  void setupRuns(MapBridge &map, const QTemporaryDir &dir) {
    QVERIFY(dir.isValid());
    QStringList files;
    // The two UTC hours both display as 01:00 in Denver on this date.
    for (const auto &hour : {"08", "07"}) {
      const QString path = dir.filePath(QString("run %1.fgbz").arg(hour));
      const QByteArray name = "/vsizip/{" + path.toUtf8() + "}/wind_legend.json";
      auto *stream = VSIFOpenL(name.constData(), "wb");
      QVERIFY(stream);
      const QByteArray json = QString(R"({"weatherModel":"HRRR",
        "validTimeUtc":"2025-11-02T%1:00:00Z"})").arg(hour).toUtf8();
      const auto written = VSIFWriteL(json.data(), 1, json.size(), stream);
      QCOMPARE(VSIFCloseL(stream), 0);
      QCOMPARE(written, size_t(json.size()));
      files.append(path);
    }

    map.setTimeZone("America/Denver");
    map.setRuns(files, "mph", {dir.filePath("late.fgbz"),
                               dir.filePath("early.fgbz")});
  }

private slots:
    void consoleDock()
    {
        auto *dock = setupConsoleDock(&ui);
        window.show();
        QVERIFY(dock->isVisible());
        QCOMPARE(ui.MapSplitter->count(), 2);
        QCOMPARE(ui.MapSplitter->widget(1), ui.mapPanelWidget);
        auto *host = qobject_cast<QMainWindow *>(ui.MapSplitter->widget(0));
        QVERIFY(host);
        QVERIFY(!host->isWindow());
        QCOMPARE(host->centralWidget(), ui.InputsSplitter);
        QCOMPARE(host->dockWidgetArea(dock), Qt::BottomDockWidgetArea);

        ui.consoleTextEdit->append("first");
        dock->setFloating(true);
        QVERIFY(dock->isFloating());
        QVERIFY(dock->close());
        QVERIFY(!ui.enableConsoleOutputAction->isChecked());
        ui.consoleTextEdit->append("second");
        ui.enableConsoleOutputAction->trigger();
        QVERIFY(dock->isVisible());
        QVERIFY(dock->isFloating());
        dock->setFloating(false);
        QVERIFY(!dock->isFloating());
        QCOMPARE(ui.consoleTextEdit->toPlainText(), QStringLiteral("first\nsecond"));
        ui.enableConsoleOutputAction->trigger();
        QVERIFY(dock->isHidden());
    }

    void comboPopupPlacement()
    {
        QComboBox combo;
        combo.addItems({"One", "Two"});
        combo.move(100, 100);
        combo.show();
        combo.showPopup();
        QWidget *popup = combo.view()->window();
        ComboPopupFilter filter;
        qApp->installEventFilter(&filter);
        QShowEvent show;
        const QRect original = popup->geometry();
        QApplication::sendEvent(popup, &show);
        QCOMPARE(popup->geometry(), original);

        const QRect area = combo.screen()->availableGeometry();
        popup->move(area.right() + 100, area.top());
        QVERIFY(!combo.screen()->geometry().intersects(popup->geometry()));
        QApplication::sendEvent(popup, &show);
        QCOMPARE(popup->pos(), combo.mapToGlobal(QPoint(0, combo.height())));
        combo.hidePopup();
    }

  void initTestCase() {
    QCOMPARE(NinjaInit("", nullptr), NINJA_SUCCESS);
    ui.setupUi(&window);
    state.setUi(&ui);
    ui.timeZoneComboBox->clear();
    ui.timeZoneComboBox->addItems({"America/Denver", "UTC"});
    state.isSurfaceInputValid = true;
  }

  void solveProgress()
  {
      SolveProgress progress;
      progress.reset(1);
      QCOMPARE(progress.update(0, 100), 99);
      progress.reset(2);
      QCOMPARE(progress.update(0, 150), 50);
      QCOMPARE(progress.update(0, 90), -1);
      QCOMPARE(progress.update(1, 99), 99);
      QCOMPARE(progress.update(1, 100), 99);
      progress.reset();
      QCOMPARE(progress.update(0, 100), -1);
  }

  void solverMessages()
  {
      SolveProgress progress;
      progress.reset(1);
      QVERIFY(!SolveProgress::parse("Run 0: (refineMesh) 99% complete..."));
      QVERIFY(!SolveProgress::parse("Run 0: (moveDynamicMesh) 100% complete..."));
      QVERIFY(!SolveProgress::parse("Run 0: (solver) bad% complete..."));
      const auto foam = SolveProgress::parse("Run 0: (solver) 42% complete...");
      QVERIFY(foam);
      QCOMPARE(progress.update(foam->run, foam->percent), 42);
      const auto mass = SolveProgress::parse("Run 0: Solver: 100% complete");
      QVERIFY(mass);
      QCOMPARE(progress.update(mass->run, mass->percent), 99);
      const auto matching = SolveProgress::parse("Run 2: Solver (matching): 85% complete");
      QVERIFY(matching);
      QCOMPARE(matching->run, 2);
      QCOMPARE(matching->percent, 85);
  }

  void solveCompletion()
  {
      SolveProgress progress;
      for(int result : {0, NINJA_E_OTHER, NINJA_E_CANCELLED, 1})
      {
          for(bool canceled : {false, true})
          {
              progress.reset(1);
              QCOMPARE(progress.update(0, 100), 99);
              QCOMPARE(progress.finish(result, canceled), result == 1 && !canceled);
              QCOMPARE(progress.update(0, 100), -1);
          }
      }
  }

  void surfaceDownload() {
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto destination = dir.filePath("chosen.tif");
    auto release = std::make_shared<QSemaphore>();
    auto started = std::make_shared<QSemaphore>();
    auto paths = std::make_shared<QStringList>();
    SurfaceInput surface(&ui, &bridge, nullptr,
        [release, started, paths](QVector<double>, std::string, const QString &path) {
          paths->append(path);
          const bool first = paths->size() == 1;
          started->release();
          if (first) {
            release->tryAcquire(1, 5000);
            return QString("Discarded error");
          }
          return QFile::copy(qEnvironmentVariable("WINDNINJA_DATA") + "/hi.tif", path)
                     ? QString() : QString("Cannot copy fixture");
        });
    ui.elevationFileTypeComboBox->setCurrentIndex(1);
    ui.boundingBoxNorthLineEdit->setText("47");
    ui.boundingBoxSouthLineEdit->setText("46");
    ui.boundingBoxWestLineEdit->setText("-114");
    ui.boundingBoxEastLineEdit->setText("-113");

    QTimer timer;
    const auto invalidPath = dir.filePath(".tif");
    bool warned = false;
    bool cancel = true;
    bool replace = false;
    int prompts = 0;
    bool responsive = false;
    auto *pool = QThreadPool::globalInstance();
    const int previousLimit = pool->maxThreadCount();
    pool->setMaxThreadCount(2);
    const auto restore = qScopeGuard([&] { pool->setMaxThreadCount(previousLimit); });
    connect(&timer, &QTimer::timeout, &surface, [&] {
      auto *modal = QApplication::activeModalWidget();
      if (auto *dialog = qobject_cast<QFileDialog *>(modal)) {
        if ((!warned || replace) && !started->tryAcquire())
          return;
        if (cancel) {
          dialog->reject();
          return;
        }
        auto *edit = dialog->findChild<QLineEdit *>("fileNameEdit");
        QVERIFY(edit);
        edit->setText(warned ? destination : invalidPath);
        QMetaObject::invokeMethod(dialog, "accept");
      } else if (auto *box = qobject_cast<QMessageBox *>(modal)) {
        if (box->windowTitle() == "Invalid file name") {
          warned = true;
          box->accept();
          return;
        }
        ++prompts;
        QCOMPARE(box->windowTitle(), QString("Replace file"));
        if (replace) {
          // Hold the only worker until the GUI processes the next event.
          pool->setMaxThreadCount(1);
          pool->start([release] { release->tryAcquire(1, 5000); });
          QTimer::singleShot(0, &surface, [&] {
            auto *progress = window.findChild<QProgressDialog *>();
            responsive = progress && progress->isVisible() &&
                         progress->labelText() == "Saving DEM file..." &&
                         QFileInfo(destination).size() == 4;
            release->release();
          });
        }
        box->button(replace ? QMessageBox::Yes : QMessageBox::No)->click();
      }
    });
    timer.start(10);
    ui.surfaceInputDownloadButton->click();
    QVERIFY(ui.surfaceInputDownloadButton->isEnabled());
    cancel = false;
    ui.surfaceInputDownloadButton->click();
    QVERIFY(warned);
    QVERIFY(!QFile::exists(invalidPath));
    // Create the destination after Save As closes, before processing completion.
    QFile other(destination);
    QVERIFY(other.open(QIODevice::NewOnly | QIODevice::WriteOnly));
    QCOMPARE(other.write("keep"), 4);
    other.close();
    release->release();
    QTRY_VERIFY(ui.surfaceInputDownloadButton->isEnabled());
    QVERIFY(!QFile::exists(invalidPath));
    QCOMPARE(prompts, 1);
    QVERIFY(other.open(QIODevice::ReadOnly));
    QCOMPARE(other.readAll(), QByteArray("keep"));
    other.close();

    replace = true;
    ui.surfaceInputDownloadButton->click();
    QTRY_VERIFY(ui.surfaceInputDownloadButton->isEnabled());
    QCOMPARE(prompts, 2);
    QVERIFY(responsive);
    QCOMPARE(ui.elevationInputFileLineEdit->property("fullpath").toString(), destination);
    QCOMPARE(paths->size(), 3);
    for (const auto &path : *paths)
      QTRY_VERIFY(!QFileInfo(path).dir().exists());
  }

  void mapPreferences() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    MapBridge first;
    QVERIFY(first.preferences().isEmpty());
    QVariantMap values{{"basemap", "none"}, {"terrain", true}, {"scale", 1.25}};
    first.savePreferences(values);
    QTRY_COMPARE(MapBridge().preferences(), values);
    values["terrain"] = false;
    first.savePreferences(values);
    first.flushPreferences();
    QCOMPARE(MapBridge().preferences(), values);
  }

  void preferenceShutdown() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    QFile source(":/map/index.html");
    QVERIFY(source.open(QIODevice::ReadOnly));
    QString html = QString::fromUtf8(source.readAll());
    const int startup = html.indexOf("<script id=\"startMap\">");
    QVERIFY(startup > 0);
    html.truncate(startup);
    html += R"JS(<script>
      new QWebChannel(qt.webChannelTransport, channel => {
        const bridge = channel.objects.bridge;
        window.channelForTest = bridge;
        initializeMapView({
          fitBounds(bounds, options) {
            document.title = [element('basemap').value, element('terrain').checked, options.pitch].join('/');
          }
        }, bridge);
      });
    </script></body></html>)JS";
    for (int session = 0; session < 2; ++session) {
      MapBridge bridge;
      if (!session)
        bridge.savePreferences({{"terrain", true}});
      QWebChannel channel;
      channel.registerObject("bridge", &bridge);
      QWebEngineView view;
      view.page()->setWebChannel(&channel);
      view.setHtml(html, QUrl("qrc:///map/index.html"));
      QTRY_COMPARE(view.title(), session ? QString("none/false/0") : QString("streets/true/0"));
      if (session)
        break;
      QSignalSpy finished(&bridge, &MapBridge::preferencesFinished);
      // Request shutdown without waiting for WebChannel.
      view.page()->runJavaScript(R"JS(
        element('terrain').checked = false;
        element('terrain').dispatchEvent(new Event('change'));
        element('basemap').value = 'none';
        element('basemap').dispatchEvent(new Event('change'));
        // Simulate a stale WebChannel update queued before the final browser snapshot.
        channelForTest.savePreferences({basemap: 'streets'});
      )JS");
      bridge.finishPreferences(view.page());
      QTRY_COMPARE(finished.size(), 1);
      bridge.savePreferences({{"basemap", "streets"}});
      QCOMPARE(bridge.preferences()["basemap"].toString(), QString("none"));
    }
  }

  void cleanupTestCase() {
    state.setUi(nullptr);
    NinjaFinalize(nullptr);
  }

  void previousRuns()
  {
      QTemporaryDir dir;
      QVERIFY(dir.isValid());
      MapBridge map;
      QSignalSpy ready(&map, &MapBridge::runsAvailable);
      const auto archive = [](const QString &path, const QByteArray &json, double west = -114.0)
      {
          const auto driver = GetGDALDriverManager()->GetDriverByName("FlatGeobuf");
          QVERIFY(driver);
          const auto member = "/vsizip/{" + path.toUtf8() + "}/wind.fgb";
          std::unique_ptr<GDALDataset> data(driver->Create(member.constData(), 0, 0, 0, GDT_Unknown, nullptr));
          QVERIFY(data);
          OGRSpatialReference crs;
          QCOMPARE(crs.importFromEPSG(4326), OGRERR_NONE);
          auto *layer = data->CreateLayer("wind", &crs, wkbLineString, nullptr);
          QVERIFY(layer);
          {
              OGRLineString line;
              line.addPoint(west, 46);
              line.addPoint(west + 1, 47);
              OGRFeature feature(layer->GetLayerDefn());
              QCOMPARE(feature.SetGeometry(&line), OGRERR_NONE);
              QCOMPARE(layer->CreateFeature(&feature), OGRERR_NONE);
          }
          data.reset();
          auto *stream = VSIFOpenL(("/vsizip/{" + path.toUtf8() + "}/wind_legend.json").constData(), "wb");
          QVERIFY(stream);
          QCOMPARE(VSIFWriteL(json.data(), 1, json.size(), stream), size_t(json.size()));
          QCOMPARE(VSIFCloseL(stream), 0);
      };
      const auto raw = dir.filePath("HRRR-11-02-2025_0100.fgbz");
      const auto wind = dir.filePath("hill_11-02-2025_0100_100m.fgbz");
      const auto point = dir.filePath("hill_point_11-02-2025_0100_100m.fgbz");
      const auto domain = dir.filePath("ridge_point_270_10_100m.fgbz");
      const QByteArray weather = R"({"weatherModel":"HRRR","validTimeUtc":"2025-11-02T08:00:00Z"})";
      archive(raw, weather);
      archive(wind, weather);
      archive(point, R"({"validTimeUtc":"2025-11-02T07:00:00Z"})");
      archive(domain, "{}");
      archive(dir.filePath("other.fgbz"), R"({"weatherModel":"HRRR","validTimeUtc":"2025-11-02T07:00:00Z"})");
      for(const auto &selection : {QStringList{raw}, QStringList{wind}, QStringList{raw, wind}})
      {
          map.loadPreviousRuns(QStringList{domain, point} + selection);
          const auto batch = ready.takeFirst().first().toList();
          QCOMPARE(batch.size(), 3);
          QVERIFY(batch[0].toMap()["label"].toString().startsWith("Point\n11-02-2025 07:00"));
          QVERIFY(!batch[0].toMap().contains("modelUrl"));
          QCOMPARE(batch[1].toMap()["url"].toUrl(), QUrl::fromLocalFile(wind));
          QCOMPARE(batch[1].toMap()["modelUrl"].toUrl(), QUrl::fromLocalFile(raw));
          QCOMPARE(batch[2].toMap()["label"].toString(), QString("Domain average\nridge_point_270_10_100m"));
          QVERIFY(!batch[2].toMap().contains("modelUrl"));
      }
      const auto untimed = dir.filePath("ridge.v2_point_100m.fgbz");
      archive(untimed, "{}");
      map.loadPreviousRuns({untimed});
      const auto pointRun = ready.takeFirst().first().toList().first().toMap();
      QCOMPARE(pointRun["label"].toString(), QString("Point\nridge.v2_point_100m"));
      QCOMPARE(pointRun["name"].toString(), QString("ridge.v2_point_100m.fgbz"));

      const QStringList domains{"ridge_270_10_11-02-2025_0100_100m.fgbz", "ridge_090_20_11-02-2025_0100_100m.fgbz"};
      QStringList paths;
      for(const auto &name : domains)
      {
          paths.append(dir.filePath(name));
          archive(paths.last(), R"({"validTimeUtc":"2025-11-02T07:00:00Z"})");
      }
      map.setRuns(paths);
      const auto batch = ready.takeFirst().first().toList();
      QCOMPARE(batch.size(), domains.size());
      for(int i = 0; i < domains.size(); ++i)
          QVERIFY(batch[i].toMap()["label"].toString().startsWith("Domain average\n" + domains[i].chopped(5) + "\n11-02-2025 07:00"));
      const auto distant = dir.filePath("distant_11-02-2025_0100_100m.fgbz");
      archive(distant, weather, -105);
      map.loadPreviousRuns({distant});
      QVERIFY(!ready.takeFirst().first().toList().first().toMap().contains("modelUrl"));
      map.loadPreviousRuns({raw, distant});
      const auto separate = ready.takeFirst().first().toList();
      QCOMPARE(separate.size(), 2);
      QCOMPARE(separate.first().toMap()["url"].toUrl(), QUrl::fromLocalFile(wind));
      QCOMPARE(separate.first().toMap()["modelUrl"].toUrl(), QUrl::fromLocalFile(raw));
      QVERIFY(!separate.last().toMap().contains("modelUrl"));
      archive(dir.filePath("second.fgbz"), weather);
      map.loadPreviousRuns({raw});
      const auto standalone = ready.takeFirst().first().toList().first().toMap();
      QCOMPARE(standalone["url"].toUrl(), QUrl::fromLocalFile(raw));
      QVERIFY(!standalone.contains("modelUrl"));
  }

  void timestepMetadata() {
    QTemporaryDir dir;
    MapBridge map;
    QSignalSpy runs(&map, &MapBridge::runsAvailable);
    QSignalSpy labels(&map, &MapBridge::runLabelsChanged);
    setupRuns(map, dir);
    QCOMPARE(runs.size(), 1);
    const auto batch = runs.takeFirst().first().toList();
    QCOMPARE(batch.size(), 2);
    const auto first = batch.first().toMap();
    QCOMPARE(first["name"].toString(), QString("run 07.fgbz"));
    QVERIFY(first["url"].toString().endsWith("run%2007.fgbz"));
    QVERIFY(first["modelUrl"].toString().endsWith("early.fgbz"));
    QCOMPARE(first["units"].toString(), QString("mph"));
    const auto second = batch.last().toMap();
    QVERIFY(second["modelUrl"].toString().endsWith("late.fgbz"));
    for (const auto &item : batch)
      QVERIFY(item.toMap()["label"].toString().startsWith("HRRR\n11-02-2025 01:00"));
    QVERIFY(first["label"].toString().endsWith("(11-02-2025 07:00 UTC)"));
    QVERIFY(second["label"].toString().endsWith("(11-02-2025 08:00 UTC)"));

    QSignalSpy zoneChanges(&map, &MapBridge::timeZoneChanged);
    QCOMPARE(map.property("timeZoneId").toString(), QString("America/Denver"));
    map.setTimeZone("");
    QVERIFY(zoneChanges.isEmpty());
    QVERIFY(labels.isEmpty());
    map.setTimeZone("UTC");
    QCOMPARE(zoneChanges.size(), 1);
    QCOMPARE(map.property("timeZoneId").toString(), QString("UTC"));
    QCOMPARE(labels.size(), 1);
    const auto updated = labels.first().first().toStringList();
    QCOMPARE(updated.size(), 2);
    QVERIFY(updated.first().startsWith("HRRR\n11-02-2025 07:00"));
    QVERIFY(runs.isEmpty());
    map.ready();
    QCOMPARE(runs.size(), 1);
    QCOMPARE(runs.first().first().toList().first().toMap()["label"].toString(),
             updated.first());
  }

  void timestepPicker() {
    QTemporaryDir dir;
    MapBridge map;
    setupRuns(map, dir);
    QWebChannel channel;
    channel.registerObject("bridge", &map);
    QWebEngineView view;
    view.page()->setWebChannel(&channel);
    QSignalSpy crashed(view.page(), &QWebEnginePage::renderProcessTerminated);
    QSignalSpy ready(&map, &MapBridge::runsAvailable);
    QFile source(":/map/index.html");
    QVERIFY(source.open(QIODevice::ReadOnly));
    QString html = QString::fromUtf8(source.readAll());
    // Keep the packaged DOM, styles, scripts and WebChannel. Supply only the
    // map callbacks so this exercises the real browser without WebGL or tiles.
    const int startup = html.indexOf("<script id=\"startMap\">");
    QVERIFY(startup > 0);
    html.truncate(startup);
    html += R"JS(<script>
      function setupMapInputs() {}
      const picker = createRunPicker(run => {
        const labels = document.querySelectorAll('#runName, #runList button');
        for (const label of labels) {
          const time = label.querySelector('strong');
          const stamp = label.textContent.split('\n').pop();
          const utcStart = stamp.lastIndexOf(' (');
          if (!time || utcStart < 0 || !stamp.startsWith('11-02-2025 01:00 ') ||
              time.textContent !== stamp.slice(0, utcStart) ||
              getComputedStyle(label).fontWeight !== '400') {
            document.title = 'Incorrect timestep emphasis';
            return;
          }
        }
        element('counts').textContent = '12,345 cells';
        const height = element('map').clientHeight;
        statusText('Reading ' + 'long_station_run_'.repeat(8));
        element('stationStatus').textContent = '15 stations';
        const stable = height === element('map').clientHeight;
        statusText('');
        document.title = stable && height === element('map').clientHeight ? run.modelUrl : 'Map resized';
        picker.finish();
      });
      connectMap(picker, () => document.title = 'empty',
                 {setPaintProperty() {}, fire() {}}, () => {});
    </script></body></html>)JS";
    view.resize(430, 600);
    view.show();
    view.setHtml(html, QUrl("qrc:///map/index.html"));
    QTRY_COMPARE(ready.size(), 1);
    QTRY_VERIFY(view.title().endsWith("early.fgbz"));
    for (int i = 0; i < 4; ++i) {
      view.page()->runJavaScript(R"JS(
        document.getElementById('run').click();
        var list = document.getElementById('runList');
        if (!list.hidden && list.contains(document.activeElement))
          list.querySelector('button:not([aria-current])').click();
      )JS");
      QTRY_VERIFY(view.title().endsWith(i % 2 ? "early.fgbz" : "late.fgbz"));
    }
    map.setRuns({});
    QTRY_COMPARE(view.title(), QString("empty"));
    QVERIFY(crashed.isEmpty());
  }

  void domainSelection() {
    MapBridge map;
    QSignalSpy bounds(&map, &MapBridge::boundingBoxReceived);
    map.setDrawing(true);
    map.selectDomain(45, 49, -110, -115);
    map.selectDomain(49, 45, 181, -115);
    QVERIFY(bounds.isEmpty());
    QVERIFY(map.setup()["drawing"].toBool());
    map.selectDomain(49, 45, -110, -115);
    QCOMPARE(bounds.size(), 1);
    QCOMPARE(bounds.first(), QVariantList({49., 45., -110., -115.}));
    QCOMPARE(map.setup()["box"].toList(), QVariantList({-115., 45., -110., 49.}));
    QVERIFY(!map.setup()["drawing"].toBool());
    QVERIFY(map.setup()["editable"].toBool());
  }

  void demFootprintMeasurements() {
    double rotated[] = {100, 8, 6, 200, 6, -8};
    const auto grid = demFootprint(rotated, 1000, 500, 1);
    QCOMPARE(grid.sizeMeters, QSizeF(10000, 5000));
    QCOMPARE(grid.areaSquareMeters, 50000000.0);
    const std::array<double, 8> expected{8100, 6200, 11100, 2200, 3100, -3800, 100, 200};
    QVERIFY(grid.corners == expected);

    double skewed[] = {0, 4, 3, 0, 0, -4};
    const auto feet = demFootprint(skewed, 10, 20, 0.3048);
    QCOMPARE(feet.sizeMeters, QSizeF(12.192, 30.48));
    QCOMPARE(feet.areaSquareMeters, 3200 * 0.3048 * 0.3048);
  }

  void demPreview() {
    MapBridge map;
    QSignalSpy images(&map, &MapBridge::demReady);
    const QDir data(qEnvironmentVariable("WINDNINJA_DATA"));
    map.setDemFile(data.filePath("mackay_small.tif"));
    QVERIFY(images.isEmpty());
    map.requestDem();
    map.setDemFile(data.filePath("big_butte_small.tif"));
    // Both jobs may finish, but only the latest may update the map.
    QVERIFY(QThreadPool::globalInstance()->waitForDone(10000));
    QCoreApplication::processEvents();
    QTRY_COMPARE(images.size(), 1);
    const auto image = images.takeFirst().first().toMap();
    QCOMPARE(image["name"].toString(), QString("big_butte_small.tif"));
    const auto url = image["url"].toByteArray();
    QVERIFY(url.startsWith("data:image/png;base64,"));
    const auto png = QByteArray::fromBase64(url.mid(url.indexOf(',') + 1));
    QVERIFY(!QImage::fromData(png, "PNG").isNull());
    const auto corners = image["corners"].toList();
    QCOMPARE(corners.size(), 4);
    for (const auto &corner : corners)
      QCOMPARE(corner.toList().size(), 2);
    const auto nw = corners[0].toList();
    const auto ne = corners[1].toList();
    const auto se = corners[2].toList();
    const auto sw = corners[3].toList();
    QVERIFY(-180 < nw[0].toDouble() && nw[0].toDouble() < ne[0].toDouble());
    QVERIFY(ne[0].toDouble() < 0 && se[1].toDouble() > 0);
    QVERIFY(se[1].toDouble() < ne[1].toDouble() && ne[1].toDouble() < 90);
    QCOMPARE(sw[0], nw[0]);
    QCOMPARE(sw[1], se[1]);
    map.setDemFile({});
    QCOMPARE(images.size(), 1);
    QVERIFY(images.first().first().toMap().isEmpty());
  }

  void navigationIconScaling()
  {
      auto *solver = ui.treeWidget->topLevelItem(0);
      for(bool ready : {true, false})
      {
          ui.massSolverCheckBox->setChecked(ready);
          state.updateSolverMethodologyState();
          const auto icon = solver->icon(0);
          const QSize size(16, 16);
          for(qreal scale : {1.0, 1.25, 1.5, 1.75, 2.0, 2.5, 3.0, 4.0})
          {
              const auto pixels = icon.pixmap(size, scale);
              QCOMPARE(pixels.size(), size * scale);
              QCOMPARE(pixels.devicePixelRatio(), scale);
          }
      }
  }

  void momentumBeforePointInitialization()
  {
      PointInitializationInput point(&ui, &bridge);
      ui.momentumSolverCheckBox->click();
      ui.inputsStackedWidget->setCurrentWidget(ui.pointInitializationPage);
      QVERIFY(!ui.pointInitializationGroupBox->isEnabled());
      QVERIFY(!ui.pointInitializationGroupBox->isChecked());
      QVERIFY(!ui.pointSolverWarning->isHidden());
      QVERIFY(!ui.stationSource->isEnabled());

      ui.inputsStackedWidget->setCurrentWidget(ui.domainAveragePage);
      ui.momentumSolverCheckBox->click();
      ui.inputsStackedWidget->setCurrentWidget(ui.pointInitializationPage);
      QVERIFY(ui.pointInitializationGroupBox->isChecked());
      QVERIFY(ui.stationSource->isEnabled());
      ui.pointInitializationGroupBox->setChecked(false);
      ui.inputsStackedWidget->setCurrentWidget(ui.domainAveragePage);
  }

  void solverCompatibility()
  {
      PointInitializationInput point(&ui, &bridge);
      auto *inputs = ui.treeWidget->topLevelItem(1);
      auto *stability = inputs->child(2);
      auto *stations = inputs->child(3)->child(1);
      ui.treeWidget->itemDoubleClicked(stability, 0);
      ui.treeWidget->itemDoubleClicked(stations, 0);
      QVERIFY(ui.stabilityCheckBox->isChecked());
      QVERIFY(ui.pointInitializationGroupBox->isChecked());

      ui.momentumSolverCheckBox->click();
      ui.inputsStackedWidget->setCurrentWidget(ui.pointInitializationPage);
      QVERIFY(!ui.stabilityCheckBox->isEnabled());
      QVERIFY(!ui.pointInitializationGroupBox->isEnabled());
      QVERIFY(!ui.stabilitySolverWarning->isHidden());
      QVERIFY(!ui.pointSolverWarning->isHidden());
      QVERIFY(ui.stationSummary->isHidden());
      ui.treeWidget->itemDoubleClicked(stability, 0);
      ui.treeWidget->itemDoubleClicked(stations, 0);
      QVERIFY(!ui.stabilityCheckBox->isChecked());
      QVERIFY(!ui.pointInitializationGroupBox->isChecked());

      ui.momentumSolverCheckBox->click();
      QVERIFY(ui.stabilityCheckBox->isEnabled());
      QVERIFY(ui.pointInitializationGroupBox->isEnabled());
      QVERIFY(ui.stabilitySolverWarning->isHidden());
      QVERIFY(ui.pointSolverWarning->isHidden());
      QVERIFY(!ui.stationSummary->isHidden());
      ui.inputsStackedWidget->setCurrentWidget(ui.domainAveragePage);
  }

  void stationSelection() {
    PointInitializationInput point(&ui, &bridge);
    ui.domainAverageGroupBox->setChecked(true);
    ui.inputsStackedWidget->setCurrentWidget(ui.pointInitializationPage);
    QVERIFY(ui.domainAverageGroupBox->isChecked());
    QVERIFY(!ui.pointInitializationGroupBox->isChecked());

    ui.inputsStackedWidget->setCurrentWidget(ui.domainAveragePage);
    ui.domainAverageGroupBox->setChecked(false);
    ui.inputsStackedWidget->setCurrentWidget(ui.pointInitializationPage);
    QVERIFY(ui.pointInitializationGroupBox->isChecked());
    QVERIFY(ui.stationSource->isEnabled());
    QVERIFY(!bridge.stationSetup()["active"].toBool());
    const double corners[] = {-115, 49, -110, 49, -110, 45, -115, 45};
    bridge.setDemCorners(corners, QSizeF(3000, 2000));
    QCOMPARE(bridge.setup()["demMeters"].toList(), QVariantList({3000.0, 2000.0}));
    point.resetDomain();
    QVERIFY(bridge.stationSetup()["active"].toBool());
    const int rev = bridge.stationSetup()["revision"].toInt();
    const QVariantList rows{QVariantMap{{"id", "A"}, {"name", "Ridge"}},
                            QVariantMap{{"id", "B"}}};
    bridge.reportStations(rev, rows, true);
    bridge.chooseStations(rev, {"A"}, false);
    QCOMPARE(ui.stationTable->rowCount(), 1);
    QCOMPARE(ui.stationTable->item(0, 1)->text(), QString("Ridge"));
    QVERIFY(state.isPointInitializationValid);
    bridge.chooseStations(rev, {"A"}, false);
    QVERIFY(!state.isPointInitializationValid);
    ui.stationRectangle->click();
    bridge.chooseStations(rev, {"A", "B", "unknown"}, true);
    QCOMPARE(ui.stationTable->rowCount(), 2);
    QVERIFY(!ui.stationRectangle->isChecked());

    ui.pointInitializationGroupBox->setChecked(false);
    QVERIFY(!bridge.stationSetup()["active"].toBool());
    bridge.chooseStations(rev, {"B"}, false);
    QCOMPARE(ui.stationTable->rowCount(), 2);
    QVERIFY(!state.isPointInitializationValid);
    ui.inputsStackedWidget->setCurrentWidget(ui.domainAveragePage);
    ui.inputsStackedWidget->setCurrentWidget(ui.pointInitializationPage);
    QVERIFY(!ui.pointInitializationGroupBox->isChecked());
    QVERIFY(!state.isPointInitializationValid);
    ui.pointInitializationGroupBox->setChecked(true);
    QVERIFY(state.isPointInitializationValid);
    QVERIFY(bridge.stationSetup()["active"].toBool());
    ui.inputsStackedWidget->setCurrentWidget(ui.domainAveragePage);
    QVERIFY(!bridge.stationSetup()["active"].toBool());
    ui.inputsStackedWidget->setCurrentWidget(ui.pointInitializationPage);
    QVERIFY(bridge.stationSetup()["active"].toBool());
    QCOMPARE(ui.stationTable->rowCount(), 2);
    QCOMPARE(bridge.stationSetup()["selected"].toStringList().size(), 2);
    QVERIFY(!ui.stationAll->isEnabled());
    ui.stationSource->setCurrentIndex(1);
    QVERIFY(!bridge.stationSetup()["active"].toBool());
    ui.stationSource->setCurrentIndex(0);
    QVERIFY(bridge.stationSetup()["active"].toBool());
    point.resetDomain();
    bridge.reportStations(rev, rows, true);
    QVERIFY(!ui.stationAll->isEnabled());
    bridge.chooseStations(rev, {"A"}, false);
    QCOMPARE(ui.stationTable->rowCount(), 0);
    QVERIFY(!state.isStationSelected);
    ui.pointInitializationGroupBox->setChecked(false);
  }

  void localStationFiles() {
    PointInitializationInput point(&ui, &bridge);
    ui.pointInitializationGroupBox->setChecked(true);
    QDir data(qEnvironmentVariable("WINDNINJA_DATA"));
    ui.elevationInputFileLineEdit->setProperty("fullpath", data.filePath("mackay.tif"));
    const auto legacy = data.filePath("mackay_wx_stations.csv");
    const auto checkArmy = [&]() {
      QVERIFY(state.isPointInitializationValid);
      QVERIFY(point.prepareStations());
      auto *army = NinjaInitializeArmy();
      QVERIFY(army);
      const auto result = point.makeArmy(army, nullptr);
      NinjaDestroyArmy(army, nullptr);
      QCOMPARE(result, NINJA_SUCCESS);
    };
    QCOMPARE(point.setLocalFiles({legacy}), QString());
    QCOMPARE(ui.weatherStationDataTimestepsSpinBox->value(), 1);
    QVERIFY(!ui.weatherStationDataTimestepsSpinBox->isEnabled());
    QCOMPARE(ui.stationStepMethod->currentIndex(), 1);
    QVERIFY(!ui.stationStepMethod->isEnabled());
    checkArmy();

    QTemporaryDir dir;
    QFile source(legacy);
    QVERIFY(source.open(QIODevice::ReadOnly));
    const auto header = source.readLine().trimmed() + ",date_time\n";
    QStringList paths;
    for (int i = 0; i < 2; ++i) {
      paths << dir.filePath(QString("station %1.csv").arg(i));
      QFile file(paths.last());
      QVERIFY(file.open(QIODevice::WriteOnly));
      file.write(header);
      const auto record = source.readLine().trimmed();
      file.write(record + ",2025-05-20T20:00:00Z\n");
      file.write(record + ",2025-05-20T21:00:00Z\n");
    }
    QCOMPARE(point.setLocalFiles(paths), QString());
    QCOMPARE(ui.weatherStationDataStartDateTimeEdit->time(), QTime(14, 0));
    QCOMPARE(ui.weatherStationDataEndDateTimeEdit->time(), QTime(15, 0));
    QCOMPARE(ui.weatherStationDataTimestepsSpinBox->value(), 2);
    QCOMPARE(ui.stationStepMethod->currentIndex(), 0);
    ui.stationStepHours->setValue(2);
    QCOMPARE(point.simulationTimes().size(), 2);
    QCOMPARE(point.simulationTimes().first().secsTo(point.simulationTimes().last()), 3600);
    QVERIFY(!point.setLocalFiles({legacy, paths.first()}).isEmpty());
    QCOMPARE(ui.localStationList->count(), 2);
    checkArmy();
    ui.stationSource->setCurrentIndex(0);
    QVERIFY(!state.isStationSelected);
    ui.stationSource->setCurrentIndex(1);
    QVERIFY(state.isStationSelected);
    point.resetDomain();
    QVERIFY(!state.isStationSelected);
  }

  void stationTimes() {
    PointInitializationInput point(&ui, &bridge);
    ui.pointInitializationGroupBox->setChecked(true);
    auto *steps = ui.weatherStationDataTimestepsSpinBox;
    auto *end = ui.weatherStationDataEndDateTimeEdit;
    auto *start = ui.weatherStationDataStartDateTimeEdit;
    QCOMPARE(ui.stationStepMethod->currentIndex(), 0);
    QCOMPARE(ui.stationStepHours->value(), 1);
    QVERIFY(!steps->isEnabled());
    start->setDateTime(QDateTime(QDate(2025, 5, 20), QTime(8, 0), Qt::UTC));
    end->setDateTime(start->dateTime().addSecs(7 * 3600));
    const auto &times = point.simulationTimes();
    QCOMPARE(times.size(), 8);
    ui.stationStepHours->setValue(2);
    QCOMPARE(times.size(), 5);
    QCOMPARE(times.first().secsTo(times.last()), 8 * 3600);
    QCOMPARE(end->time(), QTime(15, 0));
    QVERIFY(ui.stationTimeSummary->text().contains("16:00"));
    QCOMPARE(bridge.stationSetup()["period"].toMap()["end"].toLongLong(), times.last().toMSecsSinceEpoch());
    QVERIFY(steps->isHidden());
    QVERIFY(!ui.stationStepHours->isHidden());
    QCOMPARE(ui.stationStepMethod->toolTip(), ui.stationStepHours->toolTip());
    ui.stationStepMethod->setCurrentIndex(1);
    QVERIFY(!steps->isHidden());
    QVERIFY(ui.stationStepHours->isHidden());
    QCOMPARE(ui.stationStepMethod->toolTip(), steps->toolTip());
    QVERIFY(steps->isEnabled());
    QVERIFY(!ui.stationStepHours->isEnabled());
    steps->setValue(3);
    QCOMPARE(times.size(), 3);
    QCOMPARE(times.first().secsTo(times[1]), 3 * 3600 + 1800);
    QCOMPARE(times.first().secsTo(times.last()), 7 * 3600);
    // Across spring forward these two wall times are one minute apart.
    ui.weatherStationDataStartDateTimeEdit->setDateTime(
        QDateTime(QDate(2025, 3, 9), QTime(1, 59), Qt::UTC));
    end->setDateTime(QDateTime(QDate(2025, 3, 9), QTime(3, 0), Qt::UTC));
    steps->setValue(3);
    QVERIFY(!state.isStationTimeValid);
    steps->setValue(2);
    QVERIFY(state.isStationTimeValid);
    const auto period = [&]
    { return bridge.stationSetup()["period"].toMap(); };
    const auto first = period()["start"].toLongLong();
    QCOMPARE(period()["end"].toLongLong() - first, 60000LL);
    end->setTime(QTime(1, 30));
    QVERIFY(period().isEmpty());
    QVERIFY(!state.isStationTimeValid);
    steps->setValue(1);
    QVERIFY(!end->isEnabled());
    QCOMPARE(period()["start"].toLongLong(), first - 43200000LL);
    QCOMPARE(period()["end"].toLongLong(), first + 43200000LL);
    QVERIFY(state.isStationTimeValid);
    ui.pointInitializationGroupBox->setChecked(false);
  }

  void downloadedForecast() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    WeatherModelInput weather(&ui);
    auto *models = ui.weatherModelComboBox;
    const int forecast = models->currentIndex();
    const int pastcast = models->findText("PASTCAST", Qt::MatchContains);
    QVERIFY(pastcast >= 0);
    models->setCurrentIndex(pastcast);
    QVERIFY(ui.weatherModelSpinBox->isHidden());
    models->setCurrentIndex(forecast);
    QVERIFY(!ui.weatherModelSpinBox->isHidden());
    ui.weatherModelGroupBox->setChecked(true);
    ui.elevationInputFileLineEdit->setProperty("fullpath", dir.filePath("dem.tif"));
    const QString folder = ui.weatherModelComboBox->currentText() +
                           "-dem/20170603T1800";
    QVERIFY(QDir(dir.path()).mkpath(folder));
    weather.updateTreeView();
    const QString file = "20170603T1800.nc";
    const QString path = dir.filePath(folder + "/" + file);
    QVERIFY(QFile::copy(QDir(qEnvironmentVariable("WINDNINJA_DATA")).filePath(file),
                        path));
    auto *files = ui.weatherModelFileTreeView;
    auto *times = ui.weatherModelTimeTreeView;
    for (int i = 0; i < 2; ++i) {
      QVERIFY(QMetaObject::invokeMethod(&weather, "selectDownloadedModel",
                                        Q_ARG(QString, path)));
      QCOMPARE(files->currentIndex().data().toString(), file);
      QVERIFY(state.isWeatherModelForecastValid);
      QCOMPARE(times->model()->rowCount(), 1);
      QCOMPARE(times->selectionModel()->selectedRows().size(),
               times->model()->rowCount());
      QVERIFY(state.isWeatherModelInitializationValid);
      times->clearSelection();
      QVERIFY(!state.isWeatherModelInitializationValid);
    }
    QVERIFY(QMetaObject::invokeMethod(&weather, "selectDownloadedModel",
                                      Q_ARG(QString, QString())));
    QVERIFY(!files->selectionModel()->hasSelection());
    QCOMPARE(times->model()->rowCount(), 0);
    QVERIFY(!state.isWeatherModelFileSelected);
  }
};

QTEST_MAIN(GuiTest)
#include "test_gui.moc"
