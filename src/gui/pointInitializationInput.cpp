 /******************************************************************************
 *
 * $Id$
 *
 * Project:  WindNinja Qt GUI
 * Purpose:  Handles GUI related logic for Point Initialization Page
 * Author:   Mason Willman <mason.willman@usda.gov>
 *
 ******************************************************************************
 *
 * THIS SOFTWARE WAS DEVELOPED AT THE ROCKY MOUNTAIN RESEARCH STATION (RMRS)
 * MISSOULA FIRE SCIENCES LABORATORY BY EMPLOYEES OF THE FEDERAL GOVERNMENT
 * IN THE COURSE OF THEIR OFFICIAL DUTIES. PURSUANT TO TITLE 17 SECTION 105
 * OF THE UNITED STATES CODE, THIS SOFTWARE IS NOT SUBJECT TO COPYRIGHT
 * PROTECTION AND IS IN THE PUBLIC DOMAIN. RMRS MISSOULA FIRE SCIENCES
 * LABORATORY ASSUMES NO RESPONSIBILITY WHATSOEVER FOR ITS USE BY OTHER
 * PARTIES,  AND MAKES NO GUARANTEES, EXPRESSED OR IMPLIED, ABOUT ITS QUALITY,
 * RELIABILITY, OR ANY OTHER CHARACTERISTIC.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 * OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 *
 *****************************************************************************/

#include "pointInitializationInput.h"
#include "appState.h"

#include <QDirIterator>
#include <QFileDialog>
#include <ogrsf_frmts.h>
#include <QFutureWatcher>
#include <QMessageBox>
#include <QProgressDialog>
#include <QRegularExpression>
#include <QtConcurrent/QtConcurrentRun>
#include <cmath>

