 /******************************************************************************
 *
 * $Id$
 *
 * Project:  WindNinja Qt GUI
 * Purpose:  Hands GUI related logic for the Weather Model Page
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

#include "weatherModelInput.h"
#include <tuple>

WeatherModelInput::WeatherModelInput(Ui::MainWindow* ui, QObject* parent)
    : QObject(parent),
    ui(ui)
{
    progress = nullptr;

    initNinjaTools();

    connect(this, &WeatherModelInput::updateProgressMessageSignal, this, &WeatherModelInput::updateProgressMessage, Qt::QueuedConnection);

    ui->pastcastGroupBox->hide();
    int identifiersSize = 0;
    const char** identifiers = NinjaGetAllWeatherModelIdentifiers(ninjaTools, &identifiersSize);
    for (int i = 0; i < identifiersSize; i++)
    {
        ui->weatherModelComboBox->addItem(identifiers[i]);
    }
    NinjaFreeAllWeatherModelIdentifiers(identifiers, identifiersSize);
    ui->weatherModelComboBox->removeItem(0); // Remove NDFD since urls changed

    weatherModelComboBoxCurrentIndexChanged(0);
    updateDateTime();

    connect(ui->weatherModelGroupBox, &QGroupBox::toggled, this, &WeatherModelInput::weatherModelGroupBoxToggled);
    connect(ui->weatherModelDownloadButton, &QPushButton::clicked, this, &WeatherModelInput::weatherModelDownloadButtonClicked);
    connect(ui->weatherModelComboBox, &QComboBox::currentIndexChanged, this, &WeatherModelInput::weatherModelComboBoxCurrentIndexChanged);
    connect(ui->weatherModelTimeSelectAllButton, &QPushButton::clicked, this, &WeatherModelInput::weatherModelTimeSelectAllButtonClicked);
    connect(ui->weatherModelTimeSelectNoneButton, &QPushButton::clicked, this, &WeatherModelInput::weatherModelTimeSelectNoneButtonClicked);
    connect(ui->pastcastStartDateTimeEdit, &QDateTimeEdit::dateTimeChanged, this, &WeatherModelInput::pastcastStartDateTimeEditChanged);
    connect(ui->pastcastEndDateTimeEdit, &QDateTimeEdit::dateTimeChanged, this, &WeatherModelInput::pastcastEndDateTimeEditChanged);
    connect(ui->timeZoneComboBox, &QComboBox::currentIndexChanged, this, &WeatherModelInput::updateDateTime);
    connect(this, &WeatherModelInput::updateState, &AppState::instance(), &AppState::updateWeatherModelInputState);
}

void WeatherModelInput::updateProgressMessage(const QString message)
{
    if(progress)
    {
        progress->setLabelText(message);
        progress->setWindowTitle(tr("Error"));
        progress->setCancelButtonText(tr("Close"));
        progress->setAutoClose(false);
        progress->setAutoReset(false);
        progress->setRange(0, 1);
        progress->setValue(progress->maximum());
    }
    else
    {
        QMessageBox::critical(
            nullptr,
            QApplication::tr("Error"),
            message+"\n"
        );
    }
}

static void comMessageHandler(const char *pszMessage, void *pUser)
{
    WeatherModelInput *self = static_cast<WeatherModelInput*>(pUser);

    std::string msg = pszMessage;

    // both the writeToConsole() function and the QProgressDialog do NOT like having a "\n" at the end of a given message,
    // writeToConsole() adds extra empty lines all over the place and the QProgressDialog adds a weird looking space between the message and the progress bar.
    // but ninjaCom likes to add "\n" to stuff and currently sends one "\n". So need to strip the "\n" character off of the message.
    if( msg.substr(msg.size()-1, 1) == "\n")
    {
        msg = msg.substr(0, msg.size()-1);
    }

    size_t pos;
    size_t startPos;
    size_t endPos;
    std::string clipStr;

    if( msg.find("Exception caught: ") != msg.npos || msg.find("ERROR: ") != msg.npos )
    {
        if( msg.find("Exception caught: ") != msg.npos )
        {
            pos = msg.find("Exception caught: ");
            startPos = pos+18;
        }
        else // if( msg.find("ERROR: ") != msg.npos )
        {
            pos = msg.find("ERROR: ");
            startPos = pos+7;
        }
        clipStr = msg.substr(startPos);
        //std::cout << "clipStr = \"" << clipStr << "\"" << std::endl;
        //emit self->updateProgressMessageSignal(QString::fromStdString(clipStr));
        //emit self->writeToConsoleSignal(QString::fromStdString(clipStr));
        if( clipStr == "Cannot determine exception type." )
        {
            emit self->updateProgressMessageSignal(QString::fromStdString("WeatherModelFetch ended with unknown error"));
            emit self->writeToConsoleSignal(QString::fromStdString("unknown WeatherModelFetch error"), Qt::red);
        }
        else
        {
            emit self->updateProgressMessageSignal(QString::fromStdString("WeatherModelFetch ended in error:\n"+clipStr));
            emit self->writeToConsoleSignal(QString::fromStdString("WeatherModelFetch error: "+clipStr), Qt::red);
        }
    }
    else if( msg.find("Warning: ") != msg.npos )
    {
        if( msg.find("Warning: ") != msg.npos )
        {
            pos = msg.find("Warning: ");
            startPos = pos+9;
        }
        clipStr = msg.substr(startPos);
        //std::cout << "clipStr = \"" << clipStr << "\"" << std::endl;
        //emit self->updateProgressMessageSignal(QString::fromStdString(clipStr));
        //emit self->writeToConsoleSignal(QString::fromStdString(clipStr));
        emit self->updateProgressMessageSignal(QString::fromStdString("WeatherModelFetch ended in warning:\n"+clipStr));
        emit self->writeToConsoleSignal(QString::fromStdString("WeatherModelFetch warning: "+clipStr), QColor(255, 140, 0));
    }
    else
    {
        emit self->updateProgressMessageSignal(QString::fromStdString(msg));
        emit self->writeToConsoleSignal(QString::fromStdString(msg));
    }
}

void WeatherModelInput::initNinjaTools()
{
    ninjaTools = NinjaMakeTools();

    char **papszOptions = NULL;
    NinjaErr ninjaErr = NinjaSetToolsComMessageHandler(ninjaTools, &comMessageHandler, this, papszOptions);
    if(ninjaErr != NINJA_SUCCESS)
    {
        qDebug() << "NinjaSetToolsComMessageHandler(): ninjaErr =" << ninjaErr;
    }
}

namespace
{
// The download API returns only a status. Compare the requested model's
// timestamped files so a newer forecast on disk cannot supersede a pastcast.
using ModelFiles = QMap<QString, std::tuple<QDateTime, QDateTime, qint64>>;

ModelFiles modelFiles(const QDir &directory)
{
    ModelFiles files;
    const auto cycles = directory.entryList({"20??????T????"}, QDir::Dirs | QDir::NoDotAndDotDot);
    for (const auto &cycle : cycles)
    {
        const QDir folder(directory.filePath(cycle));
        for (const auto &suffix : {".zip", ".nc"})
        {
            const QFileInfo file(folder, cycle + suffix);
            if (file.isFile() && file.size() > 0)
                files.insert(file.absoluteFilePath(), {file.lastModified(), file.metadataChangeTime(), file.size()});
        }
    }
    return files;
}

struct ModelDownload
{
    NinjaErr status;
    QString path;
};
} // namespace

void WeatherModelInput::weatherModelDownloadButtonClicked()
{
    const QString model = ui->weatherModelComboBox->currentText();
    const QString dem = ui->elevationInputFileLineEdit->property("fullpath").toString();
    const QByteArray zone = ui->timeZoneComboBox->currentText().toUtf8();
    const int hours = ui->weatherModelSpinBox->value();
    const bool pastcast = model.contains("PASTCAST");
    const auto start = ui->pastcastStartDateTimeEdit->dateTime();
    const auto end = ui->pastcastEndDateTimeEdit->dateTime();
    if (pastcast && start.daysTo(end) > 14)
    {
        QMessageBox::warning(ui->centralwidget, tr("Invalid range"), tr("The time range cannot exceed 14 days."));
        return;
    }

    emit writeToConsoleSignal("Downloading weather model data...");
    progress = new QProgressDialog(pastcast ? tr("Downloading Pastcast Data...") : tr("Downloading Forecast Data..."),
                                   QString(), 0, 0, ui->centralwidget);
    progress->setWindowModality(Qt::WindowModal);
    progress->setCancelButton(nullptr);
    progress->setMinimumDuration(0);
    progress->show();

    auto *watcher = new QFutureWatcher<ModelDownload>(this);
    connect(progress, &QProgressDialog::canceled, watcher, &QFutureWatcher<ModelDownload>::waitForFinished);
    connect(watcher, &QFutureWatcher<ModelDownload>::finished, this, [this, watcher, dem]() {
        watcher->deleteLater();
        if (progress->wasCanceled())
        {
            progress->deleteLater();
            progress = nullptr;
            return;
        }
        const auto result = watcher->result();
        if (result.status != NINJA_SUCCESS)
        {
            emit writeToConsoleSignal("Failed to download weather model data.");
            return;
        }
        progress->hide();
        progress->deleteLater();
        progress = nullptr;
        emit writeToConsoleSignal("Finished downloading weather model data.", Qt::darkGreen);
        if (dem == ui->elevationInputFileLineEdit->property("fullpath").toString())
            selectDownloadedModel(result.path);
    });

    watcher->setFuture(QtConcurrent::run([=, tools = ninjaTools]() -> ModelDownload {
        const QFileInfo elevation(dem);
        const QDir directory(elevation.dir().filePath(model + "-" + elevation.completeBaseName()));
        const auto before = modelFiles(directory);
        const NinjaErr status = pastcast
            ? NinjaFetchArchiveWeatherData(tools, model.toUtf8().constData(), dem.toUtf8().constData(), zone.constData(),
                                           start.date().year(), start.date().month(), start.date().day(), start.time().hour(),
                                           end.date().year(), end.date().month(), end.date().day(), end.time().hour())
            : NinjaFetchWeatherData(tools, model.toUtf8().constData(), dem.toUtf8().constData(), zone.constData(), hours);
        if (status != NINJA_SUCCESS) return {status, {}};

        const auto after = modelFiles(directory);
        QString path;
        for (auto it = after.cbegin(); it != after.cend(); ++it)
        {
            if (before.value(it.key()) == it.value()) continue;
            if (!path.isEmpty()) return {status, {}}; // Multiple changes are ambiguous.
            path = it.key();
        }
        return {status, path};
    }));
}

void WeatherModelInput::selectDownloadedModel(const QString &path)
{
    auto *view = ui->weatherModelFileTreeView;
    const auto index = path.isEmpty() ? QModelIndex() : fileModel->index(path);
    // A re-download may replace the currently selected file. Force the same
    // selectionChanged path as a manual click to reload its timesteps.
    view->selectionModel()->clear();
    if (!index.isValid())
    {
        timeModel->clear();
        emit writeToConsoleSignal(tr("Could not identify a unique download. Select the weather model file manually."), Qt::red);
        return;
    }
    view->expand(index.parent().parent());
    view->expand(index.parent());
    view->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    view->scrollTo(index, QAbstractItemView::PositionAtCenter);
}

void WeatherModelInput::weatherModelComboBoxCurrentIndexChanged(int index)
{
    if(ui->weatherModelComboBox->currentText().contains("PASTCAST"))
    {
        ui->weatherModelSpinBox->setDisabled(true);
        ui->pastcastGroupBox->setVisible(true);

        return;
    }

    ui->weatherModelSpinBox->setDisabled(false);
    ui->pastcastGroupBox->setVisible(false);

    QStringList tooltipList;
    QString weatherModel = ui->weatherModelComboBox->currentText();
    for(int i = 0; i < modelGlossary.size(); i++)
    {
        int pos = modelGlossary[i].indexOf('=');
        if (pos <= 0)
        {
            continue;
        }

        QString key = modelGlossary[i].left(pos);
        if(weatherModel.contains(key, Qt::CaseInsensitive))
        {
            tooltipList << modelGlossary[i].mid(pos + 1);
        }
    }
    ui->weatherModelComboBox->setToolTip(tooltipList.join(", "));

    QByteArray modelIdentifierByte = ui->weatherModelComboBox->currentText().toUtf8();
    const char* modelIdentifier = modelIdentifierByte.constData();
    int starHour, endHour;

    NinjaErr ninjaErr = NinjaGetWeatherModelHours(ninjaTools, modelIdentifier, &starHour, &endHour);
    if (ninjaErr != NINJA_SUCCESS)
    {
        qDebug() << "NinjaGetWeatherModelHours: ninjaErr=" << ninjaErr;
    }

    ui->weatherModelSpinBox->setMinimum(starHour);
    ui->weatherModelSpinBox->setMaximum(endHour);
}

void WeatherModelInput::updateTreeView()
{
    AppState& state = AppState::instance();
    state.isWeatherModelForecastValid = false;
    emit updateState();

    // File Tree View
    fileModel = new QFileSystemModel(this);
    QString demFilePath = ui->elevationInputFileLineEdit->property("fullpath").toString();
    QFileInfo demFileInfo(demFilePath);

    fileModel->setRootPath(demFileInfo.absolutePath());
    fileModel->setFilter(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot);
    fileModel->setNameFilterDisables(false);

    QStringList filters;
    for(int i = 0; i < ui->weatherModelComboBox->count(); i++)
    {
        filters << ui->weatherModelComboBox->itemText(i) + "-" + demFileInfo.completeBaseName();
    }
    filters << "20??????T????";
    filters << "20??????T????.zip";
    filters << "20??????T????.nc";
    fileModel->setNameFilters(filters);

    ui->weatherModelFileTreeView->setModel(fileModel);
    ui->weatherModelFileTreeView->setRootIndex(fileModel->index(demFileInfo.absolutePath()));
    ui->weatherModelFileTreeView->setSelectionMode(QAbstractItemView::SingleSelection);
    ui->weatherModelFileTreeView->setSelectionBehavior(QAbstractItemView::SelectRows);
    ui->weatherModelFileTreeView->setAnimated(true);
    ui->weatherModelFileTreeView->setUniformRowHeights(true);
    ui->weatherModelFileTreeView->hideColumn(1);
    ui->weatherModelFileTreeView->hideColumn(2);
    ui->weatherModelFileTreeView->collapseAll();

    QHeaderView *fileHeader = ui->weatherModelFileTreeView->header();
    fileHeader->setStretchLastSection(false);
    fileHeader->setSectionResizeMode(0, QHeaderView::Stretch);
    fileHeader->resizeSection(0, 400);
    fileHeader->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    fileHeader->setSectionResizeMode(1, QHeaderView::ResizeToContents);

    // Time Tree View
    timeModel = new QStandardItemModel(this);

    ui->weatherModelTimeTreeView->setModel(timeModel);
    ui->weatherModelTimeTreeView->setSortingEnabled(true);
    ui->weatherModelTimeTreeView->sortByColumn(0, Qt::AscendingOrder);
    ui->weatherModelTimeTreeView->setSelectionMode(QAbstractItemView::MultiSelection);
    ui->weatherModelTimeTreeView->setSelectionBehavior(QAbstractItemView::SelectRows);
    ui->weatherModelTimeTreeView->selectAll();

    QHeaderView *timeHeader = ui->weatherModelTimeTreeView->header();
    timeHeader->setVisible(false);

    connect(ui->weatherModelFileTreeView->selectionModel(), &QItemSelectionModel::selectionChanged, this, &WeatherModelInput::weatherModelFileTreeViewItemSelectionChanged);
    connect(ui->weatherModelTimeTreeView->selectionModel(), &QItemSelectionModel::selectionChanged, this, &WeatherModelInput::weatherModelTimeTreeViewItemSelectionChanged);
}

void WeatherModelInput::weatherModelFileTreeViewItemSelectionChanged(const QItemSelection &selected)
{
    AppState& state = AppState::instance();
    state.isWeatherModelFileSelected = false;
    state.isWeatherModelForecastValid = false;

    if(selected.indexes().empty())
    {
        state.isWeatherModelFileSelected = false;
        emit updateState();
        return;
    }

    QModelIndex index = selected.indexes().first();
    QFileInfo fileInfo = fileModel->fileInfo(index);
    if(fileInfo.isDir())
    {
        timeModel->clear();

        state.isWeatherModelFileSelected = false;
        emit updateState();
        return;
    }
    state.isWeatherModelFileSelected = true;

    std::string modelFilePath = fileModel->filePath(index).toStdString();
    std::string timeZone = ui->timeZoneComboBox->currentText().toStdString();
    int timeListSize = 0;

    state.isWeatherModelForecastValid = true;
    const char **timeList = NinjaGetWeatherModelTimeList(ninjaTools, &timeListSize, modelFilePath.c_str(), timeZone.c_str());
    if(timeList == NULL)
    {
        qDebug() << "NinjaGetWeatherModelTimeList: Failed to fill timeList";
        state.isWeatherModelForecastValid = false;
        emit updateState();
    }
    if(timeListSize == 0)
    {
        qDebug() << "NinjaGetWeatherModelTimeList: returned empty timeList";
        state.isWeatherModelForecastValid = false;
        emit updateState();
    }

    timeModel->clear();
    for (int i = 0; i < timeListSize; i++)
    {
        QString timestep = QString::fromUtf8(timeList[i]);
        timeModel->appendRow(new QStandardItem(timestep));
    }

    ui->weatherModelTimeTreeView->selectAll();

    NinjaErr ninjaErr = NinjaFreeWeatherModelTimeList(timeList, timeListSize);
    if(ninjaErr != NINJA_SUCCESS)
    {
        qDebug() << "NinjaFreeWeatherModelTimeList: ninjaErr=" << ninjaErr;
    }

    emit updateState();
}

void WeatherModelInput::weatherModelTimeTreeViewItemSelectionChanged()
{
    AppState& state = AppState::instance();

    state.isWeatherModelTimeSelected = true;
    if(!ui->weatherModelTimeTreeView->selectionModel()->hasSelection())
    {
        state.isWeatherModelTimeSelected = false;
    }

    emit updateState();
}

void WeatherModelInput::weatherModelGroupBoxToggled()
{
    ui->rawWeatherModelOutputCheckBox->setEnabled(ui->weatherModelGroupBox->isChecked());

    if(ui->weatherModelGroupBox->isChecked())
    {
        ui->domainAverageGroupBox->setChecked(false);
        ui->pointInitializationGroupBox->setChecked(false);
    }

    emit updateState();
}

void WeatherModelInput::weatherModelTimeSelectAllButtonClicked()
{
    ui->weatherModelTimeTreeView->selectAll();
}

void WeatherModelInput::weatherModelTimeSelectNoneButtonClicked()
{
    ui->weatherModelTimeTreeView->clearSelection();
}

void WeatherModelInput::pastcastStartDateTimeEditChanged()
{
    if(ui->pastcastEndDateTimeEdit->dateTime() < ui->pastcastStartDateTimeEdit->dateTime())
    {
        ui->pastcastEndDateTimeEdit->setDateTime(ui->pastcastStartDateTimeEdit->dateTime().addSecs(3600));
    }
}

void WeatherModelInput::pastcastEndDateTimeEditChanged()
{
    if(ui->pastcastEndDateTimeEdit->dateTime() < ui->pastcastStartDateTimeEdit->dateTime())
    {
        ui->pastcastStartDateTimeEdit->setDateTime(ui->pastcastEndDateTimeEdit->dateTime().addSecs(-3600));
    }
}

void WeatherModelInput::updateDateTime()
{
    QTimeZone timeZone(ui->timeZoneComboBox->currentText().toUtf8());

    // Update PASTCAST date time info
    QDate minDate(2014, 07, 30);
    QDateTime minUtcDateTime(
        minDate,
        QTime(18, 0),
        QTimeZone("UTC")
    );

    QDateTime minLocalDateTime = minUtcDateTime.toTimeZone(timeZone);

    QDateTime currentLocalDateTime = QDateTime::currentDateTime().toTimeZone(timeZone);
    QDateTime maxLocalDateTime = currentLocalDateTime.addSecs(-3600);
    QTime maxTime = maxLocalDateTime.time();
    maxTime.setHMS(maxTime.hour(), 0, 0, 0);
    maxLocalDateTime.setTime(maxTime);

    ui->pastcastGroupBox->setTitle(
        "Earliest PASTCAST DateTime: "
        + minLocalDateTime.toString("MM/dd/yyyy hh:mm")
        + " " + timeZone.abbreviation(minLocalDateTime)
    );
    ui->pastcastGroupBox->updateGeometry();



    ui->pastcastStartDateTimeEdit->setDisplayFormat("MM/dd/yyyy HH:mm");
    ui->pastcastEndDateTimeEdit->setDisplayFormat("MM/dd/yyyy HH:mm");

    QDateTime maxDisplayTime(maxLocalDateTime.date(), maxLocalDateTime.time(), Qt::LocalTime);
    QDateTime minDisplayTime(minLocalDateTime.date(), minLocalDateTime.time(), Qt::LocalTime);

    ui->pastcastStartDateTimeEdit->setDateTimeRange(minDisplayTime, maxDisplayTime);
    ui->pastcastEndDateTimeEdit->setDateTimeRange(minDisplayTime, maxDisplayTime);
    ui->pastcastStartDateTimeEdit->setDateTime(maxDisplayTime);
    ui->pastcastEndDateTimeEdit->setDateTime(maxDisplayTime);

    // Update selected wx model time series
    QItemSelectionModel *fileSelectionModel = ui->weatherModelFileTreeView->selectionModel();
    if(!fileSelectionModel || !fileSelectionModel->hasSelection())
    {
        return;
    }

    QItemSelectionModel *timeSelectionModel = ui->weatherModelTimeTreeView->selectionModel();
    if(!timeSelectionModel || !timeSelectionModel->hasSelection())
    {
        return;
    }

    QSet<int> rowsSelected;
    for(const QModelIndex &idx : timeSelectionModel->selectedRows())
    {
        rowsSelected.insert(idx.row());
    }

    weatherModelFileTreeViewItemSelectionChanged(
        fileSelectionModel->selection()
    );

    timeSelectionModel = ui->weatherModelTimeTreeView->selectionModel(); // Set since updateTreeView will reset previous assignment
    timeSelectionModel->clearSelection();
    for(int row : rowsSelected)
    {
        QModelIndex idx = timeModel->index(row, 0);
        timeSelectionModel->select(idx, QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
}
