/***************************************************************************
 *   Copyright (C) 2026 by Stefan Kebekus                                  *
 *   stefan.kebekus@gmail.com                                              *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 3 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 *   This program is distributed in the hope that it will be useful,       *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
 *   GNU General Public License for more details.                          *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, write to the                         *
 *   Free Software Foundation, Inc.,                                       *
 *   59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.             *
 ***************************************************************************/

#pragma once

#include <QFile>
#include <QGeoPath>

#include "flightlog/Flight.h"
#include "flightlog/FlightTrack.h"
#include "units/Distance.h"
#include "units/Timespan.h"

using namespace Qt::Literals::StringLiterals;

namespace Flightlog {

/*! \brief GPS track recorder and IGC file manager
 *
 *  This class handles recording GPS track points during a flight,
 *  writing/reading IGC files, and exporting tracks via the platform
 *  share dialog. It applies distance and time filters to keep the
 *  number of recorded points reasonable.
 *
 *  The recorder does not know the flight detector, and it does not use
 *  other parts of the app, so that it can be tested on its own.
 *  FlightSession tells it what happens: addFix() hands it a position while
 *  the detector is in the takeoff phase, in flight or in the landing phase;
 *  beginFlight() or resumeFlight() names the flight that the track belongs
 *  to; saveTrack() completes the track at the landing; clearTrack() discards
 *  what has been recorded, for instance after a takeoff phase that ends
 *  without a takeoff.
 *
 *  Once beginFlight() has told the recorder which flight the track belongs
 *  to, every point is written to the IGC file of that flight as soon as it
 *  is recorded. If the app dies during the flight, the file holds the track
 *  up to the last recorded point.
 */
class FlightRecorder : public QObject
{
    Q_OBJECT

public:
    /*! \brief Standard constructor
     *
     *  @param trackDirectory Directory of the track files. The recorder
     *  creates it when it writes the first track.
     *  @param parent The standard QObject parent pointer
     */
    explicit FlightRecorder(const QString& trackDirectory, QObject* parent = nullptr);

    /*! \brief Standard destructor */
    ~FlightRecorder() override = default;

    /*! \brief Add a position to the track
     *
     *  Call this on every position update while a track is to be recorded.
     *  The recorder keeps the position if it is valid and far enough, in
     *  distance or in time, from the last one that it has kept.
     *
     *  @param point The current position, with the GPS altitude in the
     *  coordinate if it is known
     */
    void addFix(const TrackPoint& point);

    /*! \brief Tell the recorder which flight the track belongs to
     *
     *  Call this when the takeoff of the flight is confirmed. The recorder
     *  writes the points recorded so far to the IGC file of the flight, and
     *  from then on every point as it is recorded. It emits
     *  trackFileStarted() when it has created the file. That is at once if
     *  points have been recorded already, and with the first point
     *  otherwise.
     *
     *  @param flight The flight whose metadata to use for the IGC headers
     *  and for the file name
     */
    void beginFlight(const Flight& flight);

    /*! \brief Continue the track of a flight that was in progress when the
     *  app ended
     *
     *  Call this instead of beginFlight() when the app resumes such a
     *  flight. The recorder reads the points that are in the track file of
     *  the flight, so that the track is shown on the map and the file can be
     *  written anew if necessary, and writes every further point to the end
     *  of that file. If the flight has no track file, this method is the
     *  same as beginFlight().
     *
     *  @param flight The flight, as stored in the flight log
     */
    void resumeFlight(const Flight& flight);

    /*! \brief Complete the IGC file of the recorded track
     *
     *  Call this at the landing. If the track has been written to its file
     *  as it was recorded, this method closes the file. Otherwise it writes
     *  the recorder's in-memory track as an IGC file in the tracks
     *  directory, using metadata from the flight. Sets the trackFile
     *  property on the flight.
     *
     *  @param flight The flight whose metadata to use for the IGC headers
     *
     *  @returns True if the track file was written successfully
     */
    bool saveTrack(Flight& flight);

    /*! \brief Clear the in-memory track data
     *
     *  Frees the recorded track points from RAM, and ends the writing that
     *  beginFlight() has started. A track file that has been written stays
     *  on disk. Call after saveTrack() and after caching the geo path for
     *  display.
     */
    void clearTrack();

    /*! \brief Load a track's coordinates from an IGC file
     *
     *  Reads the IGC file referenced by the flight's trackFile
     *  property and returns the coordinates for map display.
     *
     *  @param flight The flight whose track to load
     *  @returns List of coordinates from the track, or empty if not available
     */
    [[nodiscard]] auto loadTrackPath(const Flight& flight) const -> QList<QGeoCoordinate>;

    /*! \brief IGC file of a flight's track, for export
     *
     *  The fixes are those of the track file of the flight, as they were
     *  recorded. The header is written anew from the given flight: the
     *  track file gets its header at the takeoff, when the flight has no
     *  pilot yet, and the user may have changed pilot or callsign since. The
     *  date in the header is the one of the track file. It does not follow
     *  the takeoff time of the flight, because the times of the fixes count
     *  from it.
     *
     *  The track file is not changed.
     *
     *  @param flight The flight whose track to export, as it is in the
     *  flight log now
     *  @returns IGC file content, or empty if the flight has no track file,
     *  or if that file cannot be read or holds no fix
     */
    [[nodiscard]] QByteArray exportToIGC(const Flight& flight) const;

    /*! \brief Check if the track file of a flight is on disk
     *
     *  @param flight The flight
     *  @returns True if the flight names a track file and that file exists
     */
    [[nodiscard]] auto trackFileExists(const Flight& flight) const -> bool;

