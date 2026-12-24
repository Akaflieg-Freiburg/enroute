#!/usr/bin/env python3
"""
Bring the screenshots on the web site up to date.

The web site is the branch gh-pages of the GitHub repository. Its screenshots
are found in assets/images/screenshots, in the sub-directory <code> for every
language other than English:

  phone-<N>.webp    phone screenshot <N>
  tablet-<N>.webp   ten-inch screenshot <N>
  desktop-<N>.webp  ten-inch screenshot <N> in a window frame, as on Flathub

They are made from the Google Play renders that DemoRunner writes to
fastlane/metadata/android/<locale>/images. This script updates the images that
the web site has; it neither adds nor removes any. To show a further screenshot
there, add it by hand under a name from the list above.

The file _tools/screenshots.json of the web site holds the checksum of the
original of every image. Only images whose original has changed are replaced. If
there are none, nothing is committed. The WebP files themselves are not compared,
because their content depends on the version of the encoder.

Usage:
  update_screenshots.py [--source DIR] [--repo URL] [--dry-run]

Requires Pillow (Fedora: python3-pillow, elsewhere: pip3 install pillow), and
write access to the GitHub repository by SSH.
"""

import argparse
import hashlib
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True  # leave no __pycache__ in the repository
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'flatpak'))
import publish_screenshots as flathub  # noqa: E402  (also checks that Pillow is installed)
from PIL import Image, features  # noqa: E402

DEFAULT_REPO = 'git@github.com:Akaflieg-Freiburg/enroute.git'
BRANCH = 'gh-pages'
IMAGES = 'assets/images/screenshots'
CHECKSUMS = '_tools/screenshots.json'

DEVICE_DIRS = {'phone': 'phoneScreenshots', 'tablet': 'tenInchScreenshots', 'desktop': 'tenInchScreenshots'}
LOCALES = {lang or 'en': locale for locale, lang in flathub.LOCALE_LANG.items()}

QUALITY = 82
DESKTOP_WIDTH = 1600


class UpdateError(Exception):
    """Anything that must stop the caller."""


def git(site, *args):
    return subprocess.run(['git', '-C', str(site), *args], check=True, stdout=subprocess.PIPE, text=True).stdout


def find_original(name, source):
    """The render from which the image `name` of the web site is made, e.g. 'de/phone-1.webp'."""
    match = re.fullmatch(r'(?:(\w+)/)?(phone|tablet|desktop)-(\d+)\.webp', name)
    locale = match and LOCALES.get(match[1] or 'en')
    if not locale:
        raise UpdateError(f'the web site has an image with the unexpected name {IMAGES}/{name}')
    original = Path(source) / locale / 'images' / DEVICE_DIRS[match[2]] / f'{match[3]}_{locale}.png'
    if not original.is_file():
        raise UpdateError(f'the original of {IMAGES}/{name} on the web site is missing: {original}')
    return original


def convert(original, target, work):
    """Write `original` to the WebP file `target`."""
    if target.name.startswith('desktop-'):
        framed = Path(work) / 'framed.png'
        font = flathub.load_font(flathub.TITLE_SIZE * flathub.DEFAULT_SCALE)
        flathub.decorate(original, framed, flathub.DEFAULT_TITLE, flathub.DEFAULT_SCALE, font)
        image = Image.open(framed)
        image = image.resize((DESKTOP_WIDTH, round(image.height * DESKTOP_WIDTH / image.width)), Image.LANCZOS)
    else:
        image = Image.open(original).convert('RGB')
    image.save(target, quality=QUALITY)


def update(source, repo, dry_run):
    with tempfile.TemporaryDirectory(prefix='enroute-website-') as work:
        # The web site is large, fetch only what is needed
        site = Path(work) / 'site'
        subprocess.run(['git', 'clone', '--quiet', '--depth=1', '--filter=blob:none', '--sparse',
                        '--branch', BRANCH, repo, str(site)], check=True)
        git(site, 'sparse-checkout', 'set', IMAGES, Path(CHECKSUMS).parent.as_posix())

        names = sorted(path.relative_to(site / IMAGES).as_posix()
                       for path in (site / IMAGES).rglob('*') if path.is_file())
        if not names:
            raise UpdateError(f'the web site has no images in {IMAGES}')
        originals = {name: find_original(name, source) for name in names}

        checksum_file = site / CHECKSUMS
        old = json.loads(checksum_file.read_text()) if checksum_file.exists() else {}
        new = {name: hashlib.sha256(original.read_bytes()).hexdigest() for name, original in originals.items()}
        changed = [name for name in names if old.get(name) != new[name]]
        if not changed:
            print(f'All {len(names)} screenshots on the web site are up to date')
            return

        for name in changed:
            convert(originals[name], site / IMAGES / name, work)
            print(f'{originals[name].name} -> {IMAGES}/{name}')
        checksum_file.parent.mkdir(exist_ok=True)
        checksum_file.write_text(json.dumps(new, indent=2) + '\n')

        if dry_run:
            print(f'dry run: {len(changed)} of {len(names)} screenshots have changed, nothing published')
            return
        git(site, 'add', IMAGES, CHECKSUMS)
        git(site, 'commit', '--quiet', '-m', 'Website: Update screenshots')
        git(site, 'push', '--quiet', 'origin', BRANCH)
        print(f'Published {len(changed)} of {len(names)} screenshots on the web site')


def main(argv=None):
    parser = argparse.ArgumentParser(description='Bring the screenshots on the web site up to date.')
    parser.add_argument('--source', default=flathub.DEFAULT_SOURCE,
                        help=f'fastlane android metadata directory (default: {flathub.DEFAULT_SOURCE})')
    parser.add_argument('--repo', default=DEFAULT_REPO, help=f'default: {DEFAULT_REPO}')
    parser.add_argument('--dry-run', action='store_true', help='convert, but do not publish')
    args = parser.parse_args(argv)
    try:
        if not features.check('webp'):
            raise UpdateError('this installation of Pillow does not support WebP')
        update(args.source, args.repo, args.dry_run)
    except UpdateError as error:
        sys.exit(f'update_screenshots: {error}')
    except subprocess.CalledProcessError as error:
        sys.exit(f'update_screenshots: {" ".join(error.cmd)} failed with exit code {error.returncode}')


if __name__ == '__main__':
    main()