PointInitializationInput::PointInitializationInput(Ui::MainWindow *ui, MapBridge *bridge, QObject *parent)
    : QObject(parent), ui(ui), bridge(bridge)
{
    connect(ui->openStationFiles, &QPushButton::clicked, this, [this, ui] {
        const auto paths = QFileDialog::getOpenFileNames(ui->centralwidget, "Choose station files",
            QFileInfo(ui->elevationInputFileLineEdit->property("fullpath").toString()).absolutePath(),
            "WindNinja station files (*.csv *.CSV)");
        if (paths.isEmpty()) return;
        const auto issue = setLocalFiles(paths);
        if (!issue.isEmpty()) QMessageBox::warning(ui->centralwidget, "Station files", issue);
    });
    connect(ui->stationSource, &QComboBox::currentIndexChanged, this, &PointInitializationInput::updateTimes);
    auto *table = ui->stationTable;
    table->setColumnCount(3);
    table->setHorizontalHeaderLabels({"ID", "Name", "Elev. (ft)"});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table->verticalHeader()->hide();
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setToolTip("Double-click a station to remove it");
    connect(table, &QTableWidget::cellDoubleClicked, this, [this, table](int row, int) {
        selected.remove(table->item(row, 0)->text());
        updateSelection();
    });

    // Treat editor fields as wall times in the DEM zone, independent of the computer's zone.
    const auto now = QDateTime::currentDateTimeUtc().toTimeZone(QTimeZone(ui->timeZoneComboBox->currentText().toUtf8()));
    const QDateTime lastHour(now.date(), QTime(now.time().hour(), 0), Qt::UTC);
    auto *first = ui->weatherStationDataStartDateTimeEdit;
    auto *last = ui->weatherStationDataEndDateTimeEdit;
    first->setTimeSpec(Qt::UTC);
    last->setTimeSpec(Qt::UTC);
    first->setDateTime(lastHour.addDays(-1));
    last->setDateTime(lastHour.addSecs(-3600));
    auto *method = ui->stationStepMethod;
    method->setItemData(0, ui->stationStepHours->toolTip(), Qt::ToolTipRole);
    method->setItemData(1, ui->weatherStationDataTimestepsSpinBox->toolTip(), Qt::ToolTipRole);
    const auto changeMode = [this](int index)
    {
        useStepSize = index == 0;
        updateTimes();
    };
    connect(method, &QComboBox::currentIndexChanged, this, changeMode);
    connect(ui->stationStepHours, &QSpinBox::valueChanged, this, &PointInitializationInput::updateTimes);
    connect(first, &QDateTimeEdit::dateTimeChanged, this, &PointInitializationInput::updateTimes);
    connect(last, &QDateTimeEdit::dateTimeChanged, this, &PointInitializationInput::updateTimes);
    connect(ui->weatherStationDataTimestepsSpinBox, &QSpinBox::valueChanged, this, &PointInitializationInput::updateTimes);
    connect(ui->timeZoneComboBox, &QComboBox::currentTextChanged, this, &PointInitializationInput::updateTimes);
    connect(ui->pointInitializationGroupBox, &QGroupBox::toggled, this, [this, ui](bool checked) {
        allowInitialActivation = false;
        if (checked) {
            ui->domainAverageGroupBox->setChecked(false);
            ui->weatherModelGroupBox->setChecked(false);
        }
        updateSelection();
    });
    connect(ui->inputsStackedWidget, &QStackedWidget::currentChanged, this, [this, ui]
            {
        if (ui->inputsStackedWidget->currentWidget() == ui->pointInitializationPage &&
            allowInitialActivation && ui->pointInitializationGroupBox->isEnabled() &&
            !ui->domainAverageGroupBox->isChecked() && !ui->weatherModelGroupBox->isChecked())
            ui->pointInitializationGroupBox->setChecked(true);
        updateSelection(); });
    connect(ui->stationRectangle, &QPushButton::toggled, this, &PointInitializationInput::publish);
    connect(ui->stationAll, &QPushButton::clicked, this, [this] {
        selected.insert(inView);
        updateSelection();
    });
    connect(ui->stationNone, &QPushButton::clicked, this, [this] {
        selected.clear();
        updateSelection();
    });
    connect(bridge, &MapBridge::stationsReceived, this, &PointInitializationInput::receiveStations);
    connect(bridge, &MapBridge::stationsChosen, this, [this, ui](int version, const QStringList &ids, bool rectangle) {
        if (!editing() || !ready || version != revision) return;
        for (const auto &id : ids) {
            if (!inView.contains(id)) continue;
            if (!rectangle && selected.contains(id)) selected.remove(id);
            else selected.insert(id, inView.value(id));
        }
        ui->stationRectangle->setChecked(false);
        updateSelection();
    });
    updateTimes();
}

