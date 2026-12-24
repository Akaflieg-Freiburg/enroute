# MapLibre in enroute

The moving map is drawn by [QMapLibre](https://github.com/maplibre/maplibre-native-qt),
the Qt bindings of [MapLibre Native](https://github.com/maplibre/maplibre-native).
Both are compiled as part of enroute and linked statically on every platform, see
`3rdParty/CMakeLists.txt`.

## Forks and patches

The submodule `3rdParty/maplibre-native-qt` is a fork, and so is MapLibre Native, which
is a submodule of that fork. Every patch is one commit on top of an upstream commit.

[Akaflieg-Freiburg/maplibre-native](https://github.com/Akaflieg-Freiburg/maplibre-native),
branch `enroute/qt-3.0`, based on `b50faeb9a24e`:

| Patch | Why | When to drop it |
|---|---|---|
| Fix label collision issue | Shows the labels on both sides of a shared airspace boundary, see [airspace-label-investigation.md](airspace-label-investigation.md) | Upstream takes `text-offset` into account for the collision of line labels |
| Build static instead of object libraries under Xcode | iOS builds with Xcode do not link otherwise | CMake issue 22415 is fixed, or MapLibre no longer uses object libraries |

[Akaflieg-Freiburg/maplibre-native-qt](https://github.com/Akaflieg-Freiburg/maplibre-native-qt),
branch `enroute/3.0`, based on `45ab7f6`:

| Patch | Why | When to drop it |
|---|---|---|
| fix compilation with Qt 6.10.1 | `LocationPrivate`, and a warning | Included in upstream 4.0 |
| Use project-relative paths instead of CMAKE_SOURCE_DIR | Building as part of enroute | Included in upstream since `ed7cc1d` |
| Add options MLN_QT_WITH_TESTS and MLN_QT_INSTALL | enroute needs neither the tests nor the install rules | Upstream offers something similar |
| Provide the plugin targets under their exported names | `QMapLibre::PluginGeoServices` and `QMapLibre::PluginQml` exist without installation | Upstream does the same |
| Use the patched maplibre-native of Akaflieg-Freiburg | Points the submodule to the other fork | Never |

The unit test `MapLibreLabels` (`tests/tst_MapLibreLabels.cpp`) fails if the fix for the
labels is missing. It tests the behaviour and not the patch, so it remains valid if
upstream solves the problem in another way.

**Never force-push or delete a branch `enroute/*` of the forks.** Older versions of
enroute, and the manifests on Flathub, refer to their commits. GitHub serves only
commits that a branch contains.

## Old copies in the Qt kits

Until December 2026, QMapLibre, libzip and zlib were installed into the Qt kits. Remove
these copies. They do no harm in a development build on the desktop, but `macdeployqt` and
similar tools ship what they find in the kit, so that the app would contain a second,
outdated QMapLibre. On iOS, the old headers and static libraries could get mixed with the
ones that are built with the app. CMake therefore refuses to configure if it finds an old
QMapLibre, for Android, for iOS and for builds with `QTDEPLOY=ON`.

The files are those that `enrouteDependencies` installed, listed in the files
`build-*/install_manifest.txt` there. In the kit, they are

- `lib/QMapLibre*`, `lib/libQMapLibre*`, `lib/cmake/QMapLibre`, `include/QMapLibre*`, `include/mbgl`
- `plugins/geoservices/*qtgeoservices_maplibre*`, `qml/MapLibre`
- `lib/libzip*`, `lib/cmake/libzip`, `lib/pkgconfig/libzip.pc`, `include/zip.h`, `include/zipconf.h`
- on iOS also `plugins/geoservices/objects-*/qtgeoservices_maplibre_init`, `lib/libz.*`, `include/zlib.h`, `include/zconf.h`, `share/pkgconfig/zlib.pc`, `share/man/man3/zlib.3`

## Changing a patch, or adding one

Commit to the branch `enroute/*` of the fork. Push MapLibre Native first, then the
QMapLibre commit that refers to it, then the enroute commit that refers to QMapLibre.

## Moving to a newer version of QMapLibre

1. Find the commit of MapLibre Native that the new version of QMapLibre uses:
   `git ls-tree <version> vendor/maplibre-native`
2. In the fork of MapLibre Native, create a **new** branch from that commit, for
   instance `enroute/qt-4.0`. Apply the patches with `git cherry-pick -x`.
3. In the fork of QMapLibre, create a **new** branch from the new version, for instance
   `enroute/4.0`. Apply the patches that upstream does not contain yet, and let the
   submodule refer to the branch of step 2.
4. In enroute, let the submodule refer to the branch of step 3 and adapt
   `3rdParty/CMakeLists.txt`. The unit test `MapLibreLabels` must pass.
5. Compare the map with the previous version on every platform. The document
   [airspace-label-investigation.md](airspace-label-investigation.md) names places where
   the labels are critical.

Known about version 4.0 (upstream `main`, checked on 2026-12-23 at `399311e`, which uses
MapLibre Native `702ebc6114ad`):

- The labels still need the patch. The files and functions that it changes still exist.
- The QML module for QtLocation is called `MapLibre.Location` instead of `MapLibre`, and
  the plugin target `QMapLibre::PluginQmlLocation` instead of `QMapLibre::PluginQml`.
- The renderer is new and supports Metal, Vulkan and OpenGL. `src/main.cpp` asks for
  OpenGL, which needs to be reconsidered.
