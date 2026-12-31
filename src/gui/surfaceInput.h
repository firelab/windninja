 /******************************************************************************
 *
 * $Id$
 *
 * Project:  WindNinja Qt GUI
 * Purpose:  Hands GUI related logic for the Surface Input Page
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

#ifndef SURFACEINPUT_H
#define SURFACEINPUT_H

#include "ui_mainWindow.h"
#include "appState.h"
#include "windninja.h"
#include "gdal_util.h"
#include "mapBridge.h"
#include <QObject>
#include <QStandardPaths>
#include <QFileDialog>
#include <QDebug>
#include <QFuture>
#include <QTemporaryDir>
#include <functional>
#include <memory>
#include <QFutureWatcher>
#include <QProgressDialog>
#include <QMessageBox>
#include <QtConcurrent/QtConcurrent>

class SurfaceInput : public QObject
{
  Q_OBJECT

public:
    using FetchFunction = std::function<QString(QVector<double>, std::string, const QString &)>;
    SurfaceInput(Ui::MainWindow *ui,
                 MapBridge *mapBridge,
                 QObject *parent = nullptr, FetchFunction fetch = fetchDEMFile);
    double computeMeshResolution(int index, bool isMomemtumChecked);
    void updateMeshResolutionByUnits();
    void setInputFileDir(QString dir);

signals:
    void updateProgressMessageSignal(const QString &msg);
    void writeToConsoleSignal(const QString &msg, QColor color=Qt::black);
    void updateState();
    void updateTreeView();

public slots:
    void boundingBoxReceived(double north, double south, double east, double west);
    void elevationInputFileOpenButtonClicked();

private slots:
    void updateProgressMessage(const QString message);
    void surfaceInputDownloadCancelButtonClicked();
    void surfaceInputDownloadButtonClicked();
    void meshResolutionUnitsComboBoxCurrentIndexChanged(int index);
    void elevationInputTypePushButtonClicked();
    void boundingBoxLineEditsTextChanged();
    void pointRadiusLineEditsTextChanged();
    void ninjafoamCaseOpenButtonClicked();
    void elevationInputFileDownloadButtonClicked();
    void elevationInputFileLineEditTextChanged(const QString &arg1);
    void meshResolutionComboBoxCurrentIndexChanged(int index);
    void timeZoneDetailsCheckBoxClicked();
    void timeZoneComboBoxCurrentIndexChanged(int index);
    void timeZoneAllZonesCheckBoxClicked();

private:
    Ui::MainWindow *ui;
    MapBridge *mapBridge;

    static QString fetchDEMFile(QVector<double> bounds, std::string type, const QString &file);
    FetchFunction fetch;
    void saveDownloadedDem(std::shared_ptr<QTemporaryDir> directory, const QString &destination, QProgressDialog *progress);
    void loadDownloadedDem(const QString &destination);

    QString inputFileDir;

    QString demFileType;
    int GDALXSize, GDALYSize;
    double GDALCellSize, GDALMaxValue, GDALMinValue;
    double DEMCorners[8];
    QSizeF demSizeMeters;

    QString fetchTimeZoneDetails(QString currentTimeZone);
    QVector<QVector<QString>> fetchAllTimeZones(bool isShowAllTimeZonesSelected);
    bool checkAndFillDownloadedDemNoDataValues(const QString demFilePath);
    bool checkAndFillToBeOpenedDemNoDataValues(const QString demFilePath, QString& nanFilledDemFilePath);
    bool loadDemMetadata(const QString demFilePath);
    void elevationInputFileLineEditSetTextAndForceSignal(const QString &demFilePath);
    void computeBoundingBox(double centerLat, double centerLon, double radius, double boundingBox[4]);
    void computePointRadius(double north, double east, double south, double west, double pointRadius[3]);
    void showInvalidCase(QString message);
};

#endif // SURFACEINPUT_H
