/***************************************************************************
 *   Copyright (C) 2019-2025 by Stefan Kebekus                             *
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

#include <QBindable>
#include <QElapsedTimer>
#include <QQmlEngine>
#include <QSet>
#include <QTimer>

#include "GlobalObject.h"
#include "positioning/PositionInfoSource_Satellite.h"


namespace Positioning {

/*! \brief Central Position Provider
 *
 *  This class collects position data from the various sources (satellite,
 *  network, traffic receiver, …)  chooses the best available source and exposes
 *  the data to QML and other parts of the program.
 *
 *  There exists one static instance of this class, which can be accessed via
 *  the method globalInstance().  No other instance of this class should be
 *  used.
 *
 *  Data from the standard operating system data source (typically: satnav or
 *  wifi) is only provided after startUpdates() has been called.
 *
 *  The methods in this class are reentrant, but not thread safe.
 */

class PositionProvider : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON


public:
    /*! \brief Standard constructor
     *
     * @param parent The standard QObject parent pointer
     */
    explicit PositionProvider(QObject* parent = nullptr);

    // No default constructor, important for QML singleton
    explicit PositionProvider() = delete;

    /*! \brief Standard destructor */
    ~PositionProvider() override;


    // factory function for QML singleton
    static Positioning::PositionProvider* create(QQmlEngine* /*unused*/, QJSEngine* /*unused*/)
    {
        return GlobalObject::positionProvider();
    }


    //
    // PROPERTIES
    //

    /*! \brief Approximate last valid coordinate
     *
     *  This property equals lastValidCoordinate, except that it is updated only every ten
     *  kilometers.
     */
    Q_PROPERTY(QGeoCoordinate approximateLastValidCoordinate READ approximateLastValidCoordinate BINDABLE bindableApproximateLastValidCoordinate)

    /*! \brief Ownship icon
     *
     *  This property holds the URL of the icon that depicts the own position
     *  on the moving map and in the lateral view. The icon shape depends on
     *  the quality of the current position info (position and true track
     *  available or not), and its colors are adapted to night mode.
     */
    Q_PROPERTY(QString icon READ icon BINDABLE bindableIcon)

    /*! \brief Last valid coordinate reading
     *
     *  This property holds the last valid coordinate known.  At the first
     *  start, this property is set to the location Freiburg Airport, EDTF.  The
     *  value is stored in a QSetting at destruction, and restored in the
     *  construction.
     */
    Q_PROPERTY(QGeoCoordinate lastValidCoordinate READ lastValidCoordinate BINDABLE bindableLastValidCoordinate)

    /*! \brief Map center coordinate
     *
     *  This property holds the current center coordinate of the flight map.
     *  It should be set from QML whenever the map center changes.
     *  This allows C++ code to use the map center for distance calculations
     *  when GPS position is unavailable.
     */
    Q_PROPERTY(QGeoCoordinate mapCenter READ mapCenter WRITE setMapCenter BINDABLE bindableMapCenter NOTIFY mapCenterChanged)

    /*! \brief Last valid true track
     *
     *  This property holds the last valid true track known.  At the first
     *  start, this property is set to 0°.  The value is stored in a QSetting at
     *  destruction, and restored in the construction.
     */
    Q_PROPERTY(Units::Angle lastValidTT READ lastValidTT BINDABLE bindableLastValidTT)

    /*! \brief Position information
     *
     *  This property holds information about the device position. To ensure
     *  that the data is up-to-date, the position information will be set to an
     *  invalid positionInfo when no data has arrived for more than the time
     *  specified in PositionInfo::lifetime.
     */
    Q_PROPERTY(Positioning::PositionInfo positionInfo READ positionInfo BINDABLE bindablePositionInfo NOTIFY positionInfoChanged)

    /*! \brief Pressure altitude
     *
     *  This property holds information about the pressure altitude. If the
     *  traffic data provider provides pressure altitude, then this is reported
     *  here. If the traffic data provider does not report pressure altitude
     *  AND the current aircraft is configured to use cabin pressure for
     *  pressure altitude, then cabin pressure is reported here.
     */
    Q_PROPERTY(Units::Distance pressureAltitude READ pressureAltitude BINDABLE bindablePressureAltitude)

    /*! \brief Indicator that pressure altitude and geometric altitude are inconsistent
     *
     *  This property is true if pressure altitude and geometric altitude have
     *  been differing by unrealistic amounts for a while. This typically
     *  happens when the pressure sensor does not measure static pressure,
     *  because the device rides in a pressurized cabin, or because the app
     *  receives position data from a flight simulator while the device sensor
     *  measures the air pressure at the user's desk. If this property is true,
     *  then barometric altitude data should not be trusted.
     *
     *  Realistic atmospheric conditions (extremely low QNH together with
     *  extreme temperature deviation from ISA) account for differences of no
     *  more than about 4,000 ft. To warn, this class requires a difference of
     *  more than 5,000 ft, persisting over 30 seconds. The warning clears as
     *  soon as the difference drops below 3,000 ft, or as soon as one of the
     *  two altitudes becomes unavailable.
     */
    Q_PROPERTY(bool pressureAltitudeImplausible READ pressureAltitudeImplausible BINDABLE bindablePressureAltitudeImplausible NOTIFY pressureAltitudeImplausibleChanged)

    /*! \brief Indicator that position information is being received
     *
     *  This is a shortcut for positionInfo().isValid. This property exists
     *  because it does not change so often, and can thus be more efficient to
     *  use.
     */
    Q_PROPERTY(bool receivingPositionInfo READ receivingPositionInfo BINDABLE bindableReceivingPositionInfo)

    /*! \brief Source status
     *
     *  This property holds a translated, human-readable string that describes
     *  the status of the positionInfo source. This could typically be a string
     *  of the form "OK" or "Insufficient permission to access position info"
     */
    Q_PROPERTY(QString statusString READ statusString BINDABLE bindableStatusString)


    //
    // Getter Methods
    //

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property approximateLastValidCoordinate
     */
    [[nodiscard]] QGeoCoordinate approximateLastValidCoordinate() const {return m_approximateLastValidCoordinate.value();}

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property approximateLastValidCoordinate
     */
    [[nodiscard]] QBindable<QGeoCoordinate> bindableApproximateLastValidCoordinate() const {return &m_approximateLastValidCoordinate;}

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property icon
     */
    [[nodiscard]] QString icon() const {return m_icon.value();}

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property icon
     */
    [[nodiscard]] QBindable<QString> bindableIcon() const {return &m_icon;}

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property lastValidCoordinate
     */
    [[nodiscard]] static QGeoCoordinate lastValidCoordinate();

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property lastValidCoordinate
     */
    [[nodiscard]] QBindable<QGeoCoordinate> bindableLastValidCoordinate() {return &m_lastValidCoordinate;}

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property lastValidTrack
     */
    [[nodiscard]] static Units::Angle lastValidTT();

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property lastValidTrack
     */
    [[nodiscard]] QBindable<Units::Angle> bindableLastValidTT() {return &m_lastValidTT;}

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property mapCenter
     */
    [[nodiscard]] QGeoCoordinate mapCenter() const {return m_mapCenter.value();}

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property mapCenter
     */
    [[nodiscard]] QBindable<QGeoCoordinate> bindableMapCenter() {return &m_mapCenter;}

    /*! \brief Setter function for the property with the same name
     *
     *  @param newMapCenter New map center coordinate
     */
    void setMapCenter(const QGeoCoordinate& newMapCenter) {m_mapCenter = newMapCenter;}

    /*! \brief Getter method for property with the same name
     *
     *  @returns Property positionInfo
     */
    [[nodiscard]] Positioning::PositionInfo positionInfo() const {return m_positionInfo.value();}

    /*! \brief Getter method for property with the same name
     *
     *  @returns Property positionInfo
     */
    [[nodiscard]] QBindable<Positioning::PositionInfo> bindablePositionInfo() const {return &m_positionInfo;}

    /*! \brief Getter method for property with the same name
     *
     *  @returns Property pressureAltitude
     */
    [[nodiscard]] Units::Distance pressureAltitude() const {return m_pressureAltitude.value();}

    /*! \brief Getter method for property with the same name
     *
     *  @returns Property pressureAltitude
     */
    [[nodiscard]] QBindable<Units::Distance> bindablePressureAltitude() const {return &m_pressureAltitude;}

    /*! \brief Getter method for property with the same name
     *
     *  @returns Property pressureAltitudeImplausible
     */
    [[nodiscard]] bool pressureAltitudeImplausible() const {return m_pressureAltitudeImplausible.value();}

    /*! \brief Getter method for property with the same name
     *
     *  @returns Property pressureAltitudeImplausible
     */
    [[nodiscard]] QBindable<bool> bindablePressureAltitudeImplausible() const {return &m_pressureAltitudeImplausible;}

    /*! \brief Getter method for property with the same name
     *
     *  @returns Property receivingPositionInfo
     */
    [[nodiscard]] bool receivingPositionInfo() const {return m_receivingPositionInfo.value();}

    /*! \brief Getter method for property with the same name
     *
     *  @returns Property receivingPositionInfo
     */
    [[nodiscard]] QBindable<bool> bindableReceivingPositionInfo() {return &m_receivingPositionInfo;}

    /*! \brief Getter method for property with the same name
     *
     *  @returns Property statusString
     */
    [[nodiscard]] QString statusString() const {return m_statusString.value();}

    /*! \brief Getter method for property with the same name
     *
     *  @returns Property statusString
     */
    [[nodiscard]] QBindable<QString> bindableStatusString() const {return &m_statusString;}


    //
    // Constants
    //

    /*! \brief Threshold for the pressure altitude plausibility check
     *
     *  If pressure altitude and geometric altitude differ by more than this
     *  value, then the pair is considered physically implausible; see the
     *  documentation of the property pressureAltitudeImplausible.
     */
    static constexpr Units::Distance pressureAltitudeImplausibleThreshold = Units::Distance::fromFT(5000.0);


    //
    // Methods
    //

    /*! \brief startUpdates
     *
     *  Requests permissions if necessary and starts to provide data
     *  from the standard operating system data source (typically SatNav or
     *  WiFi) if permissions were granted.
     */
    Q_INVOKABLE void startUpdates();

    /*! \brief Request or release background location updates
     *
     *  Multiple components can independently request background location.
     *  While the app is in the background, satellite positioning keeps
     *  running only if at least one caller is registered. On iOS, this also
     *  keeps the app alive in the background.
     *
     *  @param caller  Unique identifier of the requesting component, e.g. "flightlog"
     *  @param enable  true = request background updates, false = release them
     *  @param mayAsk  true = iOS may ask the user for "Always" location access
     *  if it is missing. Set this only if the user has just started something
     *  that needs background updates. If the user does not grant access,
     *  backgroundLocationUnavailable() is emitted once that is known.
     */
    Q_INVOKABLE void setBackgroundUpdates(const QString& caller, bool enable, bool mayAsk = false);

