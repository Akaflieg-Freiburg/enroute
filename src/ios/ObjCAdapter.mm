#include "ObjCAdapter.h"
#include <QtCore/QString>
#import <Foundation/Foundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <UIKit/UIKit.h>

#import <CoreLocation/CoreLocation.h>
#import <UserNotifications/UserNotifications.h>
#import "ObjectiveC.h"


//MARK: Vibration
void ObjCAdapter::vibrateBrief() {
    AudioServicesPlayAlertSound(1519);
}

void ObjCAdapter::vibrateError() {
    /*UINotificationFeedbackGenerator *myGen = [[UINotificationFeedbackGenerator alloc] init];
     [myGen prepare];
     [myGen notificationOccurred: UINotificationFeedbackTypeError];*/
    AudioServicesPlayAlertSound(1107);
}

void ObjCAdapter::vibrateLong() {

    AudioServicesPlayAlertSound(kSystemSoundID_Vibrate);
}



//MARK: File Transfer
auto ObjCAdapter::shareContent(const QByteArray& contentByteArray, const QString& mimeType, const QString& fileNameTemplate, const QString& fileExtension) -> QString
{
    
    auto content = contentByteArray.toNSData();
    
    NSURL *tmpDirURL = [NSURL fileURLWithPath:NSTemporaryDirectory() isDirectory:YES];
    NSURL *fileURL = [[tmpDirURL URLByAppendingPathComponent:fileNameTemplate.toNSString()] URLByAppendingPathExtension:fileExtension.toNSString()];
    
    if (fileURL && [content writeToURL: fileURL atomically: YES]) {
        UIWindow *keyWindow = nil;
        for (UIWindowScene* windowScene in [UIApplication sharedApplication].connectedScenes) {
            if (windowScene.activationState == UISceneActivationStateForegroundActive) {
                keyWindow = windowScene.windows.firstObject;
                break;
            }
        }
        UIViewController *rootViewController = keyWindow.rootViewController;
        UIActivityViewController *activityController = [[UIActivityViewController alloc]
                                                        initWithActivityItems: @[fileURL]
                                                        applicationActivities: nil];
        
        if ([[UIDevice currentDevice] userInterfaceIdiom] == UIUserInterfaceIdiomPad) {
            CGSize screenSize = [UIScreen mainScreen].bounds.size;
            activityController.popoverPresentationController.sourceView = rootViewController.view;
            activityController.popoverPresentationController.sourceRect = CGRectMake(screenSize.width - 30, 30,0,0);
        }
        [rootViewController presentViewController:activityController animated:YES completion:nil];
        [activityController release];
        return {};
    }
    
    return "Failed to write file";
}


//MARK: Misc
QString ObjCAdapter::preferredLanguage() {
    //TODO: Use preferredLocalizationsFromArray: later
    NSString *language = [[[NSBundle mainBundle] preferredLocalizations] objectAtIndex: 0];
    return QString::fromNSString(language);
}


void ObjCAdapter::disableScreenSaver() {
    [[UIApplication sharedApplication] setIdleTimerDisabled:YES];
}

void ObjCAdapter::saveToGallery(QString& path) {
    // imageNamed: looks up bundle assets. The argument is a file path.
    UIImage* image = [UIImage imageWithContentsOfFile:path.toNSString()];
    if (image == nil) {
        return;
    }
    UIImageWriteToSavedPhotosAlbum(image, Nil, Nil, Nil);
}


//MARK: Background Location

static CLLocationManager* s_bgLocationManager = nil;
// Intentionally never released: this is a singleton for the lifetime of the
// process, not a leak. ObjCAdapter has no instance/destructor to hook a
// teardown into, and the manager must stay alive for as long as the app can
// still be asked to re-enable background location (e.g. the next flight).

ObjCAdapter::BackgroundLocation ObjCAdapter::enableBackgroundLocation(bool mayAsk, bool alreadyAnswered) {
    if (s_bgLocationManager == nil) {
        s_bgLocationManager = [[CLLocationManager alloc] init];
    }

    CLAuthorizationStatus status = s_bgLocationManager.authorizationStatus;
    if (status != kCLAuthorizationStatusAuthorizedAlways) {
        // The app asks for "While Using" access when it starts. Coming from
        // there, iOS shows a dialog that offers to change to "Always", but only
        // once. It does not tell whether it shows the dialog, nor that the user
        // has kept "While Using". The caller needs to find out by calling again.
        if (mayAsk && ((status == kCLAuthorizationStatusNotDetermined)
                       || ((status == kCLAuthorizationStatusAuthorizedWhenInUse) && !alreadyAnswered))) {
            [s_bgLocationManager requestAlwaysAuthorization];
            return BackgroundLocation::Requested;
        }
        // The caller is responsible for telling the user to fix this in Settings.
        return BackgroundLocation::Unavailable;
    }

    // This manager's only job is to keep the process alive in the background;
    // Qt's own CLLocationManager (QGeoPositionInfoSource) already provides the
    // full-accuracy fix used for actual navigation. Requesting best accuracy
    // here as well would run a second full-precision GPS session for the
    // whole flight, for no functional benefit -- a needless battery cost on a
    // device that may be the pilot's only navigation instrument.
    s_bgLocationManager.desiredAccuracy = kCLLocationAccuracyThreeKilometers;
    s_bgLocationManager.allowsBackgroundLocationUpdates = YES;
    s_bgLocationManager.pausesLocationUpdatesAutomatically = NO;
    [s_bgLocationManager startUpdatingLocation];
    return BackgroundLocation::Active;
}

void ObjCAdapter::disableBackgroundLocation() {
    if (s_bgLocationManager != nil) {
        s_bgLocationManager.allowsBackgroundLocationUpdates = NO;
        [s_bgLocationManager stopUpdatingLocation];
    }
}


//MARK: Notifications

void ObjCAdapter::requestNotificationPermission() {
    UNUserNotificationCenter* center = [UNUserNotificationCenter currentNotificationCenter];
    [center requestAuthorizationWithOptions:UNAuthorizationOptionAlert
                          completionHandler:^(BOOL granted, NSError* error) {
        // Nothing to do: postNotification() finds out by itself whether the
        // permission was granted.
        (void)granted;
        (void)error;
    }];
}

void ObjCAdapter::postNotification(const QString& identifier, const QString& title, const QString& message) {
    // No sound is set, so the notification is silent. This file is compiled
    // without ARC, hence the release.
    UNMutableNotificationContent* content = [[UNMutableNotificationContent alloc] init];
    content.title = title.toNSString();
    content.body = message.toNSString();

    // Without trigger, the notification is delivered at once
    UNNotificationRequest* request = [UNNotificationRequest requestWithIdentifier:identifier.toNSString()
                                                                          content:content
                                                                          trigger:nil];
    [[UNUserNotificationCenter currentNotificationCenter] addNotificationRequest:request
                                                           withCompletionHandler:nil];
    [content release];
}

void ObjCAdapter::cancelNotification(const QString& identifier) {
    NSArray<NSString*>* identifiers = @[identifier.toNSString()];
    UNUserNotificationCenter* center = [UNUserNotificationCenter currentNotificationCenter];
    [center removePendingNotificationRequestsWithIdentifiers:identifiers];
    [center removeDeliveredNotificationsWithIdentifiers:identifiers];
}
