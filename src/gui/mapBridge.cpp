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

#include "mapBridge.h"
#include <QtConcurrent/QtConcurrentRun>
#include <QFutureWatcher>
#include <QBuffer>
#include <QImage>
#include <QUrl>
#include <QtMath>
#include <cpl_string.h>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <map>
#include <tuple>
#include <QDateTime>
#include <QPointer>
#include <QWebEnginePage>
#include <QSettings>
#include <QJsonDocument>
#include <QJsonObject>
#include <cpl_vsi.h>
#include <gdal_utils.h>
#include <ogr_api.h>
#include <optional>
#include <cmath>
#include <memory>
#include <vector>
#include <algorithm>

// Read only the small metadata entry. The map loads the vector data on demand.
static QJsonObject runMetadata(const QFileInfo &file)
{
    const QByteArray archive = "/vsizip/{" + file.absoluteFilePath().toUtf8() + "}/";
    char **entries = VSIReadDir(archive.constData());
    QByteArray member;
    for (int i = 0; entries && entries[i]; ++i)
    {
        if (QByteArray(entries[i]).endsWith("_legend.json"))
        {
            member = entries[i];
            break;
        }
    }
    CSLDestroy(entries);
    if (member.isEmpty()) return {};

    VSILFILE *stream = VSIFOpenL((archive + member).constData(), "rb");
    if (!stream) return {};
    QByteArray bytes(16384, Qt::Uninitialized);
    const auto length = VSIFReadL(bytes.data(), 1, bytes.size(), stream);
    VSIFCloseL(stream);
    bytes.resize(length);
    return QJsonDocument::fromJson(bytes).object();
}

void MapBridge::setTimeZone(const QString &id)
{
    if (id.isEmpty()) return; // The combo box is being repopulated.
    const QTimeZone zone(id.toUtf8());
    const auto next = zone.isValid() ? zone : QTimeZone::utc();
    if(next == timeZone)
        return;
    timeZone = next;
    emit timeZoneChanged();
    if (!runs.isEmpty())
        emit runLabelsChanged(updateRunLabels());
}

QStringList MapBridge::updateRunLabels()
{
    QStringList labels;
    for (auto &item : runs)
    {
        QVariantMap run = item.toMap();
        const QDateTime utc = run.value("validTimeUtc").toDateTime();
        QStringList lines;
        const QString type = run.value("initialization").toString();
        if(!type.isEmpty())
            lines.append(type);
        if(!utc.isValid() || run.value("domainAverage").toBool())
            lines.append(QFileInfo(run.value("name").toString()).completeBaseName());
        if(utc.isValid())
        {
            const QDateTime local = utc.toTimeZone(timeZone);
            lines.append(local.toString("MM-dd-yyyy HH:mm t") +
                         utc.toString(" (MM-dd-yyyy HH:mm 'UTC')"));
        }
        const QString label = lines.join('\n');
        run["label"] = label;
        item = run;
        labels.append(label);
    }
    return labels;
}

static QDateTime validTime(const QJsonObject &metadata)
{
    const QString timestamp = metadata.value("validTimeUtc").toString();
    return timestamp.endsWith('Z') ? QDateTime::fromString(timestamp, Qt::ISODate).toUTC() : QDateTime{};
}

static bool isRawModel(const QFileInfo &file, const QString &model)
{
    static const QRegularExpression stamp(R"(^-\d{2}-\d{2}-\d{4}_\d{4}$)");
    const QString base = file.completeBaseName();
    return !model.isEmpty() && base.startsWith(model) && stamp.match(base.mid(model.size())).hasMatch();
}

