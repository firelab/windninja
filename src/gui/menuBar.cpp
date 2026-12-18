 /******************************************************************************
 *
 * $Id$
 *
 * Project:  WindNinja Qt GUI
 * Purpose:  Hands GUI related logic for the Menu Bar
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

#include "menuBar.h"
#include <QWebEngineSettings>

MenuBar::MenuBar(Ui::MainWindow* ui, QWebEngineView *webEngineView, QObject* parent)
     : QObject(parent),
     ui(ui),
     webEngineView(webEngineView)
{
    char ** options;
    const char * tmp = NinjaFindBinDir(options);
    dataPath = QDir(QString::fromUtf8(tmp));

    // QMenu fileMenu "File" actions
    // connect(ui->newProjectAction, &QAction::triggered, this, &MenuBar::newProjectActionTriggered);
    // connect(ui->openProjectAction, &QAction::triggered, this, &MenuBar::openProjectActionTriggered);
    // connect(ui->exportSolutionAction, &QAction::triggered, this, &MenuBar::exportSolutionActionTriggered);
    // connect(ui->closeProjectAction, &QAction::triggered, this, &MenuBar::closeProjectActionTriggered);
    connect(ui->exitWindNinjaAction, &QAction::triggered, this, &QCoreApplication::quit);  // exit the entire app

    // QMenu optionsMenu "Options" actions
    //connect(ui->enableConsoleOutputAction, &QAction::toggled, ui->consoleDockWidget, &QDockWidget::setVisible);
    //connect(ui->consoleDockWidget, &QDockWidget::visibilityChanged, ui->enableConsoleOutputAction, &QAction::setChecked);  // if closed from the QDockWidget itself, unchecks the menuAction
    connect(ui->writeConsoleOutputAction, &QAction::triggered, this, &MenuBar::writeConsoleOutputActionTriggered);

    // QMenu toolsMenu "Tools" actions
    ui->toolsMenu->addAction(tr("Wind vector preview (MapLibre)…"), this, [this] {
        // Keep the experimental viewer independent of the simulation map and its WebChannel.
        auto *preview = new QWebEngineView(this->webEngineView->window());
        preview->setWindowFlag(Qt::Window);
        preview->setAttribute(Qt::WA_DeleteOnClose);
        preview->setWindowTitle(tr("WindNinja — Wind vector preview"));
        preview->resize(1100, 760);
        preview->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, true);
        preview->setUrl(QUrl("qrc:///map/preview.html"));
        preview->show();
    });
    //connect(ui->resampleDataAction, &QAction::triggered, this, &MenuBar::resampleDataActionTriggered);
    connect(ui->writeBlankStationFileAction, &QAction::triggered, this, &MenuBar::writeBlankStationFileActionTriggered);
    connect(ui->setConfigurationOptionAction, &QAction::triggered, this, &MenuBar::setConfigurationOptionActionTriggered);

    // QMenu helpMenu "Help" actions
    // sub QMenu displayingShapeFilesMenu "Displaying Shapefiles" actions
    connect(ui->displayArcGISProGuideAction, &QAction::triggered, this, &MenuBar::displayArcGISProGuideActionTriggered);

    // sub QMenu tutorialsMenu "Tutorials" actions
    connect(ui->displayTutorial1Action, &QAction::triggered, this, &MenuBar::displayTutorial1ActionTriggered);
    connect(ui->displayTutorial2Action, &QAction::triggered, this, &MenuBar::displayTutorial2ActionTriggered);
    connect(ui->displayTutorial3Action, &QAction::triggered, this, &MenuBar::displayTutorial3ActionTriggered);
    connect(ui->displayTutorial4Action, &QAction::triggered, this, &MenuBar::displayTutorial4ActionTriggered);

    // sub QMenu instructionsMenu "Instructions" actions
    connect(ui->displayDemDownloadInstructionsAction, &QAction::triggered, this, &MenuBar::displayDemDownloadInstructionsActionTriggered);
    connect(ui->displayFetchDemInstructionsAction, &QAction::triggered, this, &MenuBar::displayFetchDemInstructionsActionTriggered);
    connect(ui->displayCommandLineInterfaceInstructionsAction, &QAction::triggered, this, &MenuBar::displayCommandLineInterfaceInstructionsActionTriggered);

    // remaining non-sub QMenu actions
    connect(ui->aboutWindNinjaAction, &QAction::triggered, this, &MenuBar::aboutWindNinjaActionTriggered);
    connect(ui->citeWindNinjaAction, &QAction::triggered, this, &MenuBar::citeWindNinjaActionTriggered);
    connect(ui->supportEmailAction, &QAction::triggered, this, &MenuBar::supportEmailActionTriggered);
    connect(ui->submitBugReportAction, &QAction::triggered, this, &MenuBar::submitBugReportActionTriggered);
    //connect(ui->aboutQtAction, &QAction::triggered, this, &QApplication::aboutQt);
    connect(ui->enableConsoleOutputAction, &QAction::toggled, this, &MenuBar::enableConsoleOutputActionToggled);

    connect(ui->loadMapVisualizationAction, &QAction::triggered, this, &MenuBar::loadMapVisualizationActionTriggered);
}

// void MenuBar::newProjectActionTriggered()
// {
//     emit writeToConsoleSignal("MenuBar: newProject() triggered");
// }

// void MenuBar::openProjectActionTriggered()
// {
//     emit writeToConsoleSignal("MenuBar: openProject() triggered");
// }

// void MenuBar::exportSolutionActionTriggered()
// {
//     emit writeToConsoleSignal("MenuBar: exportSolution() triggered");
// }

// void MenuBar::closeProjectActionTriggered()
// {
//     emit writeToConsoleSignal("MenuBar: closeProject() triggered");
// }

void MenuBar::writeConsoleOutputActionTriggered()
{
    QString fileName = QFileDialog::getSaveFileName(
        ui->centralwidget,
        tr("Save Console Output"),
        "console-output.txt",
        tr("Text Files (*.txt)")
        );

    if (!fileName.isEmpty())
    {
        QDateTime currentTime = QDateTime::currentDateTime();
        emit writeToConsoleSignal("writing console output to " + fileName, Qt::darkGreen);
        emit writeToConsoleSignal("current time is " + currentTime.toString("MM/dd/yyyy hh:mm:ss t"), Qt::darkGreen);

        QFile file(fileName);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        {
            emit writeToConsoleSignal("Cannot open " + fileName + " for writing.", Qt::red);
            return;
        }

        QTextStream out(&file);
        out << ui->consoleTextEdit->toPlainText();
    }
}

void MenuBar::writeBlankStationFileActionTriggered()
{
    QString fileName = QFileDialog::getSaveFileName(
        ui->centralwidget,
        tr("Save Blank Station File"),
        "stations.csv",
        tr("Text Files (*.csv)")
        );

    if(!fileName.isEmpty())
    {
        emit writeToConsoleSignal("writing blank station file to " + fileName, Qt::darkGreen);

        char** papszOptions = nullptr;
        int ninjaErr = NinjaWriteBlankWxStationFile(fileName.toStdString().c_str(), papszOptions);
        if(ninjaErr != NINJA_SUCCESS)
        {
            qDebug() << "NinjaWriteBlankWxStationFile: ninjaErr=" << ninjaErr;
            emit writeToConsoleSignal("failed to write blank station file!", Qt::red);
        }
    }
}

void MenuBar::setConfigurationOptionActionTriggered()
{
    setConfigurationOptionDialog configDialog;

    if (configDialog.exec() == QDialog::Rejected)
        return;

    QString key = configDialog.getKey();
    QString val = configDialog.getValue();

    if (key.isEmpty())
        return;

    qDebug() << "Setting configuration option "+key+"="+val;
    emit writeToConsoleSignal("Setting configuration option " + key + "=" + val);

    CPLSetConfigOption(
        key.toUtf8().constData(),
        val.isEmpty() ? nullptr : val.toUtf8().constData()
        );
}

void MenuBar::displayArcGISProGuideActionTriggered()
{
    QString displayFile = dataPath.absoluteFilePath("../share/windninja/doc/displaying_wind_vectors_in_ArcGIS_Pro.pdf");
    displayFile = QDir::cleanPath(displayFile);

    emit writeToConsoleSignal("Opening " + displayFile);
    if(!QDesktopServices::openUrl(QUrl(displayFile)))
    {
        QMessageBox::warning(
            ui->centralwidget,
            tr("Broken Link."),
            tr("The link to the tutorial is broken, you can get to it through the Start Menu."),
            QMessageBox::Ok
            );
    }
}
void MenuBar::displayTutorial1ActionTriggered()
{
    QString displayFile = dataPath.absoluteFilePath("../share/windninja/doc/tutorials/WindNinja_tutorial1.pdf");
    displayFile = QDir::cleanPath(displayFile);

    emit writeToConsoleSignal("Opening " + displayFile);
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(displayFile)))
    {
        QMessageBox::warning(
            ui->centralwidget,
            tr("Broken Link"),
            tr("The link to the tutorial is broken. You can access it through the Start Menu."),
            QMessageBox::Ok
            );
    }
}

void MenuBar::displayTutorial2ActionTriggered()
{
    QString displayFile = dataPath.absoluteFilePath("../share/windninja/doc/tutorials/WindNinja_tutorial2.pdf");
    displayFile = QDir::cleanPath(displayFile);

    emit writeToConsoleSignal("Opening " + displayFile);
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(displayFile)))
    {
        QMessageBox::warning(
            ui->centralwidget,
            tr("Broken Link"),
            tr("The link to the tutorial is broken. You can access it through the Start Menu."),
            QMessageBox::Ok
            );
    }
}

void MenuBar::displayTutorial3ActionTriggered()
{
    QString displayFile = dataPath.absoluteFilePath("../share/windninja/doc/tutorials/WindNinja_tutorial3.pdf");
    displayFile = QDir::cleanPath(displayFile);

    emit writeToConsoleSignal("Opening " + displayFile);
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(displayFile)))
    {
        QMessageBox::warning(
            ui->centralwidget,
            tr("Broken Link"),
            tr("The link to the tutorial is broken. You can access it through the Start Menu."),
            QMessageBox::Ok
            );
    }
}

void MenuBar::displayTutorial4ActionTriggered()
{
    QString displayFile = dataPath.absoluteFilePath("../share/windninja/doc/tutorials/WindNinja_tutorial4.pdf");
    displayFile = QDir::cleanPath(displayFile);

    emit writeToConsoleSignal("Opening " + displayFile);
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(displayFile)))
    {
        QMessageBox::warning(
            ui->centralwidget,
            tr("Broken Link"),
            tr("The link to the tutorial is broken. You can access it through the Start Menu."),
            QMessageBox::Ok
            );
    }
}

void MenuBar::displayDemDownloadInstructionsActionTriggered()
{
    QString displayFile = dataPath.absoluteFilePath("../share/windninja/doc/download_elevation_file.pdf");
    displayFile = QDir::cleanPath(displayFile);

    emit writeToConsoleSignal("Opening " + displayFile);
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(displayFile)))
    {
        QMessageBox::warning(
            ui->centralwidget,
            tr("Broken Link"),
            tr("The link to the tutorial is broken. You can access it through the Start Menu."),
            QMessageBox::Ok
            );
    }
}

void MenuBar::displayFetchDemInstructionsActionTriggered()
{
    QString displayFile = dataPath.absoluteFilePath("../share/windninja/doc/fetch_dem_instructions.pdf");
    displayFile = QDir::cleanPath(displayFile);

    emit writeToConsoleSignal("Opening " + displayFile);
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(displayFile)))
    {
        QMessageBox::warning(
            ui->centralwidget,
            tr("Broken Link"),
            tr("The link to the tutorial is broken. You can access it through the Start Menu."),
            QMessageBox::Ok
            );
    }
}

void MenuBar::displayCommandLineInterfaceInstructionsActionTriggered()
{
    QString displayFile = dataPath.absoluteFilePath("../share/windninja/doc/CLI_instructions.pdf");
    displayFile = QDir::cleanPath(displayFile);

    emit writeToConsoleSignal("Opening " + displayFile);
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(displayFile)))
    {
        QMessageBox::warning(
            ui->centralwidget,
            tr("Broken Link"),
            tr("The link to the tutorial is broken. You can access it through the Start Menu."),
            QMessageBox::Ok
            );
    }
}

void MenuBar::aboutWindNinjaActionTriggered()
{
    QString aboutText = "<h2>WindNinja</h2>\n";

    aboutText.append("<p><h4>Version:</h4>" + QString(NINJA_VERSION_STRING) + "</p>");

    aboutText.append("<p><h4>Git Commit:</h4>" + QString(NINJA_SCM_VERSION) + "</p>");

    aboutText.append("<p><h4>Release Date:</h4>" + QString(NINJA_RELEASE_DATE) + "</p>");

    aboutText.append("<p><h4>Developed by:</h4><p>Jason Forthofer<br/> " \
                                                 "Natalie Wagenbrenner<br/>" \
                                                 "Kyle Shannon<br/>" \
                                                 "Loren Atwood<br/>" \
                                                 "Mason Willman"); \

    aboutText.append("<p>Missoula Fire Sciences Laboratory<br/>");
    aboutText.append("Rocky Mountain Research Station<br/>");
    aboutText.append("USDA Forest Service<br/>");
    aboutText.append("5775 Highway 10 W.<br/>");
    aboutText.append("Missoula, MT 59808</p>");

    aboutText.append("<p><a href=\"https://github.com/firelab/windninja/blob/master/CONTRIBUTORS\">Contributors</a></p>");
    aboutText.append("<h4>Sponsored By:</h4>");
    aboutText.append("USDA Forest Service<br/>");
    aboutText.append("Center for Environmental Management of Military Lands at Colorado State University<br/>");
    aboutText.append("Joint Fire Sciences Program<br/>");
    aboutText.append("Washington State University</p>");
    aboutText.append("<p><a href=\"https://github.com/firelab/windninja/blob/master/CREDITS.md\">Special Thanks</a></p>");
    aboutText.append("<br/>");

    QMessageBox::about(
        ui->centralwidget,
        tr("About WindNinja"),
        aboutText
        );
}

void MenuBar::citeWindNinjaActionTriggered()
{
    QString citeText = "<h4>To cite WindNinja in a publication use:</h4>";

    citeText.append("Forthofer, J.M., Butler, B.W., Wagenbrenner, N.S., 2014. A comparison ");
    citeText.append("of three approaches for simulating fine-scale surface winds in ");
    citeText.append("support of wildland fire management. Part I. Model formulation and ");
    citeText.append("comparison against measurements. International Journal of Wildland ");
    citeText.append("Fire, 23:969-931. doi: 10.1071/WF12089.");

    citeText.append("<h4>For additional WindNinja publications visit:</h4>");

    citeText.append("<p><a href=\"https://ninjastorm.firelab.org/windninja/publications/\">https://ninjastorm.firelab.org/windninja/publications</a></p>");

    QMessageBox::about(
        ui->centralwidget,
        tr("Cite WindNinja"),
        citeText
        );
}

void MenuBar::supportEmailActionTriggered()
{
    QUrl mailto("mailto:wind.ninja.support@gmail.com?subject=[windninja-support]");
    if (!QDesktopServices::openUrl(mailto)) {
        QMessageBox::warning(
            ui->centralwidget,
            tr("Email Error"),
            tr("Unable to open your default email client."),
            QMessageBox::Ok
            );
    }}

void MenuBar::submitBugReportActionTriggered()
{
    QUrl bugUrl("https://github.com/firelab/windninja/issues/new");
    if (!QDesktopServices::openUrl(bugUrl))
    {
        QMessageBox::warning(
            ui->centralwidget,
            tr("Network Error"),
            tr("Unable to open the bug report page. Please check your internet connection."),
            QMessageBox::Ok
            );
    }
}

void MenuBar::enableConsoleOutputActionToggled(bool toggled)
{
    ui->consoleTextEdit->setVisible(toggled);
}

void MenuBar::loadMapVisualizationActionTriggered()
{
    QString dir = ui->outputDirectoryLineEdit->text();

    QStringList files = QFileDialog::getOpenFileNames(
        ui->centralwidget,
        "Select files",
        dir,
        "WindNinja Files (*.kml *.fgbz);;KML Files (*.kml);;FlatGeoBuf Zip Files (*.fgbz)"
        );

    if (files.empty())
    {
        return;
    }
    else if (files.size() > 5)
    {
        QMessageBox::StandardButton result = QMessageBox::warning(
            ui->centralwidget,
            "Memory Usage Warning",
            QString(
                "Loading many simulations or large simulation files can use a "
                "significant amount of system memory.\n\n"
                "If available system memory is exhausted, WindNinja may become unresponsive "
                "or crash.\n\n"
                "If you encounter performance issues, try loading fewer simulations "
                "or outputs with lower resolutions"
            ),
            QMessageBox::Cancel | QMessageBox::Ok
        );

        if (result == QMessageBox::Cancel)
        {
            return;
        }
    }

    progress = new QProgressDialog("Loading map visualization files...", QString(), 0, 0, ui->centralwidget);
    progress->setWindowModality(Qt::ApplicationModal);
    progress->setMinimumDuration(0);
    progress->setValue(0);

    for (const QString &outFileStr : files)
    {
        qDebug() << "Map visualization outFile =" << outFileStr;

        QString filePath = QUrl::fromLocalFile(outFileStr).toString();
        QFileInfo info(outFileStr);
        QString fileName = info.fileName();
        qDebug() << "file url =" << filePath;
        QString jsCall = QString("loadSimulation('%1', '%2');").arg(filePath, fileName);
        webEngineView->page()->runJavaScript(jsCall);
    }
}

void MenuBar::mapVisualizationLoadFinished()
{
    if (progress)
    {
        progress->close();
        progress->deleteLater();
        progress = nullptr;
    }

    qDebug() << "Map visualization loading finished";
}
