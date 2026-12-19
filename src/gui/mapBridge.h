 /******************************************************************************
 *
 * $Id$
 *
 * Project:  WindNinja Qt GUI
 * Purpose:  Connects the Qt GUI to the MapLibre map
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

#ifndef BRIDGE_H
#define BRIDGE_H

#include <QObject>
#include <QVariantMap>
#include <QStringList>
#include <QTimeZone>

class MapBridge : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap setup READ setup NOTIFY setupChanged)

public:
    MapBridge(QObject *parent = nullptr) : QObject(parent) {}

    void setDemFile(const QString &path);
    Q_INVOKABLE void requestDem();
    QVariantMap setup() const { return mapSetup; }

    void setTimeZone(const QString &id);
    void setRuns(const QStringList &files, const QString &units = {}, const QStringList &initialization = {});
    void setDemCorners(const double *corners);
    void setDrawing(bool drawing);
    bool setBounds(double north, double south, double east, double west, bool editable = true);
    void setStationBuffer(double miles);
    void setStations(const QStringList &ids);
    Q_INVOKABLE void ready() { emit runsAvailable(runs); }
    Q_INVOKABLE void selectDomain(double north, double south, double east, double west);

signals:
    void runLabelsChanged(const QStringList &labels);
    void runsAvailable(const QVariantList &runs);
    void demReady(const QVariantMap &image);
    void setupChanged();
    void boundingBoxReceived(double north, double south, double east, double west);

private:
    QStringList updateRunLabels();
    QTimeZone timeZone = QTimeZone::utc();
    QVariantList runs;
    QVariantMap mapSetup{{"dem", QVariantList{}}, {"box", QVariantList{}},
                         {"editable", false}, {"drawing", false}, {"stations", QStringList{}}};
    QString demPath;
    int demRevision = 0;
    bool previewRequested = false;
};

#endif // BRIDGE_H