signals:
    // Notifier signal
    void approximateLastValidCoordinateChanged();

    // Notifier signal
    void mapCenterChanged();

    // Notifier signal
    void positionInfoChanged(const Positioning::PositionInfo& info);

    // Notifier signal
    void pressureAltitudeImplausibleChanged();

    // Notifier signal
    void receivingPositionInfoChanged(bool);

    /*! \brief Emitted when background location was requested but iOS did not
     *         grant (or has not yet granted) "Always" location access
     *
     *  Monitoring of the flight will not reliably continue while the app
     *  is in the background until the user grants "Always" access, which
     *  may require a manual change in the system Settings app.
     */
    void backgroundLocationUnavailable();

    /*! \brief Emitted on iOS when background location updates were requested
     *         and are active
     *
     *  If the user was asked for "Always" location access, the signal is
     *  emitted after the user has granted it.
     */
    void backgroundLocationAvailable();

private slots:
    // Intializations that are moved out of the constructor, in order to avoid
    // nested uses of constructors in Global.
    void deferredInitialization();

    // Saves last valid position and track
    void savePositionAndTrack();

private:
    Q_DISABLE_COPY_MOVE(PositionProvider)

    QSet<QString> m_backgroundUpdateCallers;
    void updateBackgroundLocation(bool mayAsk);

