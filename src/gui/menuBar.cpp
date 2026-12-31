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
#include <QApplication>
#include <QSettings>
#include <QSyntaxHighlighter>
#include <QTextBlock>

namespace
{
QPalette darkPalette()
{
    QPalette palette(QColor("#344651"));
    palette.setColor(QPalette::Window, QColor("#202c35"));
    palette.setColor(QPalette::Base, QColor("#15212a"));
    palette.setColor(QPalette::AlternateBase, QColor("#253540"));
    palette.setColor(QPalette::ToolTipBase, QColor("#293b46"));
    palette.setColor(QPalette::ToolTipText, QColor("#edf5fa"));
    palette.setColor(QPalette::Highlight, QColor("#196a7c"));
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::Link, QColor("#79d3ff"));
    palette.setColor(QPalette::LinkVisited, QColor("#c3afff"));
    palette.setColor(QPalette::PlaceholderText, QColor("#a0b5c1"));
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
    {
        palette.setColor(role, QColor("#edf5fa"));
        palette.setColor(QPalette::Disabled, role, QColor("#90a3af"));
    }
    return palette;
}

QString panelStyle(bool dark)
{
    return QStringLiteral(R"(
        QSplitter::handle { background: %1; }
        QSplitter::handle:hover { background: %2; }
        QTreeWidget#treeWidget { selection-background-color: %4; selection-color: %5; }
        QTreeWidget#treeWidget::item {
            padding: 3px 0;
            border-left: 3px solid transparent;
        }
        QTreeWidget#treeWidget::item:hover:!selected { background: %3; }
        QTreeWidget#treeWidget::item:selected {
            background: %4;
            color: %5;
            border-left-color: %2;
        }
        QPushButton {
            min-height: 1.5em;
            padding: 3px 9px;
            border: 1px solid %1;
            border-radius: 5px;
            background: %6;
            color: palette(button-text);
        }
        QPushButton:enabled:hover { background: %3; border-color: %2; }
        QPushButton:enabled:pressed, QPushButton:checked { background: %4; color: %5; }
        QPushButton:disabled { background: palette(window); color: %7; }
        QPushButton#numberOfProcessorsSolveButton:enabled {
            background: #126678;
            border-color: %2;
            color: white;
            font-weight: bold;
        }
        QPushButton#numberOfProcessorsSolveButton:enabled:hover { background: #14778a; }
        QPushButton#numberOfProcessorsSolveButton:enabled:pressed { background: #0c5260; }
        QPushButton#weatherModelDownloadButton:enabled, QPushButton#surfaceInputDownloadButton:enabled,
        QPushButton#elevationInputFileDownloadButton:enabled { border-color: %2; }
        QPushButton:focus, QLineEdit:focus, QComboBox:focus, QAbstractSpinBox:focus {
            outline: 2px solid %2;
            outline-offset: 1px;
        }
        QComboBox, QGroupBox > QAbstractSpinBox, QSpinBox#numberOfProcessorsSpinBox, QGroupBox > QLineEdit {
            min-height: 1.8em;
        }
        QGroupBox > QLineEdit {
            background: palette(base);
            border: 1px solid %1;
            border-radius: 4px;
            padding: 1px 5px;
        }
        QLabel#pointSolverWarning, QLabel#stabilitySolverWarning {
            background: %8;
            color: %9;
            border-left: 5px solid #df941b;
            padding: 10px;
            margin: 5px 5px 0;
        }
        QLabel#stabilitySolverWarning { margin: 0 0 8px; }
        QCheckBox { spacing: 6px; }
        QGroupBox {
            border: 1px solid %1;
            border-radius: 5px;
            margin-top: 0.7em;
            padding-top: 0.4em;
            font-weight: bold;
        }
        QGroupBox::title {
            subcontrol-origin: margin;
            subcontrol-position: top left;
            left: 8px;
            padding: 0 4px;
            background: palette(window);
        }
        QGroupBox::title:enabled { color: %2; }
    )")
        .arg(dark ? "#688391" : "#91a6af", dark ? "#91dce6" : "#126678",
             dark ? "#344651" : "#e7f4f6", dark ? "#196a7c" : "#cde9ee",
             dark ? "#ffffff" : "#123a47", dark ? "#293b46" : "#f8fbfc",
             dark ? "#90a3af" : "#69747b", dark ? "#483414" : "#fff1cd",
             dark ? "#ffe3a3" : "#593600");
}

// The console stores explicit foreground colors. Highlight the existing text
// without editing the document or losing the original colors on theme changes.
class DarkConsole : public QSyntaxHighlighter
{
public:
    using QSyntaxHighlighter::QSyntaxHighlighter;

    void highlightBlock(const QString &text) override
    {
        const auto block = currentBlock();
        if (text.isEmpty() || block.begin().atEnd()) return;
        const auto color = block.begin().fragment().charFormat().foreground().color();
        QColor ink("#edf5fa");
        if (color == Qt::red) ink = QColor("#ff9797");
        else if (color == Qt::blue) ink = QColor("#89caff");
        else if (color == Qt::darkGreen) ink = QColor("#77d9a5");
        else if (color == QColor(255, 140, 0)) ink = QColor("#ffc278");
        setFormat(0, text.size(), ink);
    }
};

