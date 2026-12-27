#include <stdio.h>
#include <QtCore/QString>

#include <QObject>
#include <QQmlEngine>

class ObjCAdapter {
    public:
        static void vibrateBrief();
        static void vibrateError();
        static void vibrateLong();
        static void disableScreenSaver();
        static QString shareContent(const QByteArray&, const QString&, const QString&, const QString&);
        static QString preferredLanguage();
        static void saveToGallery(QString&);

        /*! \brief Request background location updates
         *
         *  Starts the background-location keep-alive if "Always" location
         *  access has already been granted. If authorization has not been
         *  decided yet, requests it (the system dialog is shown at most
         *  once; iOS silently ignores repeat requests once the user has
         *  answered). If access was denied, restricted, or only granted for
         *  "While Using the App", no dialog can be triggered again — the
         *  user must fix this in Settings.
         *
         *  @returns true if background location updates are active, false
         *           if authorization is missing or insufficient.
         */
        static bool enableBackgroundLocation();
        static void disableBackgroundLocation();

        /*! \brief Ask for the permission to show notifications
         *
         *  iOS shows its dialog only while the app is in front, and only
         *  once: once the user has answered, this method does nothing.
         *  Only the permission for alerts is requested; the notifications
         *  of the app are without sound.
         */
        static void requestNotificationPermission();

        /*! \brief Show a notification, without sound
         *
         *  The notification is shown only if the user has granted the
         *  permission, see requestNotificationPermission(), and only while
         *  the app is not in front. A notification with the same
         *  identifier is replaced.
         *
         *  @param identifier Name of the notification, for cancelNotification()
         *  @param title Title of the notification
         *  @param message Text of the notification
         */
        static void postNotification(const QString& identifier, const QString& title, const QString& message);

        /*! \brief Remove a notification
         *
         *  @param identifier Name that was given to postNotification()
         */
        static void cancelNotification(const QString& identifier);
};
