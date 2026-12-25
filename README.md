# Enroute Flight Navigation

**Enroute Flight Navigation** is a flight navigation app for Android, iPhone and iPad, Mac and Linux. The app is free, open source, 100% non-commercial and does not collect user data. 

## Information for users

* Please have a look at the [homepage](https://akaflieg-freiburg.github.io/enroute).

* Download the app for mobile devices on [Google Play](https://play.google.com/store/apps/details?id=de.akaflieg_freiburg.enroute) and on the [App Store](https://apple.co/3Xw48u1). Download the latest binaries for sideloading on Android [here](https://github.com/Akaflieg-Freiburg/enroute/releases/latest).

* Download the app for Mac (Apple silicon and Intel, macOS 14 or later) on the [App Store](https://apple.co/3Xw48u1).

* Download the app for Linux Desktop on [flathub.org](https://flathub.org/apps/details/de.akaflieg_freiburg.enroute). Depending on your distribution, it might also be listed in your software management app.

* Read the [user manual](https://akaflieg-freiburg.github.io/enrouteManual/index.html).

## Information for developers

* Please have a look at the [wiki pages](https://github.com/Akaflieg-Freiburg/enroute/wiki).

* There is extensive [API documentation](https://akaflieg-freiburg.github.io/enroute/APIdoc) for the C++ classes.

* Developers will find automatically generated experimental builds for a variety of platforms [here](https://github.com/Akaflieg-Freiburg/enroute/releases/tag/developerBuilds).

* The app is built with CMake against Qt, see the file [.github/qt-version](.github/qt-version) for the version used. All other libraries are submodules and are built together with the app. Clone the repository with `git clone --recurse-submodules --shallow-submodules`; without the second option, the history of the map library is downloaded as well, which takes several gigabytes.
