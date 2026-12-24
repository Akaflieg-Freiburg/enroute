fastlane documentation
----

# Installation

Make sure you have the latest version of the Xcode command line tools installed:

```sh
xcode-select --install
```

For _fastlane_ installation instructions, see [Installing _fastlane_](https://docs.fastlane.tools/#installing-fastlane)

# Available Actions

### linuxBinary

```sh
[bundle exec] fastlane linuxBinary
```

Build Linux Binary

### gitHubRelease

```sh
[bundle exec] fastlane gitHubRelease
```

Create GitHub Release, using SSH authentication

### websiteScreenshots

```sh
[bundle exec] fastlane websiteScreenshots
```

Update the screenshots on the web site, if they have changed (dry_run:true to only check)

### flathubRelease

```sh
[bundle exec] fastlane flathubRelease
```

Create Flathub test build for release

### flathubRuntime

```sh
[bundle exec] fastlane flathubRuntime
```

Show which org.kde.Platform runtime the next Flathub release would use

### flathubScreenshots

```sh
[bundle exec] fastlane flathubScreenshots
```

Decorate the Flathub screenshots for inspection, without uploading them

----


## Android

### android build

```sh
[bundle exec] fastlane android build
```

Build Android Binary

### android metadata

```sh
[bundle exec] fastlane android metadata
```

Update Meta Data for Google Play

### android validate

```sh
[bundle exec] fastlane android validate
```

Validate a new version with Google Play

### android deployBeta

```sh
[bundle exec] fastlane android deployBeta
```

Deploy a new version to Google Play - Beta

### android promoteBetaToRelease

```sh
[bundle exec] fastlane android promoteBetaToRelease
```

Promote Beta to Release

----


## Mac

### mac build

```sh
[bundle exec] fastlane mac build
```

Build MacOS Bundle (unsigned, unnotarized, and without provisioning profile)

### mac executable

```sh
[bundle exec] fastlane mac executable
```



### mac deployTestFlight

```sh
[bundle exec] fastlane mac deployTestFlight
```

Upload to TestFlight

----

This README.md is auto-generated and will be re-generated every time [_fastlane_](https://fastlane.tools) is run.

More information about _fastlane_ can be found on [fastlane.tools](https://fastlane.tools).

The documentation of _fastlane_ can be found on [docs.fastlane.tools](https://docs.fastlane.tools).