// Read the same CSV schema as the solver. A legacy multi-station file or
// untimed observations describe one run. Timed files each describe one station.
QString PointInitializationInput::setLocalFiles(const QStringList &paths)
{
    if (paths.isEmpty()) return "Choose at least one station file.";
    QDateTime first, last;
    bool timed = false;
    QSet<QString> ids;
    for (const auto &path : paths) {
        const auto name = path.toUtf8();
        const int version = NinjaGetWxStationHeaderVersion(name.constData(), nullptr);
        if (version != 1 && version != 2) return "Invalid station CSV header in " + path;
        if (version == 1 && paths.size() != 1)
            return "Choose one legacy CSV containing all stations.";
        std::unique_ptr<GDALDataset> ds(static_cast<GDALDataset *>(
            GDALOpenEx(name.constData(), GDAL_OF_VECTOR, nullptr, nullptr, nullptr)));
        auto *layer = ds ? ds->GetLayer(0) : nullptr;
        if (!layer) return "Cannot open " + path;
        QDateTime previous;
        QString id;
        for (const auto &row : *layer) {
            const QString station = QString::fromUtf8(row->GetFieldAsString(0)).trimmed();
            if (station.isEmpty()) return "Missing station name in " + path;
            if (version == 2 && !id.isEmpty() && station != id)
                return "Use one station per file with the date_time format.";
            const QString stamp = version == 2 ? QString::fromUtf8(row->GetFieldAsString(15)) : QString();
            for (int field : {3, 4, 5, 7, 9, 10, 12}) {
                bool ok;
                const auto value = QString::fromUtf8(row->GetFieldAsString(field)).toDouble(&ok);
                if (!ok || !std::isfinite(value) || value == -9999)
                    return "Missing or invalid observation in " + path;
            }
            const bool hasTime = !stamp.isEmpty();
            if (ids.isEmpty()) timed = hasTime;
            if (timed != hasTime) return "Do not mix timed and untimed observations.";
            if (id.isEmpty() || version == 1) {
                if (ids.contains(station)) return "Duplicate station " + station;
                ids.insert(station);
            } else if (!timed) return "Choose one untimed observation per station.";
            id = station;
            if (!timed) continue;
            const auto time = QDateTime::fromString(stamp, Qt::ISODate);
            if (!stamp.endsWith('Z') || !time.isValid() || (previous.isValid() && time <= previous))
                return "Expected increasing UTC timestamps in " + path;
            if (!previous.isValid() && (!first.isValid() || first < time)) first = time;
            previous = time;
        }
        if (id.isEmpty()) return "No station observations in " + path;
        if (!last.isValid() || previous < last) last = previous;
    }
    if (timed) {
        first = QDateTime::fromSecsSinceEpoch((first.toSecsSinceEpoch() + 59) / 60 * 60, Qt::UTC);
        last = QDateTime::fromSecsSinceEpoch(last.toSecsSinceEpoch() / 60 * 60, Qt::UTC);
    }
    if (first > last) return "Station files have no overlapping observations.";
    localFiles = paths;
    availableStart = first;
    availableEnd = last;
    ui->localStationList->clear();
    ui->localStationList->addItems(paths);
    ui->stationSource->setCurrentIndex(1);
    if (timed) {
        const QTimeZone zone(ui->timeZoneComboBox->currentText().toUtf8());
        const auto wall = [&zone](const QDateTime &utc) {
            const auto t = utc.toTimeZone(zone);
            return QDateTime(t.date(), t.time(), Qt::UTC);
        };
        ui->weatherStationDataStartDateTimeEdit->setDateTime(wall(first));
        ui->weatherStationDataEndDateTimeEdit->setDateTime(wall(last));
    }
    ui->weatherStationDataTimestepsSpinBox->setValue(first == last ? 1 : 2);
    updateTimes();
    return {};
}

bool PointInitializationInput::editing() const
{
    return !local() && !bridge->setup().value("dem").toList().isEmpty() && ui->pointInitializationGroupBox->isChecked() &&
           ui->inputsStackedWidget->currentWidget() == ui->pointInitializationPage;
}

void PointInitializationInput::resetDomain()
{
    ui->stationRectangle->setChecked(false);
    selected.clear();
    localFiles.clear();
    ui->localStationList->clear();
    ++revision;
    ready = failed = false;
    inView.clear();
    updateTimes();
}

