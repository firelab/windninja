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
#include <QTimer>
#include <QSizeF>
#include <QVariantMap>
#include <QStringList>
#include <QTimeZone>

class QWebEnginePage;

class MapBridge : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap preferences READ preferences CONSTANT)
    Q_PROPERTY(QString timeZoneId READ timeZoneId NOTIFY timeZoneChanged)
    Q_PROPERTY(bool darkMode READ darkMode NOTIFY darkModeChanged)
    Q_PROPERTY(QVariantMap stationSetup READ stationSetup NOTIFY stationSetupChanged)
    Q_PROPERTY(QVariantMap setup READ setup NOTIFY setupChanged)

public:
    MapBridge(QObject *parent = nullptr);
    QVariantMap preferences() const { return mapPreferences; }
    Q_INVOKABLE void savePreferences(const QVariantMap &values);
    void flushPreferences();
    void finishPreferences(QWebEnginePage *page);

    bool darkMode() const { return dark; }
    void setDarkMode(bool enabled)
    {
        if (enabled == dark) return;
        dark = enabled;
        emit darkModeChanged();
    }

    void setDemFile(const QString &path);
    Q_INVOKABLE void requestDem();
    QVariantMap setup() const { return mapSetup; }

    QString timeZoneId() const
    {
        return QString::fromUtf8(timeZone.id());
    }
    void setTimeZone(const QString &id);
    void loadPreviousRuns(const QStringList &files);
    void setRuns(const QStringList &files, const QString &units = {}, const QStringList &initialization = {});
    void setDemCorners(const double *corners, const QSizeF &sizeMeters);
    void setDrawing(bool drawing);
    bool setBounds(double north, double south, double east, double west, bool editable = true);
    QVariantMap stationSetup() const { return stationState; }
    void setStationSetup(const QVariantMap &state)
    {
        if (state == stationState) return;
        stationState = state;
        emit stationSetupChanged();
    }
    Q_INVOKABLE void reportStations(int revision, const QVariantList &rows, bool success)
    { emit stationsReceived(revision, rows, success); }
    Q_INVOKABLE void chooseStations(int revision, const QStringList &ids, bool rectangle)
    { emit stationsChosen(revision, ids, rectangle); }
    Q_INVOKABLE void ready() { emit runsAvailable(runs); }
    Q_INVOKABLE void selectDomain(double north, double south, double east, double west);

signals:
    void preferencesFinished();
    void darkModeChanged();
    void timeZoneChanged();
    void runLabelsChanged(const QStringList &labels);
    void runsAvailable(const QVariantList &runs);
    void demReady(const QVariantMap &image);
    void stationSetupChanged();
    void stationsReceived(int revision, const QVariantList &rows, bool success);
    void stationsChosen(int revision, const QStringList &ids, bool rectangle);
    void setupChanged();
    void boundingBoxReceived(double north, double south, double east, double west);

private:
    QVariantMap mapPreferences;
    QTimer preferenceTimer;
    bool preferencesDirty = false;
    bool preferencesFinishedSaving = false;
    QStringList updateRunLabels();
    QTimeZone timeZone = QTimeZone::utc();
    QVariantList runs;
    QVariantMap stationState;
    QVariantMap mapSetup{{"dem", QVariantList{}}, {"box", QVariantList{}},
                         {"editable", false}, {"drawing", false}};
    QString demPath;
    int demRevision = 0;
    bool previewRequested = false;
    bool dark = false;
};

#endif // BRIDGE_H
