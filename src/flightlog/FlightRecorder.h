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
#include <QStandardPaths>

#include "flightlog/Flight.h"
#include "flightlog/FlightDetector.h"
#include "flightlog/FlightTrack.h"
#include "positioning/PositionInfo.h"
#include "units/Distance.h"

using namespace Qt::Literals::StringLiterals;

namespace Flightlog {

/*! \brief GPS track recorder and IGC file manager
 *
 *  This class handles recording GPS track points during a flight,
 *  writing/reading IGC files, and exporting tracks via the platform
 *  share dialog. It applies distance and time filters to keep the
 *  number of recorded points reasonable.
 *
 *  Recording is driven by calling processPositionUpdate() with the
 *  current detection state on every position update. Track points are
 *  recorded during TakeoffPhase, InFlight, and LandingPhase states.
 *
 *  Once beginFlight() has told the recorder which flight the track belongs
 *  to, every point is written to the IGC file of that flight as soon as it
 *  is recorded. If the app dies during the flight, the file holds the track
 *  up to the last recorded point.
 *
 *  - **TakeoffPhase → abort (Idle)**: The points of the takeoff phase stay
 *    in the recorder until the next takeoff phase starts. FlightLog calls
 *    clearTrack() whenever the detector returns to Idle, so that they do
 *    not stay.
 *  - **LandingPhase → Idle**: Recording ends. Track saving is handled
 *    externally by FlightLog::onLandingDetected.
 *  - **LandingPhase → InFlight**: Touch-and-go. FlightLog must call
 *    processPositionUpdate() on the recorder *before* the detector so
 *    each position is committed to the correct leg regardless of whether
 *    the landingDetected connection is direct or queued.
 */
class FlightRecorder : public QObject
{
    Q_OBJECT

public:
    /*! \brief Standard constructor
     *
     *  @param parent The standard QObject parent pointer
     */
    explicit FlightRecorder(QObject* parent = nullptr);

    /*! \brief Standard destructor */
    ~FlightRecorder() override = default;

    /*! \brief Process a position update with the current detection state
     *
     *  Call this on every position update when auto-detection is enabled.
     *  The recorder decides whether and where to record based on the
     *  detection state and internal state transitions.
     *
     *  @param state Current detection state from the FlightDetector
     *  @param info The current position info
     *  @param pressureAltitude Pressure altitude, or an invalid Distance if unknown
     */
    void processPositionUpdate(FlightDetector::DetectionState state,
                               const Positioning::PositionInfo& info,
                               Units::Distance pressureAltitude = {});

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

    /*! \brief Export a flight's track via the platform share dialog
     *
     *  Reads the IGC file and returns its raw content.
     *
     *  @param flight The flight whose track to export
     *  @returns IGC file content, or empty if no track file or file not readable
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
     *  Creates a complete IGC file with A-record, H-records (date,
     *  pilot, aircraft, recorder type), and B-records for each
     *  track point.
     *
     *  @param flight The flight whose metadata to use for headers
     *  @param track The track points to write as B-records
     *  @returns IGC file content, or empty if no track
     */
    static auto toIGC(const Flight& flight, const FlightTrack& track) -> QByteArray;

    /*! \brief Parse track points from IGC file content
     *
     *  Reads B-records and extracts position, altitude, and timestamp
     *  for each fix. Parses H-record date if no date is provided.
     *
     *  @param igcData The IGC file content
     *  @param date The flight date (optional, parsed from H-record if empty)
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

    // Build a TrackPoint from position info and optional pressure altitude
    static auto makeTrackPoint(const Positioning::PositionInfo& info, Units::Distance pressureAltitude) -> TrackPoint;

    // Check if a point should be recorded based on distance/time thresholds
    [[nodiscard]] auto shouldRecord(const Positioning::PositionInfo& info) const -> bool;

    // Record a point if thresholds are met
    void recordFiltered(const Positioning::PositionInfo& info, Units::Distance pressureAltitude);

    // Name of the track file of a flight, relative to the tracks directory
    static auto trackFileName(const Flight& flight) -> QString;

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

    // Previous detection state for transition detection
    FlightDetector::DetectionState m_previousState {FlightDetector::Idle};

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
    const QString m_trackDir {QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + u"/tracks"_s};
};

} // namespace Flightlog