void PointInitializationInput::updateTimes()
{
    const QTimeZone zone(ui->timeZoneComboBox->currentText().toUtf8());
    ui->stationZone->setText("Simulation times in " + ui->timeZoneComboBox->currentText());
    auto *steps = ui->weatherStationDataTimestepsSpinBox;
    const bool single = local() && !localFiles.isEmpty() && availableStart == availableEnd;
    if(single)
        steps->setValue(1);
    const bool hourly = useStepSize && !single;
    auto *method = ui->stationStepMethod;
    method->setEnabled(!single);
    {
        // A single observation forces count mode without changing the user's preference.
        const QSignalBlocker blocker(method);
        method->setCurrentIndex(hourly ? 0 : 1);
    }
    method->setToolTip(method->currentData(Qt::ToolTipRole).toString());
    ui->stationStepHours->setVisible(hourly);
    steps->setVisible(!hourly);
    ui->stationStepHours->setEnabled(hourly);
    steps->setEnabled(!single && !hourly);
    auto *first = ui->weatherStationDataStartDateTimeEdit;
    auto *last = ui->weatherStationDataEndDateTimeEdit;
    const bool startOnly = single || (!hourly && steps->value() == 1);
    last->setEnabled(!startOnly);
    const auto start = QDateTime(first->date(), first->time(), zone).toUTC();
    const auto end = startOnly ? start : QDateTime(last->date(), last->time(), zone).toUTC();
    const auto duration = start.secsTo(end);
    const qint64 interval = 3600LL * ui->stationStepHours->value();
    const qint64 count = hourly ? 1 + (duration + interval - 1) / interval : steps->value();
    times.clear();
    if(zone.isValid() && start.isValid() && end.isValid() && duration >= 0 &&
       count <= steps->maximum() && duration >= 60 * (count - 1))
    {
        for(int i = 0; i < count; ++i)
        {
            // Keep count mode at minute precision and step in elapsed UTC hours across DST.
            const auto offset = hourly ? interval * i : 60 * ((duration / 60) * i / qMax<qint64>(1, count - 1));
            auto time = start.addSecs(offset);
            if(hourly && local() && time > end && time > availableEnd)
                time = end;
            times.append(time);
        }
    }
    AppState::instance().isStationTimeValid = !times.isEmpty();
    QString summary;
    if(count > steps->maximum())
        summary = tr("Maximum %1 simulations. Increase the time step size.").arg(steps->maximum());
    else if(times.size() == 1)
        summary = tr("1 simulation");
    else if(!times.isEmpty())
        summary = tr("%1 simulations · Last at %2").arg(times.size()).arg(times.last().toTimeZone(zone).toString("yyyy-MM-dd HH:mm"));
    ui->stationTimeSummary->setText(summary);
    updateSelection();
}

void PointInitializationInput::publish()
{
    QVariantMap period;
    if(!times.isEmpty())
    {
        const auto &start = times.first();
        const auto &end = times.last();
        const bool single = start == end;
        period = {{"start", (single ? start.addSecs(-12 * 3600) : start).toMSecsSinceEpoch()},
                  {"end", (single ? end.addSecs(12 * 3600) : end).toMSecsSinceEpoch()}};
    }
    const bool online = ui->pointInitializationGroupBox->isChecked() && !local();
    bridge->setStationSetup({{"active", editing()}, {"revision", revision}, {"selected", online ? selected.keys() : QStringList{}}, {"period", period}, {"rectangle", ui->stationRectangle->isChecked()}});
}

void PointInitializationInput::receiveStations(int version, const QVariantList &rows, bool success)
{
    if (version != revision || !editing()) return;
    ready = success;
    failed = !success;
    if (!success) ui->stationRectangle->setChecked(false);
    inView.clear();
    static const QRegularExpression stationId("^[A-Za-z0-9_-]+$");
    for (const auto &row : rows) {
        const auto station = row.toMap();
        const auto id = station.value("id").toString();
        if (stationId.match(id).hasMatch()) inView.insert(id, station);
    }
    updateSelection();
}