#ifdef Q_OS_IOS
    // Checks the outcome after the user was asked for "Always" location
    // access. iOS does not tell the app if the user declines, or if it shows
    // no dialog at all. But the app becomes active when the dialog is closed;
    // the timer then runs for a moment only. While the dialog is open, iOS 27
    // reports the app as active, so that the state alone says nothing.
    QTimer m_backgroundPermissionTimer;

    // True from the request until the outcome was checked
    bool m_backgroundPermissionRequested {false};
#endif

    // Starts or stops satellite positioning. Without background callers, it
    // stops while the app is suspended, so that the operating system does
    // not report background location access.
    void updateSatelliteUpdates();

    // True once startUpdates() was called
    bool m_updatesRequested {false};

    // Computation method for property with the same name
    QString computeStatusString();

    // Aircraft is considered flying if speed is at least this high
    static constexpr double minFlightSpeedInKT = 30.0;
    // Hysteresis for flight speed
    static constexpr double flightSpeedHysteresis = 5.0;

    // Coordinates of EDTF airfield
    static constexpr double EDTF_lat = 48.022653;
    static constexpr double EDTF_lon = 7.832583;
    static constexpr double EDTF_ele = 244;

    PositionInfoSource_Satellite satelliteSource;

    // The incoming position info is set by a binding that monitors
    // the satelliteSource and the TrafficDataSource
    QProperty<Positioning::PositionInfo> m_incomingPositionInfo;
    Positioning::PositionInfo computeIncomingPositionInfo();

    // This method updates m_approximateLastValidCoordinate, m_lastValidCoordinate and m_lastValidTT
    // whenever m_incomingPositionInfo changes.
    void onIncomingPositionInfoUpdated();
    QPropertyNotifier m_incomingPositionInfoNotifier;

    Q_OBJECT_BINDABLE_PROPERTY(Positioning::PositionProvider, Positioning::PositionInfo, m_positionInfo, &Positioning::PositionProvider::positionInfoChanged);
    Q_OBJECT_BINDABLE_PROPERTY(Positioning::PositionProvider, QGeoCoordinate, m_approximateLastValidCoordinate, &Positioning::PositionProvider::approximateLastValidCoordinateChanged);
    QProperty<QGeoCoordinate> m_lastValidCoordinate {QGeoCoordinate(EDTF_lat, EDTF_lon, EDTF_ele)};
    QProperty<Units::Angle> m_lastValidTT;
    Q_OBJECT_BINDABLE_PROPERTY(Positioning::PositionProvider, QGeoCoordinate, m_mapCenter, &Positioning::PositionProvider::mapCenterChanged);

    Q_OBJECT_BINDABLE_PROPERTY(Positioning::PositionProvider, bool, m_receivingPositionInfo, &Positioning::PositionProvider::receivingPositionInfoChanged);
    QProperty<QString> m_icon;
    QProperty<QString> m_statusString;

    QProperty<Units::Distance> m_pressureAltitude;
    static Units::Distance computePressureAltitude();

    // This method updates m_pressureAltitudeImplausible. It is called whenever
    // m_positionInfo or m_pressureAltitude change.
    void updatePressureAltitudeImplausible();
    QPropertyNotifier m_pressureAltitudeNotifier;

    // Hysteresis for the pressure altitude plausibility check: once the warning
    // is active, it clears only when the difference drops below this value.
    static constexpr Units::Distance pressureAltitudePlausibleThreshold = Units::Distance::fromFT(3000.0);
    // The difference must persist for at least this long before the warning is raised.
    static constexpr qint64 pressureAltitudeImplausibleDwellTime_ms = 30LL*1000;
    // Measures for how long pressure altitude and geometric altitude have been
    // differing by more than pressureAltitudeImplausibleThreshold.
    QElapsedTimer m_pressureAltitudeDivergenceTimer;
    Q_OBJECT_BINDABLE_PROPERTY(Positioning::PositionProvider, bool, m_pressureAltitudeImplausible, &Positioning::PositionProvider::pressureAltitudeImplausibleChanged);
};

} // namespace Positioning
