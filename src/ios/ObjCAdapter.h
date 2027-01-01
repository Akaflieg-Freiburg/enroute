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

        /*! \brief Result of enableBackgroundLocation() */
        enum class BackgroundLocation {
            Active,      /*!< Background location updates are active */
            Requested,   /*!< The user was asked for "Always" location access, the answer is not known yet */
            Unavailable  /*!< "Always" location access is missing */
        };

        /*! \brief Request background location updates
         *
         *  Starts the background-location keep-alive if "Always" location
         *  access has already been granted. Otherwise, if mayAsk is set and
         *  the user has not denied location access, asks for "Always"
         *  access. iOS shows its dialog only while the app is in front. Once
         *  the user has answered, iOS ignores further requests without
         *  telling the app. The user must then fix this in Settings.
         *
         *  The result Requested does not mean that a dialog is shown. Call
         *  this method again with mayAsk set to false once the user had the
         *  chance to answer.
         *
         *  @param mayAsk True if the user may be asked for access
         *
         *  @param alreadyAnswered True if the user has answered that dialog
         *  before. The method then does not ask to change from "While Using
         *  the App" to "Always", because iOS would ignore it.
         *
         *  @returns See BackgroundLocation
         */
        static BackgroundLocation enableBackgroundLocation(bool mayAsk, bool alreadyAnswered);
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