void PointInitializationInput::updateSelection()
{
    auto &state = AppState::instance();
    auto *table = ui->stationTable;
    table->setRowCount(0);
    for (const auto &station : std::as_const(selected)) {
        const int row = table->rowCount();
        table->insertRow(row);
        int col = 0;
        for (const auto &key : {"id", "name", "elevation"}) {
            const auto value = station.value(key).toString();
            auto *item = new QTableWidgetItem(value);
            item->setToolTip(value + " — Double-click to remove");
            table->setItem(row, col++, item);
        }
    }
    const bool hasDomain = !bridge->setup().value("dem").toList().isEmpty();
    ui->openStationFiles->setVisible(local());
    ui->openStationFiles->setEnabled(hasDomain);
    ui->localStationList->setVisible(local());
    for (QWidget *widget : QList<QWidget *>{ui->stationLegend,
             ui->stationAll, ui->stationRectangle, ui->stationNone, table})
        widget->setVisible(!local());
    if(!editing())
    {
        ready = failed = false;
        inView.clear();
        ui->stationRectangle->setChecked(false);
    }
    QString message;
    if(!ui->pointInitializationGroupBox->isChecked())
        message = tr("Check Use Point Initialization to enable station controls.");
    else if(!hasDomain)
        message = "Choose a DEM in Surface Input.";
    else if (!state.isStationTimeValid) message = "Check the times. Allow at least one minute per interval.";
    else if (local() && localFiles.isEmpty()) message = "Choose station CSV files.";
    else if (local()) message = tr("%1 local file(s). No download required.").arg(localFiles.size());
    else if (failed) message = "Station lookup failed. Pan the map to retry.";
    else if (!editing()) message = QString("%1 stations selected.").arg(table->rowCount());
    else if (!ready) message = "Loading station metadata…";
    else message = QString("%1 selected · %2 in view").arg(selected.size()).arg(inView.size());
    ui->stationSummary->setText(message);
    ui->stationAll->setEnabled(editing() && ready && !inView.isEmpty());
    ui->stationNone->setEnabled(!selected.isEmpty());
    ui->stationRectangle->setEnabled(editing() && ready && !inView.isEmpty());
    state.isStationSelected = local() ? !localFiles.isEmpty() : !selected.isEmpty();
    state.updatePointInitializationInputState();
    publish();
}

// Only read the fixed, 16-column CSV format produced by NinjaFetchStationByName.
// Use the downloader's one-hour padding on either side of each requested time.
static QString checkObservations(const QString &path, const QString &id, const QList<QDateTime> &times)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return "Missing station file";
    if (!file.readLine().contains("date_time")) return "Invalid station file";
    QDateTime previous;
    qsizetype next = 0;
    while (!file.atEnd()) {
        const auto fields = file.readLine().trimmed().split(',');
        if (fields.size() != 16 || fields[0] != id.toUtf8()) return "Invalid station record";
        for (int col : {3, 4, 5, 7, 9, 10, 12}) {
            bool ok;
            const double value = fields[col].toDouble(&ok);
            if (!ok || !std::isfinite(value) || value == -9999 ||
                (col == 7 && value < 0) || (col == 9 && (value < 0 || value > 360)))
                return "Invalid observation";
        }
        const auto current = QDateTime::fromString(QString::fromUtf8(fields[15]), Qt::ISODate);
        if (!current.isValid() || (previous.isValid() && current <= previous)) return "Invalid timestamps";
        while (next < times.size() && times[next] <= current) {
            const auto time = times[next++];
            if (time != current && (!previous.isValid() || previous.secsTo(time) > 3600 || time.secsTo(current) > 3600))
                return "Incomplete coverage at " + time.toString(Qt::ISODate);
        }
        previous = current;
    }
    return next == times.size() ? QString() : "Missing observations through the requested end time";
}

