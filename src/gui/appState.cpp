 /******************************************************************************
 *
 * $Id$
 *
 * Project:  WindNinja Qt GUI
 * Purpose:  Stores the states for inputs in the GUI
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

#include "appState.h"
#include <QIconEngine>
#include <QPainter>

namespace
{
enum class NavigationStatus
{
    Ready,
    Warning,
    Invalid,
    Inactive
};

class StatusIconEngine final : public QIconEngine
{
public:
    explicit StatusIconEngine(NavigationStatus status)
        : status(status)
    {
    }

    QIconEngine *clone() const override
    {
        return new StatusIconEngine(status);
    }

    void paint(QPainter *target, const QRect &rect, QIcon::Mode mode, QIcon::State) override
    {
        QPainter &painter = *target;
        painter.save();
        const qreal side = qMin(rect.width(), rect.height());
        painter.translate(rect.x() + (rect.width() - side) / 2, rect.y() + (rect.height() - side) / 2);
        painter.scale(side / 16, side / 16);
        if(mode == QIcon::Disabled)
            painter.setOpacity(painter.opacity() * 0.45);
        painter.setBrush(Qt::NoBrush);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(Qt::white, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QRectF bounds(1, 1, 14, 14);
        switch(status)
        {
        case NavigationStatus::Ready:
            painter.setBrush(QColor("#13785b"));
            painter.drawEllipse(bounds);
            painter.drawPolyline(QPolygonF{{4, 8}, {7, 11}, {12, 5.5}});
            break;
        case NavigationStatus::Warning:
            painter.setBrush(QColor("#ffca61"));
            painter.setPen(QPen(QColor("#573700"), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter.drawPolygon(QPolygonF{{8, 1}, {15, 14}, {1, 14}});
            painter.drawLine(8, 6, 8, 9);
            painter.drawPoint(8, 12);
            break;
        case NavigationStatus::Invalid:
            painter.setBrush(QColor("#be3d4c"));
            painter.drawEllipse(bounds);
            painter.drawLine(QLineF(5.5, 5.5, 10.5, 10.5));
            painter.drawLine(QLineF(5.5, 10.5, 10.5, 5.5));
            break;
        case NavigationStatus::Inactive:
            painter.setPen(QPen(QColor("#8096a1"), 1.5));
            painter.drawEllipse(QPointF(8, 8), 3, 3);
            break;
        }
        painter.restore();
    }

private:
    NavigationStatus status;
};

QIcon statusIcon(NavigationStatus status)
{
    return QIcon(new StatusIconEngine(status));
}
} // namespace

AppState& AppState::instance()
{
    static AppState s;
    return s;
}

AppState::AppState()
    : tickIcon(statusIcon(NavigationStatus::Ready)),
      warnIcon(statusIcon(NavigationStatus::Warning)),
      crossIcon(statusIcon(NavigationStatus::Invalid)),
      bulletIcon(statusIcon(NavigationStatus::Inactive))
{}

void AppState::setUi(Ui::MainWindow* mainWindowUi)
{
    ui = mainWindowUi;
    if(!ui)
        return;

    const auto updateCompatibility = [form = ui](bool momentum)
    {
        if(momentum)
        {
            form->stabilityCheckBox->setChecked(false);
            form->pointInitializationGroupBox->setChecked(false);
        }
        form->stabilityCheckBox->setDisabled(momentum);
        form->pointInitializationGroupBox->setDisabled(momentum);
        form->stabilitySolverWarning->setVisible(momentum);
        form->pointSolverWarning->setVisible(momentum);
        form->stationSummary->setHidden(momentum);
        form->stabilityCheckBox->setToolTip(momentum ? form->stabilitySolverWarning->text() : QString());
        form->pointInitializationGroupBox->setToolTip(momentum ? form->pointSolverWarning->text() : QString());
    };
    updateCompatibility(ui->momentumSolverCheckBox->isChecked());
    connect(ui->momentumSolverCheckBox, &QCheckBox::toggled, ui->centralwidget, updateCompatibility);

    auto *inputs = ui->treeWidget->topLevelItem(1);
    connect(ui->treeWidget, &QTreeWidget::itemDoubleClicked, ui->centralwidget,
            [form = ui, inputs](QTreeWidgetItem *item, int)
            {
                if(item == inputs->child(2))
                    form->stabilityCheckBox->click();
                else if(item == inputs->child(3)->child(1) && form->pointInitializationGroupBox->isEnabled())
                    form->pointInitializationGroupBox->setChecked(true);
            });
}

void AppState::setState()
{
    updateSolverMethodologyState();
    updateSurfaceInputState();
    updateDiurnalInputState();
    updateStabilityInputState();
    updateDomainAverageInputState();
    updatePointInitializationInputState();
    updateWeatherModelInputState();
    updateGoogleEarthOutputState();
    updateFireBehaviorAsciiOutputState();
    updateFireBehaviorGeoTiffOutputState();
    updateShapeFilesOutputState();
    updateGeoSpatialPDFFilesOutputState();
    updateVTKFilesOutputState();
    updateMapVisualizationOutputState();
}

void AppState::updateSolverMethodologyState()
{
    if(ui->massSolverCheckBox->isChecked())
    {
        isSolverMethodologyValid = true;
        ui->treeWidget->topLevelItem(0)->setIcon(0, tickIcon);
        ui->treeWidget->topLevelItem(0)->setToolTip(0, "Using Conservation of Mass solver");
        ui->treeWidget->topLevelItem(0)->child(0)->setIcon(0, tickIcon);
        ui->treeWidget->topLevelItem(0)->child(0)->setToolTip(0, "Conservation of Mass selected");
        ui->treeWidget->topLevelItem(0)->child(1)->setIcon(0, bulletIcon);
        ui->treeWidget->topLevelItem(0)->child(1)->setToolTip(0, "Conservation of Mass and Momentum not selected");
    }
    else if(ui->momentumSolverCheckBox->isChecked())
    {
        isSolverMethodologyValid = true;
        ui->treeWidget->topLevelItem(0)->setToolTip(1, "Using Conservation of Mass and Momentum solver");
        ui->treeWidget->topLevelItem(0)->setIcon(0, tickIcon);
        ui->treeWidget->topLevelItem(0)->child(1)->setIcon(0, tickIcon);
        ui->treeWidget->topLevelItem(0)->child(1)->setToolTip(0, "Conservation of Mass and Momentum selected");
        ui->treeWidget->topLevelItem(0)->child(0)->setIcon(0, bulletIcon);
        ui->treeWidget->topLevelItem(0)->child(0)->setToolTip(0, "Conservation of Mass not selected");
    }
    else
    {
        isSolverMethodologyValid = false;
        ui->treeWidget->topLevelItem(0)->setIcon(0, crossIcon);
        ui->treeWidget->topLevelItem(0)->setToolTip(0,"Select a solver");
        ui->treeWidget->topLevelItem(0)->child(0)->setIcon(0, bulletIcon);
        ui->treeWidget->topLevelItem(0)->child(0)->setToolTip(0, "Conservation of Mass not selected");
        ui->treeWidget->topLevelItem(0)->child(1)->setIcon(0, bulletIcon);
        ui->treeWidget->topLevelItem(0)->child(1)->setToolTip(0, "Conservation of Mass and Momentum not selected");
    }

    updateOverallState();
}

void AppState::updateSurfaceInputState()
{
    if(ui->elevationInputFileLineEdit->text() == "")
    {
        isSurfaceInputValid = false;
        ui->treeWidget->topLevelItem(1)->child(0)->setIcon(0, crossIcon);
        ui->treeWidget->topLevelItem(1)->child(0)->setToolTip(0, "Surface Input File not selected");
    }
    else
    {
        isSurfaceInputValid = true;
        ui->treeWidget->topLevelItem(1)->child(0)->setIcon(0, tickIcon);
        ui->treeWidget->topLevelItem(1)->child(0)->setToolTip(0, "Valid");
    }

    updateDomainAverageInputState();
    updatePointInitializationInputState();
    updateWeatherModelInputState();
}

void AppState::updateDiurnalInputState()
{
    if(ui->diurnalCheckBox->isChecked())
    {
        isDiurnalValid = true;
        ui->treeWidget->topLevelItem(1)->child(1)->setIcon(0, tickIcon);
        ui->treeWidget->topLevelItem(1)->child(1)->setToolTip(0, "Valid");
    }
    else
    {
        isDiurnalValid = false;
        ui->treeWidget->topLevelItem(1)->child(1)->setIcon(0, bulletIcon);
        ui->treeWidget->topLevelItem(1)->child(1)->setToolTip(0, "No Diurnal Input");
    }

    updateDomainAverageInputState();
}

void AppState::updateStabilityInputState()
{
    if(ui->stabilityCheckBox->isChecked())
    {
        isStabilityValid = true;
        ui->treeWidget->topLevelItem(1)->child(2)->setIcon(0, tickIcon);
        ui->treeWidget->topLevelItem(1)->child(2)->setToolTip(0, "Valid");
    }
    else
    {
        isStabilityValid = false;
        ui->treeWidget->topLevelItem(1)->child(2)->setIcon(0, bulletIcon);
        ui->treeWidget->topLevelItem(1)->child(2)->setToolTip(0, "No Stability Input");
    }

    updateDomainAverageInputState();
}

void AppState::updateDomainAverageInputState()
{
    if(ui->domainAverageGroupBox->isChecked())
    {
        if(!isSurfaceInputValid)
        {
            isDomainAverageInitializationValid = false;
            ui->treeWidget->topLevelItem(1)->child(3)->child(0)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(1)->child(3)->child(0)->setToolTip(0, "Check Surface Input");
        }
        else
        {
            if(DomainAvgTableNumRuns == 0)
            {
                if(ui->diurnalCheckBox->isChecked() == false)
                {
                    isDomainAverageInitializationValid = false;
                    ui->treeWidget->topLevelItem(1)->child(3)->child(0)->setIcon(0, crossIcon);
                    ui->treeWidget->topLevelItem(1)->child(3)->child(0)->setToolTip(0, "No runs have been added, diurnal is not active");
                }
                else // if(ui->diurnalCheckBox->isChecked() == true)
                {
                    isDomainAverageInitializationValid = true;
                    ui->treeWidget->topLevelItem(1)->child(3)->child(0)->setIcon(0, warnIcon);
                    ui->treeWidget->topLevelItem(1)->child(3)->child(0)->setToolTip(0, "No runs have been added, one run will be done at speed = 0, dir = 0 while using diurnal");
                }
            }
            else // if(DomainAvgTableNumRuns != 0)
            {
                if(DomainAvgTableNumZeroRuns == 0)
                {
                    isDomainAverageInitializationValid = true;
                    ui->treeWidget->topLevelItem(1)->child(3)->child(0)->setIcon(0, tickIcon);
                    ui->treeWidget->topLevelItem(1)->child(3)->child(0)->setToolTip(0, QString::number(DomainAvgTableNumRuns)+" runs");
                }
                else // if(DomainAvgTableNumZeroRuns != 0)
                {
                    if(ui->diurnalCheckBox->isChecked() == true)
                    {
                        isDomainAverageInitializationValid = true;
                        ui->treeWidget->topLevelItem(1)->child(3)->child(0)->setIcon(0, warnIcon);
                        ui->treeWidget->topLevelItem(1)->child(3)->child(0)->setToolTip(0, QString::number(DomainAvgTableNumRuns)+" runs have been added, detecting "+QString::number(DomainAvgTableNumZeroRuns)+" zero wind speed runs, diurnal is active so will continue the runs");
                    }
                    else // if(ui->diurnalCheckBox->isChecked() == false)
                    {
                        isDomainAverageInitializationValid = false;
                        ui->treeWidget->topLevelItem(1)->child(3)->child(0)->setIcon(0, crossIcon);
                        ui->treeWidget->topLevelItem(1)->child(3)->child(0)->setToolTip(0, QString::number(DomainAvgTableNumRuns)+" runs have been added, but detecting "+QString::number(DomainAvgTableNumZeroRuns)+" zero wind speed runs without diurnal being active");
                    }
                }
            }
        }
    }
    else
    {
        isDomainAverageInitializationValid = false;
        ui->treeWidget->topLevelItem(1)->child(3)->child(0)->setIcon(0, bulletIcon);
        ui->treeWidget->topLevelItem(1)->child(3)->child(0)->setToolTip(0, "Not selected");
    }

    updateInputState();
}

void AppState::updatePointInitializationInputState()
{
    auto *item = ui->treeWidget->topLevelItem(1)->child(3)->child(1);
    const bool enabled = ui->pointInitializationGroupBox->isChecked();
    isPointInitializationValid = enabled && isSurfaceInputValid && isStationTimeValid && isStationSelected;
    item->setIcon(0, !enabled ? bulletIcon : isPointInitializationValid ? tickIcon : crossIcon);
    if (!enabled)
        item->setToolTip(0, "Not selected");
    else if (!isSurfaceInputValid)
        item->setToolTip(0, "Check Surface Input");
    else if (!isStationTimeValid)
        item->setToolTip(0, "Check station simulation times");
    else if (!isStationSelected)
        item->setToolTip(0, "Select map stations or local CSV files");
    else
        item->setToolTip(0, "Valid");

    updateInputState();
}

void AppState::updateWeatherModelInputState()
{
    if(ui->weatherModelGroupBox->isChecked())
    {
        if(!isSurfaceInputValid)
        {
            isWeatherModelInitializationValid = false;
            ui->treeWidget->topLevelItem(1)->child(3)->child(2)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(1)->child(3)->child(2)->setToolTip(0, "Check Surface Input");
        }
        else
        {
            if(!isWeatherModelFileSelected)
            {
                isWeatherModelInitializationValid = false;
                ui->treeWidget->topLevelItem(1)->child(3)->child(2)->setIcon(0, crossIcon);
                ui->treeWidget->topLevelItem(1)->child(3)->child(2)->setToolTip(0, "No Forecast file selected");
            }
            else if(!isWeatherModelForecastValid)
            {
                isWeatherModelInitializationValid = false;
                ui->treeWidget->topLevelItem(1)->child(3)->child(2)->setIcon(0, crossIcon);
                ui->treeWidget->topLevelItem(1)->child(3)->child(2)->setToolTip(0, "Invalid Forecast data detected");
            }
            else if(!isWeatherModelTimeSelected)
            {
                isWeatherModelInitializationValid = false;
                ui->treeWidget->topLevelItem(1)->child(3)->child(2)->setIcon(0, crossIcon);
                ui->treeWidget->topLevelItem(1)->child(3)->child(2)->setToolTip(0, "Forecast time not selected");
            }
            else
            {
                isWeatherModelInitializationValid = true;
                ui->treeWidget->topLevelItem(1)->child(3)->child(2)->setIcon(0, tickIcon);
                ui->treeWidget->topLevelItem(1)->child(3)->child(2)->setToolTip(0, "Valid");
            }
        }
    }
    else
    {
        isWeatherModelInitializationValid = false;
        ui->treeWidget->topLevelItem(1)->child(3)->child(2)->setIcon(0, bulletIcon);
        ui->treeWidget->topLevelItem(1)->child(3)->child(2)->setToolTip(0, "Not selected");
    }

    updateInputState();
}

void AppState::updateMapVisualizationOutputState()
{
    if(ui->mapVisualizationCheckBox->isChecked())
    {
        if(!isSurfaceInputValid)
        {
            isMapVisualizationValid = false;
            ui->treeWidget->topLevelItem(2)->child(0)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(2)->child(0)->setToolTip(0, "Check Surface Input");
        }
        else if(!isInputValid)
        {
            isMapVisualizationValid = false;
            ui->treeWidget->topLevelItem(2)->child(0)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(2)->child(0)->setToolTip(0, "Check Inputs");
        }
        else
        {
            if(GDALCellSize > ui->mapVisualizationMeshResolutionSpinBox->value())
            {
                isMapVisualizationValid = true;
                ui->treeWidget->topLevelItem(2)->child(0)->setIcon(0, warnIcon);
                ui->treeWidget->topLevelItem(2)->child(0)->setToolTip(0, "The output resolution is finer than the Surface Input file resolution");
            }
            else
            {
                isMapVisualizationValid = true;
                ui->treeWidget->topLevelItem(2)->child(0)->setIcon(0, tickIcon);
                ui->treeWidget->topLevelItem(2)->child(0)->setToolTip(0, "Valid");
            }
        }
    }
    else
    {
        isMapVisualizationValid = false;
        ui->treeWidget->topLevelItem(2)->child(0)->setIcon(0, bulletIcon);
        ui->treeWidget->topLevelItem(2)->child(0)->setToolTip(0, "Not selected");
    }

    updateOutputState();
}

void AppState::updateGoogleEarthOutputState()
{
    if(ui->googleEarthGroupBox->isChecked())
    {
        if(!isSurfaceInputValid)
        {
            isGoogleEarthValid = false;
            ui->treeWidget->topLevelItem(2)->child(1)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(2)->child(1)->setToolTip(0, "Check Surface Input");
        }
        else if(!isInputValid)
        {
            isGoogleEarthValid = false;
            ui->treeWidget->topLevelItem(2)->child(1)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(2)->child(1)->setToolTip(0, "Check Inputs");
        }
        else
        {
            double XLength = GDALXSize * GDALCellSize;
            double YLength = GDALYSize * GDALCellSize;
            double noGoogleCellSize = std::sqrt((XLength * YLength) / noGoogleNumCells);
            if(noGoogleCellSize > ui->googleEarthMeshResolutionSpinBox->value())
            {
                isGoogleEarthValid = true;
                ui->treeWidget->topLevelItem(2)->child(1)->setIcon(0, warnIcon);
                ui->treeWidget->topLevelItem(2)->child(1)->setToolTip(0, "The resolution of the google file may be too fine");
            }
            else if(GDALCellSize > ui->googleEarthMeshResolutionSpinBox->value())
            {
                isGoogleEarthValid = true;
                ui->treeWidget->topLevelItem(2)->child(1)->setIcon(0, warnIcon);
                ui->treeWidget->topLevelItem(2)->child(1)->setToolTip(0, "The output resolution is finer than the Surface Input file resolution");
            }
            else
            {
                isGoogleEarthValid = true;
                ui->treeWidget->topLevelItem(2)->child(1)->setIcon(0, tickIcon);
                ui->treeWidget->topLevelItem(2)->child(1)->setToolTip(0, "Valid");
            }
        }
    }
    else
    {
        isGoogleEarthValid = false;
        ui->treeWidget->topLevelItem(2)->child(1)->setIcon(0, bulletIcon);
        ui->treeWidget->topLevelItem(2)->child(1)->setToolTip(0, "Not selected");
    }

    updateOutputState();
}

void AppState::updateFireBehaviorAsciiOutputState()
{
    if(ui->fireBehaviorAsciiGroupBox->isChecked())
    {
        if(!isSurfaceInputValid)
        {
            isFireBehaviorAsciiValid = false;
            ui->treeWidget->topLevelItem(2)->child(2)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(2)->child(2)->setToolTip(0, "Check Surface Input");
        }
        else if(!isInputValid)
        {
            isFireBehaviorAsciiValid = false;
            ui->treeWidget->topLevelItem(2)->child(2)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(2)->child(2)->setToolTip(0, "Check Inputs");
        }
        else
        {
            double outputHeight = ui->outputWindHeightSpinBox->value();
            std::string outputHeightUnits = ui->outputWindHeightUnitsComboBox->itemData(ui->outputWindHeightUnitsComboBox->currentIndex()).toString().toUtf8().constData();
            std::string outputSpeedUnits = ui->outputSpeedUnitsComboBox->currentText().toUtf8().constData();
            bool isAtmValid = (outputHeight == 20.0 && outputHeightUnits == "ft" && outputSpeedUnits == "mph") ||
                              (outputHeight == 10.0 && outputHeightUnits == "m"  && outputSpeedUnits == "kph");
            if((ui->fireBehaviorGeoTiffGroupBox->isChecked() && ui->fireBehaviorAsciiAtmFileCheckBox->isChecked()) || (ui->fireBehaviorGeoTiffGroupBox->isChecked() && ui->fireBehaviorGeoTiffAtmFileCheckBox->isChecked()))
            {
                isFireBehaviorAsciiValid = false;
                ui->treeWidget->topLevelItem(2)->child(2)->setIcon(0, crossIcon);
                ui->treeWidget->topLevelItem(2)->child(2)->setToolTip(0, "Only one Fire Behavior output type (Ascii or GeoTIFF) can be selected at a time for '.atm' file output.");
            }
            else if(GDALCellSize > ui->fireBehaviorAsciiMeshResolutionSpinBox->value())
            {
                isFireBehaviorAsciiValid = true;
                ui->treeWidget->topLevelItem(2)->child(2)->setIcon(0, warnIcon);
                ui->treeWidget->topLevelItem(2)->child(2)->setToolTip(0, "The output resolution is finer than the Surface Input file resolution");
            }
            else if(ui->fireBehaviorAsciiAtmFileCheckBox->isChecked() && !isAtmValid)
            {
                isFireBehaviorAsciiValid = false;
                ui->treeWidget->topLevelItem(2)->child(2)->setIcon(0, crossIcon);
                ui->treeWidget->topLevelItem(2)->child(2)->setToolTip(0, "The Outputs settings for '.atm' file output must be either\n '10m' for Output Wind Height and Output Speed Units in 'kph', or\n'20ft' for Output Wind Height and Output Speed Units in 'mph'.");
            }
            else
            {
                isFireBehaviorAsciiValid = true;
                ui->treeWidget->topLevelItem(2)->child(2)->setIcon(0, tickIcon);
                ui->treeWidget->topLevelItem(2)->child(2)->setToolTip(0, "Valid");
            }
        }
    }
    else
    {
        isFireBehaviorAsciiValid = false;
        ui->treeWidget->topLevelItem(2)->child(2)->setIcon(0, bulletIcon);
        ui->treeWidget->topLevelItem(2)->child(2)->setToolTip(0, "Not selected");
    }

    updateOutputState();
}

void AppState::updateFireBehaviorGeoTiffOutputState()
{
    if(ui->fireBehaviorGeoTiffGroupBox->isChecked())
    {
        if(!isSurfaceInputValid)
        {
            isFireBehaviorGeoTiffValid = false;
            ui->treeWidget->topLevelItem(2)->child(3)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(2)->child(3)->setToolTip(0, "Check Surface Input");
        }
        else if(!isInputValid)
        {
            isFireBehaviorGeoTiffValid = false;
            ui->treeWidget->topLevelItem(2)->child(3)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(2)->child(3)->setToolTip(0, "Check Inputs");
        }
        else
        {
            double outputHeight = ui->outputWindHeightSpinBox->value();
            std::string outputHeightUnits = ui->outputWindHeightUnitsComboBox->itemData(ui->outputWindHeightUnitsComboBox->currentIndex()).toString().toUtf8().constData();
            std::string outputSpeedUnits = ui->outputSpeedUnitsComboBox->currentText().toUtf8().constData();
            bool isAtmValid = (outputHeight == 20.0 && outputHeightUnits == "ft" && outputSpeedUnits == "mph") ||
                              (outputHeight == 10.0 && outputHeightUnits == "m"  && outputSpeedUnits == "kph");
            if((ui->fireBehaviorAsciiGroupBox->isChecked() && ui->fireBehaviorAsciiAtmFileCheckBox->isChecked()) || (ui->fireBehaviorAsciiGroupBox->isChecked() && ui->fireBehaviorGeoTiffAtmFileCheckBox->isChecked()))
            {
                isFireBehaviorGeoTiffValid = false;
                ui->treeWidget->topLevelItem(2)->child(3)->setIcon(0, crossIcon);
                ui->treeWidget->topLevelItem(2)->child(3)->setToolTip(0, "Only one Fire Behavior output type (Ascii or GeoTIFF) can be selected at a time for '.atm' file output.");
            }
            else if(GDALCellSize > ui->fireBehaviorGeoTiffMeshResolutionSpinBox->value())
            {
                isFireBehaviorGeoTiffValid = true;
                ui->treeWidget->topLevelItem(2)->child(3)->setIcon(0, warnIcon);
                ui->treeWidget->topLevelItem(2)->child(3)->setToolTip(0, "The output resolution is finer than the Surface Input file resolution");
            }
            else if(ui->fireBehaviorGeoTiffAtmFileCheckBox->isChecked() && !isAtmValid)
            {
                isFireBehaviorGeoTiffValid = false;
                ui->treeWidget->topLevelItem(2)->child(3)->setIcon(0, crossIcon);
                ui->treeWidget->topLevelItem(2)->child(3)->setToolTip(0, "The Outputs settings for '.atm' file output must be either\n '10m' for Output Wind Height and Output Speed Units in 'kph', or\n'20ft' for Output Wind Height and Output Speed Units in 'mph'.");
            }
            else
            {
                isFireBehaviorGeoTiffValid = true;
                ui->treeWidget->topLevelItem(2)->child(3)->setIcon(0, tickIcon);
                ui->treeWidget->topLevelItem(2)->child(3)->setToolTip(0, "Valid");
            }
        }
    }
    else
    {
        isFireBehaviorGeoTiffValid = false;
        ui->treeWidget->topLevelItem(2)->child(3)->setIcon(0, bulletIcon);
        ui->treeWidget->topLevelItem(2)->child(3)->setToolTip(0, "Not selected");
    }

    updateOutputState();
}

void AppState::updateShapeFilesOutputState()
{
    if(ui->shapeFilesGroupBox->isChecked())
    {
        if(!isSurfaceInputValid)
        {
            isShapeFilesValid = false;
            ui->treeWidget->topLevelItem(2)->child(4)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(2)->child(4)->setToolTip(0, "Check Surface Input");
        }
        else if(!isInputValid)
        {
            isShapeFilesValid = false;
            ui->treeWidget->topLevelItem(2)->child(4)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(2)->child(4)->setToolTip(0, "Check Inputs");
        }
        else
        {
            if(GDALCellSize > ui->shapeFilesMeshResolutionSpinBox->value())
            {
                isShapeFilesValid = true;
                ui->treeWidget->topLevelItem(2)->child(4)->setIcon(0, warnIcon);
                ui->treeWidget->topLevelItem(2)->child(4)->setToolTip(0, "The output resolution is finer than the Surface Input file resolution");
            }
            else
            {
                isShapeFilesValid = true;
                ui->treeWidget->topLevelItem(2)->child(4)->setIcon(0, tickIcon);
                ui->treeWidget->topLevelItem(2)->child(4)->setToolTip(0, "Valid");
            }
        }
    }
    else
    {
        isShapeFilesValid = false;
        ui->treeWidget->topLevelItem(2)->child(4)->setIcon(0, bulletIcon);
        ui->treeWidget->topLevelItem(2)->child(4)->setToolTip(0, "Not selected");
    }

    updateOutputState();
}

void AppState::updateGeoSpatialPDFFilesOutputState()
{
    if(ui->geospatialPDFFilesGroupBox->isChecked())
    {
        if(!isSurfaceInputValid)
        {
            isGeoSpatialPDFFilesValid = false;
            ui->treeWidget->topLevelItem(2)->child(5)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(2)->child(5)->setToolTip(0, "Check Surface Input");
        }
        else if(!isInputValid)
        {
            isGeoSpatialPDFFilesValid = false;
            ui->treeWidget->topLevelItem(2)->child(5)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(2)->child(5)->setToolTip(0, "Check Inputs");
        }
        else
        {
            if(GDALCellSize > ui->geospatialPDFFilesMeshResolutionSpinBox->value())
            {
                isGeoSpatialPDFFilesValid = true;
                ui->treeWidget->topLevelItem(2)->child(5)->setIcon(0, warnIcon);
                ui->treeWidget->topLevelItem(2)->child(5)->setToolTip(0, "The output resolution is finer than the Surface Input file resolution");
            }
            else
            {
                isGeoSpatialPDFFilesValid = true;
                ui->treeWidget->topLevelItem(2)->child(5)->setIcon(0, tickIcon);
                ui->treeWidget->topLevelItem(2)->child(5)->setToolTip(0, "Valid");
            }
        }
    }
    else
    {
        isGeoSpatialPDFFilesValid = false;
        ui->treeWidget->topLevelItem(2)->child(5)->setIcon(0, bulletIcon);
        ui->treeWidget->topLevelItem(2)->child(5)->setToolTip(0, "Not selected");
    }

    updateOutputState();
}

void AppState::updateVTKFilesOutputState()
{
    if(ui->VTKFilesCheckBox->isChecked())
    {
        if(!isSurfaceInputValid)
        {
            isVTKFilesValid = false;
            ui->treeWidget->topLevelItem(2)->child(6)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(2)->child(6)->setToolTip(0, "Check Surface Input");
        }
        else if(!isInputValid)
        {
            isVTKFilesValid = false;
            ui->treeWidget->topLevelItem(2)->child(6)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(2)->child(6)->setToolTip(0, "Check Inputs");
        }
        else
        {
            isVTKFilesValid = true;
            ui->treeWidget->topLevelItem(2)->child(6)->setIcon(0, tickIcon);
            ui->treeWidget->topLevelItem(2)->child(6)->setToolTip(0, "Valid");
        }
    }
    else
    {
        isVTKFilesValid = false;
        ui->treeWidget->topLevelItem(2)->child(6)->setIcon(0, bulletIcon);
        ui->treeWidget->topLevelItem(2)->child(6)->setToolTip(0, "Not selected");
    }

    updateOutputState();
}


void AppState::updateInputState()
{
    if(!isSurfaceInputValid)
    {
        isWindInputValid = false;
        ui->treeWidget->topLevelItem(1)->child(3)->setIcon(0, crossIcon);
        ui->treeWidget->topLevelItem(1)->child(3)->setToolTip(0, "Check Surface Input");
    }
    else
    {
        if(!ui->domainAverageGroupBox->isChecked() && !ui->pointInitializationGroupBox->isChecked() && !ui->weatherModelGroupBox->isChecked())
        {
            isWindInputValid = false;
            ui->treeWidget->topLevelItem(1)->child(3)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(1)->child(3)->setToolTip(0, "No Initialization selected");
        }
        else if(ui->domainAverageGroupBox->isChecked() && !isDomainAverageInitializationValid)
        {
            isWindInputValid = false;
            ui->treeWidget->topLevelItem(1)->child(3)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(1)->child(3)->setToolTip(0, "Check Domain Average Wind inputs");
        }
        else if(ui->pointInitializationGroupBox->isChecked() && !isPointInitializationValid)
        {
            isWindInputValid = false;
            ui->treeWidget->topLevelItem(1)->child(3)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(1)->child(3)->setToolTip(0, "Check Point Initialization inputs");
        }
        else if(ui->weatherModelGroupBox->isChecked() && !isWeatherModelInitializationValid)
        {
            isWindInputValid = false;
            ui->treeWidget->topLevelItem(1)->child(3)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(1)->child(3)->setToolTip(0, "Check Weather Model inputs");
        }
        else
        {
            isWindInputValid = true;
            ui->treeWidget->topLevelItem(1)->child(3)->setIcon(0, tickIcon);
            ui->treeWidget->topLevelItem(1)->child(3)->setToolTip(0, "Valid");
        }
    }

    if(!isSurfaceInputValid)
    {
        isInputValid = false;
        ui->treeWidget->topLevelItem(1)->setIcon(0, crossIcon);
        ui->treeWidget->topLevelItem(1)->setToolTip(0, "Check Surface Input");
    }
    else
    {
        if(!isWindInputValid)
        {
            isInputValid = false;
            ui->treeWidget->topLevelItem(1)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(1)->setToolTip(0, "Check Wind Input");
        }
        else if(ui->diurnalCheckBox->isChecked() && !isDiurnalValid)
        {
            isInputValid = false;
            ui->treeWidget->topLevelItem(1)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(1)->setToolTip(0, "Check Diurnal Input");
        }
        else if(ui->stabilityCheckBox->isChecked() && !isStabilityValid)
        {
            isInputValid = false;
            ui->treeWidget->topLevelItem(1)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(1)->setToolTip(0, "Check Stability Input");
        }
        else
        {
            isInputValid = true;
            ui->treeWidget->topLevelItem(1)->setIcon(0, tickIcon);
            ui->treeWidget->topLevelItem(1)->setToolTip(0, "Valid");
        }
    }

    updateGoogleEarthOutputState();
    updateFireBehaviorAsciiOutputState();
    updateFireBehaviorGeoTiffOutputState();
    updateShapeFilesOutputState();
    updateGeoSpatialPDFFilesOutputState();
    updateVTKFilesOutputState();
    updateMapVisualizationOutputState();
}

void AppState::updateOutputState()
{
    if(!isSurfaceInputValid)
    {
        isOutputValid = false;
        ui->treeWidget->topLevelItem(2)->setIcon(0, crossIcon);
        ui->treeWidget->topLevelItem(2)->setToolTip(0, "Check Surface Input");
    }
    else if(!isInputValid)
    {
        isOutputValid = false;
        ui->treeWidget->topLevelItem(2)->setIcon(0, crossIcon);
        ui->treeWidget->topLevelItem(2)->setToolTip(0, "Check Inputs");
    }
    else
    {
        if(!ui->googleEarthGroupBox->isChecked() && !ui->fireBehaviorAsciiGroupBox->isChecked() && !ui->fireBehaviorGeoTiffGroupBox->isChecked() && !ui->shapeFilesGroupBox->isChecked() && !ui->geospatialPDFFilesGroupBox->isChecked() && !ui->VTKFilesCheckBox->isChecked() && !ui->mapVisualizationCheckBox->isChecked())
        {
            isOutputValid = false;
            ui->treeWidget->topLevelItem(2)->setIcon(0, crossIcon);
            ui->treeWidget->topLevelItem(2)->setToolTip(0, "No outputs selected");
        }
        else
        {
            QVector<QString> invalidCases;
            if(ui->mapVisualizationCheckBox->isChecked() && !isMapVisualizationValid)
            {
                invalidCases.append(QString("Map Visualization Files output"));
            }
            if(ui->googleEarthGroupBox->isChecked() && !isGoogleEarthValid)
            {
                invalidCases.append(QString("Google Earth output"));
            }
            if(ui->fireBehaviorAsciiGroupBox->isChecked() && !isFireBehaviorAsciiValid)
            {
                invalidCases.append(QString("Fire Behavior Ascii output"));
            }
            if(ui->fireBehaviorGeoTiffGroupBox->isChecked() && !isFireBehaviorGeoTiffValid)
            {
                invalidCases.append(QString("Fire Behavior GeoTIFF output"));
            }
            if(ui->shapeFilesGroupBox->isChecked() && !isShapeFilesValid)
            {
                invalidCases.append(QString("Shape Files output"));
            }
            if(ui->geospatialPDFFilesGroupBox->isChecked() && !isGeoSpatialPDFFilesValid)
            {
                invalidCases.append(QString("Geospatial PDF Files output"));
            }
            if(ui->VTKFilesCheckBox->isChecked() && !isVTKFilesValid)
            {
                invalidCases.append(QString("VTK Files output"));
            }

            if(invalidCases.size() == 0)
            {
                isOutputValid = true;
                ui->treeWidget->topLevelItem(2)->setIcon(0, tickIcon);
                ui->treeWidget->topLevelItem(2)->setToolTip(0, "Valid");
            } else
            {
                QString checkString;
                if(invalidCases.size() == 1)
                {
                    checkString = QString("Check " + invalidCases[0]);
                }
                else if(invalidCases.size() == 2)
                {
                    checkString = QString("Check " + invalidCases[0] + " and " + invalidCases[1]);
                }
                else
                {
                    checkString = QString("Check " + invalidCases[0]);
                    for(qsizetype checkIdx = 1; checkIdx < invalidCases.size() - 1; checkIdx++)
                    {
                        checkString = QString(checkString + ", " + invalidCases[checkIdx]);
                    }
                    checkString = QString(checkString + " and " + invalidCases[invalidCases.size()-1]);
                }

                isOutputValid = false;
                ui->treeWidget->topLevelItem(2)->setIcon(0, crossIcon);
                ui->treeWidget->topLevelItem(2)->setToolTip(0, checkString);
            }
        }
    }

    updateOverallState();
}

void AppState::updateOverallState()
{
    if(isSolverMethodologyValid && isInputValid && isOutputValid)
    {
        ui->numberOfProcessorsSolveButton->setEnabled(true);
        ui->numberOfProcessorsSolveButton->setToolTip("You may start the solver");
        ui->treeWidget->topLevelItem(3)->setIcon(0, tickIcon);
        ui->treeWidget->topLevelItem(3)->setToolTip(0, "You may start the solver");
    }
    else if(!isSolverMethodologyValid)
    {
        ui->numberOfProcessorsSolveButton->setEnabled(false);
        ui->numberOfProcessorsSolveButton->setToolTip("Check Solver Methodology");
        ui->treeWidget->topLevelItem(3)->setIcon(0, crossIcon);
        ui->treeWidget->topLevelItem(3)->setToolTip(0, "Check Solver Methodology");
    }
    else if(!isSurfaceInputValid)
    {
        ui->numberOfProcessorsSolveButton->setEnabled(false);
        ui->numberOfProcessorsSolveButton->setToolTip("Check Surface Input");
        ui->treeWidget->topLevelItem(3)->setIcon(0, crossIcon);
        ui->treeWidget->topLevelItem(3)->setToolTip(0, "Check Surface Input");
    }
    else if(!ui->domainAverageGroupBox->isChecked() && !ui->pointInitializationGroupBox->isChecked() && !ui->weatherModelGroupBox->isChecked())
    {
        ui->numberOfProcessorsSolveButton->setEnabled(false);
        ui->numberOfProcessorsSolveButton->setToolTip("You must select an initialization method");
        ui->treeWidget->topLevelItem(3)->setIcon(0, crossIcon);
        ui->treeWidget->topLevelItem(3)->setToolTip(0, "You must select an initialization method");
    }
    else
    {
        ui->numberOfProcessorsSolveButton->setEnabled(false);
        ui->numberOfProcessorsSolveButton->setToolTip("There are errors in the inputs or outputs");
        ui->treeWidget->topLevelItem(3)->setIcon(0, crossIcon);
        ui->treeWidget->topLevelItem(3)->setToolTip(0, "There are errors in the inputs or outputs");
    }
}