static std::optional<OGREnvelope> windExtent(const QString &path)
{
    const QByteArray archive = "/vsizip/{" + path.toUtf8() + "}/";
    const CPLStringList entries(VSIReadDir(archive.constData()));
    for(int i = 0; i < entries.size(); ++i)
    {
        const QByteArray member(entries[i]);
        if(!member.endsWith(".fgb"))
            continue;
        const char *drivers[] = {"FlatGeobuf", nullptr};
        std::unique_ptr<void, decltype(&GDALClose)> data(
            GDALOpenEx((archive + member).constData(), GDAL_OF_VECTOR, drivers, nullptr, nullptr), GDALClose);
        const auto layer = data ? GDALDatasetGetLayer(data.get(), 0) : nullptr;
        OGREnvelope bounds;
        if(layer && OGR_L_GetExtent(layer, &bounds, false) == OGRERR_NONE)
            return bounds;
    }
    return std::nullopt;
}

void MapBridge::loadPreviousRuns(const QStringList &files)
{
    // Raw and downscaled archives share legend metadata. Only the raw filename
    // starts with the forecast identifier followed by the local timestamp.
    using Key = std::tuple<QString, QString, QDateTime, QString>;
    struct Matches
    {
        QStringList models;
        QStringList simulations;
    };
    std::map<Key, Matches> groups;
    QMap<QString, Key> selected;
    QSet<QString> directories;
    const auto index = [&](const QFileInfo &file, bool requested)
    {
        const auto metadata = runMetadata(file);
        const auto model = metadata.value("weatherModel").toString();
        const auto time = validTime(metadata);
        if(model.isEmpty() || !time.isValid())
            return;
        const Key key{file.absolutePath(), model, time, metadata.value("units").toString()};
        if(requested)
        {
            selected.insert(file.absoluteFilePath(), key);
            directories.insert(file.absolutePath());
        }
        else if(!groups.count(key))
        {
            return;
        }
        auto &group = groups[key];
        auto &paths = isRawModel(file, model) ? group.models : group.simulations;
        paths.append(file.absoluteFilePath());
    };
    for(const auto &path : files)
        index(QFileInfo(path), true);
    for(const auto &directory : directories)
    {
        for(const auto &file : QDir(directory).entryInfoList({"*.fgbz"}, QDir::Files))
        {
            if(!selected.contains(file.absoluteFilePath()))
                index(file, false);
        }
    }

    // The raw filename omits the DEM. Its padded WGS84 grid should cover
    // the simulation center even when snapping shifts the outermost cells.
    for(auto &[key, group] : groups)
    {
        if(group.models.size() != 1 || group.simulations.isEmpty())
            continue;
        const auto raw = windExtent(group.models.first());
        group.simulations.removeIf([&](const QString &path)
                                   {
            if (!raw) return true;
            const auto bounds = windExtent(path);
            if (!bounds) return true;
            const double x = (bounds->MinX + bounds->MaxX) / 2;
            const double y = (bounds->MinY + bounds->MaxY) / 2;
            return !(raw->MinX <= x && x <= raw->MaxX && raw->MinY <= y && y <= raw->MaxY); });
    }

    QStringList simulations, models;
    for(const auto &path : files)
    {
        QString simulation = QFileInfo(path).absoluteFilePath();
        QString model;
        const auto it = selected.constFind(simulation);
        if(it != selected.cend())
        {
            const auto &group = groups.at(it.value());
            if(group.models.size() == 1)
            {
                if(group.simulations.contains(simulation))
                    model = group.models.first();
                else if(group.models.first() == simulation && group.simulations.size() == 1)
                {
                    model = simulation;
                    simulation = group.simulations.first();
                }
                else if(group.models.first() == simulation && std::any_of(group.simulations.cbegin(), group.simulations.cend(),
                                                                          [&](const QString &candidate)
                                                                          { return selected.contains(candidate); }))
                    continue;
            }
        }
        if(!simulations.contains(simulation))
        {
            simulations.append(simulation);
            models.append(model);
        }
    }
    setRuns(simulations, {}, models);
}