    /*! \brief Delete the track file from disk
     *
     *  Removes the IGC file referenced by the flight's trackFile
     *  property and clears the trackFile.
     *  Does nothing if no trackFile is set.
     *
     *  @param flight The flight whose track to delete
     */
    void removeTrack(Flight& flight);

    /*! \brief Get the current track as a list of coordinates
     *
     *  Returns the coordinates of all recorded track points.
     *  Suitable for binding to a MapPolyline in QML.
     *
     *  @returns List of coordinates from the current track
     */
    [[nodiscard]] auto trackGeoPath() const -> QGeoPath;

    /*! \brief Generate IGC file content from flight metadata and track points
     *
     *  Creates a complete IGC file with A-record, H-records (date, pilot,
     *  aircraft, GPS datum, recorder type, datum of the GPS altitude), and
     *  B-records for each track point.
     *
     *  The GPS altitude of the B-records is the altitude above mean sea
     *  level, as the app has it, and not the height above the WGS84
     *  ellipsoid that the IGC format means by default. The header says so
     *  with the record "HFALGALTGPS:GEO".
     *
     *  The date in the header is the UTC date of the first track point, as
     *  the IGC specification asks for: the B-records hold the time of day
     *  only, and their times count from that date. The takeoff time of the
     *  flight is used only if no track point has a time.
     *
     *  A track point without GPS altitude is written as a 2D fix (fix
     *  validity "V", GPS altitude zero), every other point as a 3D fix
     *  ("A"). An unknown pressure altitude is written as zero. Coordinates
     *  are rounded to the resolution of the format, a thousandth of a
     *  minute. Pilot name and callsign are written on one line each; line
     *  breaks in them become spaces.
     *
     *  @param flight The flight whose metadata to use for headers
     *  @param track The track points to write as B-records. Points without
     *  position or time are left out.
     *  @returns IGC file content, or empty if no track
     */
    static auto toIGC(const Flight& flight, const FlightTrack& track) -> QByteArray;

    /*! \brief Parse track points from IGC file content
     *
     *  Reads B-records and extracts position, altitude, and timestamp
     *  for each fix. Lines that are not complete B-records are ignored.
     *
     *  The B-records hold the time of day only. The date of the first fix
     *  is the one in the date record of the file ("HFDTE", in either of its
     *  two forms). The following fixes are on that day, until the time of
     *  day steps back by more than twelve hours; from then on they are on
     *  the next day. A track can thus pass midnight UTC.
     *
     *  A fix with validity "V" gives a point without altitude. A pressure
     *  altitude of zero is read as unknown.
     *
     *  @param igcData The IGC file content
     *  @param date Date of the first fix, used only if the file has no valid
     *  date record. If there is neither, the points have no timestamp.
     *  @returns List of parsed track points
     */
    static auto trackFromIGC(const QByteArray& igcData, const QDate& date = {}) -> FlightTrack;

signals:
    /*! \brief Emitted when a new track point has been recorded
     *
     *  Use this to update the live track display on the map.
     */
    void trackGeoPathChanged();

    /*! \brief Emitted when the recorder has created the track file of the
     *  flight given to beginFlight()
     *
     *  @param trackFile Name of the file, relative to the tracks directory
     */
    void trackFileStarted(const QString& trackFile);

private:
    Q_DISABLE_COPY_MOVE(FlightRecorder)

    // Check if a point should be recorded based on distance/time thresholds
    [[nodiscard]] auto shouldRecord(const TrackPoint& point) const -> bool;

    // Name of the track file of a flight, relative to the tracks directory
    static auto trackFileName(const Flight& flight) -> QString;

    // Header of an IGC file: the A-record and the H-records, with line
    // ends. The date record is left out if the date is not valid, the
    // records for pilot and callsign if the flight has none.
    static auto igcHeader(const Flight& flight, const QDate& date) -> QByteArray;

    // One B-record, with line end. Empty if the point is not valid.
    static auto bRecord(const TrackPoint& pt) -> QByteArray;

    // Create the track file of m_flight and write m_track to it. Sets
    // m_trackFileFailed on failure.
    void startTrackFile();

    // Append a point to the track file of m_flight, if a flight is in
    // progress. Creates the file if there is none yet.
    void writeToTrackFile(const TrackPoint& point);

    // End what beginFlight() has started. The file stays on disk.
    void closeTrackFile();

    // Last recorded point for distance/time filtering
    QGeoCoordinate m_lastCoordinate;
    QDateTime m_lastTimestamp;

    // Accumulated track points
    FlightTrack m_track;

    // True between beginFlight() and closeTrackFile(): points are written
    // to the track file of m_flight as they are recorded
    bool m_flightInProgress {false};

    // The flight given to beginFlight()
    Flight m_flight;

    // The track file of m_flight, open while it is written, and its name
    // relative to the tracks directory
    QFile m_trackFile;
    QString m_trackFileName;

    // True if the track file could not be created or written. Nothing more
    // is written then; saveTrack() writes the whole track at the landing.
    bool m_trackFileFailed {false};

    // Cached geo path kept in sync with m_track for O(1) reads
    QGeoPath m_geoPath;

    // Recording thresholds
    static constexpr auto minDistance = Units::Distance::fromM(300.0);
    static constexpr auto minTimeInterval = Units::Timespan::fromS(10);
    static constexpr int maxTrackPoints = 100'000; ///< Hard cap on in-memory track length

    // Tracks directory
    const QString m_trackDir;
};

} // namespace Flightlog