bool PointInitializationInput::prepareStations()
{
    if (!AppState::instance().isStationTimeValid) return false;
    if (local() ? localFiles.isEmpty() : selected.isEmpty()) return false;
    auto *parent = ui->centralwidget;
    const auto zone = ui->timeZoneComboBox->currentText().toUtf8();
    const auto dem = ui->elevationInputFileLineEdit->property("fullpath").toString().toUtf8();

    const int count = times.size();
    years.resize(count);
    months.resize(count);
    days.resize(count);
    hours.resize(count);
    minutes.resize(count);
    for (int i = 0; i < count; ++i) {
        const auto &time = times[i];
        years[i] = time.date().year();
        months[i] = time.date().month();
        days[i] = time.date().day();
        hours[i] = time.time().hour();
        minutes[i] = time.time().minute();
    }
    files.clear();
    if (local()) {
        if (availableStart.isValid() && (times.first() < availableStart || times.last() > availableEnd)) {
            QMessageBox::warning(parent, "Station dates", "Choose times within the common station observations.");
            return false;
        }
        for (const auto &path : localFiles) {
            if (!QFileInfo(path).isReadable() || QFileInfo(path).size() == 0) {
                QMessageBox::warning(parent, "Station files", "Cannot read " + path);
                return false;
            }
            files.append(path.toUtf8());
        }
        return true;
    }
    if (!tools) tools = NinjaMakeTools();
    int y[] = {years.first(), years.last()}, m[] = {months.first(), months.last()};
    int d[] = {days.first(), days.last()}, h[] = {hours.first(), hours.last()};
    int min[] = {minutes.first(), minutes.last()};
    if (NinjaCheckTimeDuration(tools, y, m, d, min, h, 2, nullptr) != NINJA_SUCCESS) {
        QMessageBox::warning(parent, "Station dates", "The station download exceeds the allowed time range.");
        return false;
    }

    directory = std::make_unique<QTemporaryDir>();
    if (!directory->isValid()) {
        QMessageBox::warning(parent, "Station download", directory->errorString());
        return false;
    }
    const auto path = directory->path().toUtf8();
    QStringList ids = selected.keys();
    const auto request = ids.join(',').toUtf8();
    QProgressDialog progress("Downloading weather station observations…", QString(), 0, 0, parent);
    progress.setWindowModality(Qt::WindowModal);
    QFutureWatcher<int> watcher;
    connect(&watcher, &QFutureWatcher<int>::finished, &progress, &QDialog::accept);
    watcher.setFuture(QtConcurrent::run([=, tool = tools] {
        return NinjaFetchStationByName(tool, y, m, d, h, min, 2, dem.constData(),
            request.constData(), zone.constData(), false, path.constData(), false, nullptr);
    }));
    if (progress.exec() != QDialog::Accepted) {
        watcher.waitForFinished();
        return false;
    }

    QMap<QString, QString> downloaded;
    if (watcher.result() == NINJA_SUCCESS) {
        QDirIterator it(directory->path(), {"*.csv"}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString file = it.next();
            QFile csv(file);
            if (!csv.open(QIODevice::ReadOnly)) continue;
            csv.readLine(); // Header
            const auto id = QString::fromUtf8(csv.readLine().split(',').first());
            if (selected.contains(id)) downloaded.insert(id, file);
        }
    }
    QStringList issues;
    QMap<QString, QVariantMap> valid;
    for (const auto &id : ids) {
        const auto file = downloaded.value(id);
        const auto issue = watcher.result() != NINJA_SUCCESS ? QString("Download failed") :
            file.isEmpty() ? QString("No observations returned") : checkObservations(file, id, times);
        if (!issue.isEmpty()) {
            issues.append(id + " — " + issue);
            continue;
        }
        files.append(file.toUtf8());
        valid.insert(id, selected.value(id));
    }
    if (!issues.isEmpty()) {
        QMessageBox summary(QMessageBox::Warning, "Station observations",
            QString("%1 of %2 stations have usable observations.").arg(valid.size()).arg(ids.size()),
            QMessageBox::Cancel, parent);
        QString details = issues.mid(0, 6).join("\n");
        if (issues.size() > 6) {
            details += QString("\n… and %1 more. See details for the full list.").arg(issues.size() - 6);
            summary.setDetailedText(issues.join("\n"));
        }
        summary.setInformativeText(details + (valid.isEmpty() ? "\nNo simulation will run."
            : "\nExclude all stations with issues and continue?"));
        if (!valid.isEmpty()) summary.addButton(QMessageBox::Yes);
        summary.setDefaultButton(QMessageBox::Cancel);
        if (summary.exec() != QMessageBox::Yes || valid.isEmpty()) return false;
        selected = valid;
        updateSelection();
    }
    return true;
}

NinjaErr PointInitializationInput::makeArmy(NinjaArmyH *army, char **options)
{
    QVector<const char *> paths;
    for (const auto &file : files) paths.append(file.constData());
    return NinjaMakePointArmy(army, years.data(), months.data(), days.data(), hours.data(),
        minutes.data(), years.size(), ui->timeZoneComboBox->currentText().toUtf8().data(),
        paths.data(), paths.size(), ui->elevationInputFileLineEdit->property("fullpath").toString().toUtf8().data(),
        true, ui->momentumSolverCheckBox->isChecked(), options);
}