void MapBridge::setRuns(const QStringList &files, const QString &units, const QStringList &initialization)
{
    runs.clear();
    for (const QString &path : files)
    {
        const QFileInfo file(path);
        QVariantMap run{
            {"name", file.fileName()},
            {"url", QUrl::fromLocalFile(file.absoluteFilePath()).toString(QUrl::FullyEncoded)},
            {"units", units}
        };
        const QJsonObject metadata = runMetadata(file);
        run["validTimeUtc"] = validTime(metadata);
        const QString weather = metadata.value("weatherModel").toString();
        run["weatherModel"] = weather;
        QString typeLabel = weather;
        if(isRawModel(file, weather))
            typeLabel = tr("%1 (raw)").arg(weather);
        else if(weather.isEmpty())
        {
            static const QRegularExpression suffix(
                R"(_(point|\d+_\d+)_(?:\d{2}-\d{2}-\d{4}_\d{4}(?:[+-]\d{4})?_)?\d+(?:ft|m|mi|km|ftx10|mx10))"
                R"((?:_alpha_[\d.eE+-]+|_non_neutral_stability)?$)");
            const auto match = suffix.match(file.completeBaseName());
            if(match.hasMatch())
            {
                const bool domainAverage = match.captured(1) != "point";
                run["domainAverage"] = domainAverage;
                typeLabel = domainAverage ? tr("Domain average") : tr("Point");
            }
        }
        run["initialization"] = typeLabel;
        const QString model = initialization.value(runs.size());
        if (model.endsWith(".fgbz", Qt::CaseInsensitive))
            run["modelUrl"] = QUrl::fromLocalFile(QFileInfo(model).absoluteFilePath()).toString(QUrl::FullyEncoded);
        runs.append(run);
    }
    // Imported files can arrive out of order. Sort whole records so the paired
    // model stays with its simulation, even across daylight saving changes.
    const auto time = [](const QVariant &run) {
        return run.toMap().value("validTimeUtc").toDateTime();
    };
    std::stable_sort(runs.begin(), runs.end(), [&](const QVariant &a, const QVariant &b)
                     {
        const auto left = time(a), right = time(b);
        return left.isValid() && (!right.isValid() || left < right); });
    updateRunLabels();
    emit runsAvailable(runs);
}

void MapBridge::setDrawing(bool drawing)
{
    mapSetup["box"] = QVariantList{};
    mapSetup["editable"] = false;
    mapSetup["drawing"] = drawing;
    emit setupChanged();
}

bool MapBridge::setBounds(double north, double south, double east, double west, bool editable)
{
    if (!(north <= 90 && south >= -90 && east <= 180 && west >= -180 &&
          north > south && east > west))
        return false;
    mapSetup["box"] = QVariantList{west, south, east, north};
    mapSetup["editable"] = editable;
    mapSetup["drawing"] = false;
    emit setupChanged();
    return true;
}

void MapBridge::setDemCorners(const double *corners, const QSizeF &sizeMeters)
{
    QVariantList points;
    for (int i = 0; i < 8; i += 2)
        points.append(QVariant(QVariantList{corners[i], corners[i + 1]}));
    mapSetup["dem"] = points;
    mapSetup["demMeters"] = QVariantList{sizeMeters.width(), sizeMeters.height()};
    setDrawing(false);
}

void MapBridge::selectDomain(double north, double south, double east, double west)
{
    if (setBounds(north, south, east, west))
        emit boundingBoxReceived(north, south, east, west);
}

