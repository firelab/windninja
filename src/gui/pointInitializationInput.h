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

#pragma once

#include "mapBridge.h"
#include "ui_mainWindow.h"
#include "windninja.h"
#include <QTemporaryDir>
#include <memory>

class PointInitializationInput : public QObject
{
    Q_OBJECT
public:
    PointInitializationInput(Ui::MainWindow *ui, MapBridge *bridge, QObject *parent = nullptr);
    void resetDomain();
    bool prepareStations();
    const QList<QDateTime> &simulationTimes() const { return times; }
    QString setLocalFiles(const QStringList &paths);
    NinjaErr makeArmy(NinjaArmyH *army, char **options);

private:
    void updateTimes();
    void updateSelection();
    void publish();
    bool editing() const;
    bool local() const { return ui->stationSource->currentIndex() == 1; }
    QStringList localFiles;
    QDateTime availableStart, availableEnd;
    void receiveStations(int version, const QVariantList &rows, bool success);

    Ui::MainWindow *ui;
    MapBridge *bridge;
    int revision = 0;
    bool allowInitialActivation = true;
    bool ready = false;
    bool failed = false;
    QList<QDateTime> times;
    bool useStepSize = true;
    QMap<QString, QVariantMap> inView;
    QMap<QString, QVariantMap> selected;

    NinjaToolsH *tools = nullptr;
    std::unique_ptr<QTemporaryDir> directory;
    QList<QByteArray> files;
    QVector<int> years, months, days, hours, minutes;
};