QFont largerFont(QFont font)
{
    if(font.pointSizeF() > 0)
        font.setPointSizeF(font.pointSizeF() + 2);
    else
        font.setPixelSize(font.pixelSize() + 3);
    return font;
}

void setupAppearance(Ui::MainWindow *ui, MapBridge *bridge)
{
    auto *window = ui->centralwidget->window();
    const auto menuFont = largerFont(ui->menuBar->font());
    ui->menuBar->setFont(menuFont);
    for(auto *menu : ui->menuBar->findChildren<QMenu *>())
        menu->setFont(menuFont);
    const auto navigationFont = largerFont(ui->treeWidget->font());
    ui->treeWidget->setFont(navigationFont);
    ui->consoleTextEdit->setFont(largerFont(ui->consoleTextEdit->font()));
    const auto fontSize = [](const QFont &font) {
        return font.pointSizeF() > 0 ? QStringLiteral("%1pt").arg(font.pointSizeF())
                                     : QStringLiteral("%1px").arg(font.pixelSize());
    };
    ui->inputsStackedWidget->setStyleSheet(
        QStringLiteral("QWidget { font-size: %1; } "
                       "QLabel#domainAreaLabel { font-size: %2; font-weight: normal; }")
            .arg(fontSize(navigationFont), fontSize(ui->inputsStackedWidget->font())));

    auto heading = navigationFont;
    heading.setBold(true);
    for(int i = 0; i < ui->treeWidget->topLevelItemCount(); ++i)
        ui->treeWidget->topLevelItem(i)->setFont(0, heading);

    auto *action = ui->optionsMenu->addAction(QApplication::translate("MenuBar", "&Dark mode"));
    action->setCheckable(true);
    auto *console = new DarkConsole(window);
    const auto originalApp = QApplication::palette();
    const auto originalWindow = window->palette();
    const auto originalConsole = ui->consoleTextEdit->palette();
    const auto originalLegend = ui->stationLegend->text();
    const QString app = QStringLiteral("WindNinja-") + NINJA_VERSION_STRING;
    QObject::connect(action, &QAction::toggled, window, [=](bool enabled) {
        const auto palette = darkPalette();
        QApplication::setPalette(enabled ? palette : originalApp);
        // Designer sets explicit palettes on both of these widgets.
        window->setPalette(enabled ? palette : originalWindow);
        ui->consoleTextEdit->setPalette(enabled ? palette : originalConsole);
        ui->centralwidget->setStyleSheet(panelStyle(enabled));
        console->setDocument(enabled ? ui->consoleTextEdit->document() : nullptr);
        ui->stationLegend->setText(enabled ? QString(originalLegend).replace("#1263bd", "#89caff")
                                                                   .replace("#13804b", "#77d9a5")
                                           : originalLegend);
        bridge->setDarkMode(enabled);
        QSettings(QSettings::UserScope, "Firelab", app).setValue("darkMode", enabled);
    });
    if (QSettings(QSettings::UserScope, "Firelab", app).value("darkMode", true).toBool())
        action->setChecked(true);
    else
        ui->centralwidget->setStyleSheet(panelStyle(false));
}
} // namespace

MenuBar::MenuBar(Ui::MainWindow* ui, MapBridge *mapBridge, QObject* parent)
    : QObject(parent), mapBridge(mapBridge), ui(ui)
{
    char **options = nullptr;
    const char *tmp = NinjaFindBinDir(options);
    dataPath = QDir(QString::fromUtf8(tmp));

    // QMenu fileMenu "File" actions
    // connect(ui->newProjectAction, &QAction::triggered, this, &MenuBar::newProjectActionTriggered);
    // connect(ui->openProjectAction, &QAction::triggered, this, &MenuBar::openProjectActionTriggered);
    // connect(ui->exportSolutionAction, &QAction::triggered, this, &MenuBar::exportSolutionActionTriggered);
    // connect(ui->closeProjectAction, &QAction::triggered, this, &MenuBar::closeProjectActionTriggered);
    connect(ui->exitWindNinjaAction, &QAction::triggered, ui->centralwidget->window(), &QWidget::close);

    // QMenu optionsMenu "Options" actions
    //connect(ui->enableConsoleOutputAction, &QAction::toggled, ui->consoleDockWidget, &QDockWidget::setVisible);
    //connect(ui->consoleDockWidget, &QDockWidget::visibilityChanged, ui->enableConsoleOutputAction, &QAction::setChecked);  // if closed from the QDockWidget itself, unchecks the menuAction
    connect(ui->writeConsoleOutputAction, &QAction::triggered, this, &MenuBar::writeConsoleOutputActionTriggered);

    ui->optionsMenu->addAction(tr("Save map snapshot…"), this, &MenuBar::snapshotRequested);
    ui->optionsMenu->addSeparator();
    setupAppearance(ui, mapBridge);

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
    const QStringList files = QFileDialog::getOpenFileNames(
        ui->centralwidget, tr("Load Previous Run"), ui->outputDirectoryLineEdit->text(),
        tr("WindNinja wind fields (*.fgbz)"));
    if (!files.isEmpty())
        mapBridge->loadPreviousRuns(files);
}