// Reproject only a display copy. MapLibre image corners are NW, NE, SE, SW.
static QVariantMap renderDem(const QString &path)
{
    QVariantMap result{{"name", QFileInfo(path).fileName()}};
    using Dataset = std::unique_ptr<void, decltype(&GDALClose)>;
    Dataset source(GDALOpen(path.toUtf8().constData(), GA_ReadOnly), GDALClose);
    if (!source) return result;

    constexpr int size = 768;
    QStringList args{"-of", "MEM", "-t_srs", "EPSG:3857", "-ts", QString::number(size),
                     QString::number(size), "-ot", "Float32", "-dstnodata", "nan"};
    char **options = nullptr;
    for (const auto &arg : args) options = CSLAddString(options, arg.toUtf8().constData());
    auto *warp = GDALWarpAppOptionsNew(options, nullptr);
    CSLDestroy(options);
    if (!warp) return result;
    GDALDatasetH input = source.get();
    Dataset raster(GDALWarp("", nullptr, 1, &input, warp, nullptr), GDALClose);
    GDALWarpAppOptionsFree(warp);
    double gt[6];
    if (!raster || GDALGetGeoTransform(raster.get(), gt) != CE_None) return result;

    std::vector<float> samples(size * size);
    if (GDALRasterIO(GDALGetRasterBand(raster.get(), 1), GF_Read, 0, 0, size, size,
                     samples.data(), size, size, GDT_Float32, 0, 0) != CE_None) return result;
    double low = INFINITY, high = -INFINITY;
    for (float z : samples)
    {
        if (!std::isfinite(z)) continue;
        low = std::min(low, double(z));
        high = std::max(high, double(z));
    }
    if (!std::isfinite(low)) return result;

    QImage image(size, size, QImage::Format_ARGB32);
    for (int y = 0; y < size; ++y)
    {
        auto *row = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < size; ++x)
        {
            const float z = samples[y * size + x];
            const double t = high > low ? (z - low) / (high - low) : 0.5;
            row[x] = std::isfinite(z) ? qRgb(35 + 216*t, 93 + 145*t, 98 + 86*t) : 0;
        }
    }
    QBuffer bytes;
    bytes.open(QIODevice::WriteOnly);
    if (!image.save(&bytes, "PNG")) return result;
    auto corner = [&](int x, int y) {
        constexpr double radius = 6378137.0;
        return QVariantList{qRadiansToDegrees((gt[0] + x * gt[1]) / radius),
                            qRadiansToDegrees(std::atan(std::sinh((gt[3] + y * gt[5]) / radius)))};
    };
    result["corners"] = QVariantList{corner(0, 0), corner(size, 0), corner(size, size), corner(0, size)};
    result["url"] = "data:image/png;base64," + QString::fromLatin1(bytes.data().toBase64());
    return result;
}

void MapBridge::setDemFile(const QString &path)
{
    demPath = path;
    if (previewRequested) requestDem();
}

void MapBridge::requestDem()
{
    previewRequested = true;
    const int revision = ++demRevision;
    if (demPath.isEmpty())
    {
        emit demReady({});
        return;
    }
    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher, revision]() {
        if (revision == demRevision) emit demReady(watcher->result());
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run(renderDem, demPath));
}

MapBridge::MapBridge(QObject *parent)
    : QObject(parent)
{
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, "Firelab", "WindNinja");
    mapPreferences = QJsonDocument::fromJson(settings.value("map/v1").toByteArray()).object().toVariantMap();
    preferenceTimer.setSingleShot(true);
    connect(&preferenceTimer, &QTimer::timeout, this, &MapBridge::flushPreferences);
}

void MapBridge::savePreferences(const QVariantMap &values)
{
    if(preferencesFinishedSaving)
        return;
    mapPreferences = values;
    preferencesDirty = true;
    preferenceTimer.start(250);
}

void MapBridge::flushPreferences()
{
    if(!preferencesDirty)
        return;
    preferenceTimer.stop();
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, "Firelab", "WindNinja");
    settings.setValue("map/v1", QJsonDocument(QJsonObject::fromVariantMap(mapPreferences)).toJson(QJsonDocument::Compact));
    settings.sync();
    if(settings.status() != QSettings::NoError)
        qWarning("Could not save map preferences");
    else
        preferencesDirty = false;
}

void MapBridge::finishPreferences(QWebEnginePage *page)
{
    // A final renderer snapshot includes changes still in transit over WebChannel.
    const auto finish = [self = QPointer<MapBridge>(this)](const QVariant &result) {
        if(!self || self->preferencesFinishedSaving)
            return;
        const auto snapshot = result.toMap();
        if(!snapshot.isEmpty())
            self->savePreferences(snapshot);
        self->preferencesFinishedSaving = true;
        self->flushPreferences();
        emit self->preferencesFinished();
    };
    QTimer::singleShot(1000, this, [finish] { finish({}); });
    page->runJavaScript(QStringLiteral("window.mapPreferenceSnapshot?.()"), finish);
}
