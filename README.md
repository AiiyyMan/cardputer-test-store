# Test Store catalogue

The list of apps in the
[Test Store](https://github.com/AiiyyMan/cardputer-test-store-app), our
fork of the official CardputerZero store, and the web page that shows them.

- catalogue: https://aiiyyman.github.io/cardputer-test-store/registry.json
- web page: https://aiiyyman.github.io/cardputer-test-store/ (one app:
  `#/apps/<share code>`, for example `#/apps/SHRK`)

The store on the device reads `registry.json` and installs the `.deb`
packages it lists. This repository builds that file from each app's GitHub
releases. Nothing is uploaded here by hand.

## Adding an app to the store

These steps are written so that anyone, person or coding agent, can take an
app from its own repository into the store without other context. Do them
in the **app's repository**, except step 7.
[Sky Shriek](https://github.com/AiiyyMan/BGS-SkyShriek) is a complete,
working example of every step: when in doubt, copy what it does.

### 1. The repository

- It must be **public**: the store downloads the package, icon and
  screenshots from GitHub with no login.
- It must contain no secrets, tokens, personal details or private paths,
  in its files or its history.

### 2. The program

- It runs on the CardputerZero: Debian 13, 64-bit ARM (`arm64`), glibc 2.41,
  a 320×170 screen, started from the stock launcher.
- It runs as the normal user, never as root, and starts no background
  service.
- It must not send anything about the device or the user anywhere: no
  analytics, crash reports or tracking. Say in the listing what it uses the
  network for, if at all.
- It exits cleanly (for example on `Esc`), back to the launcher.

### 3. The package (`.deb`)

One `.deb` per version, `Architecture: arm64` (or `all`), with this layout:

| File in the package | What it is |
|---|---|
| `/usr/share/APPLaunch/bin/<bin_name>` | the program, mode 755 |
| `/usr/share/APPLaunch/applications/<package_name>.desktop` | the launcher entry |
| `/usr/share/APPLaunch/share/images/<package_name>_100.png` | the launcher icon, 100×100 PNG |

Name every file after the package, so no two apps' packages contain the same
file. The launcher entry:

    [Desktop Entry]
    Name=<app name>
    Exec=/usr/share/APPLaunch/bin/<bin_name>
    Terminal=false
    Icon=share/images/<package_name>_100.png
    Type=Application

`Icon` is relative to `/usr/share/APPLaunch`. The package's `control` file
needs `Package` (the same as `package_name` below), `Version` (the same as
`version`), `Architecture`, `Maintainer`, `Description`, and a `Depends`
line for anything the program needs that a fresh device might not have
(for example `alsa-utils` for `arecord`). Build it with
`dpkg-deb --root-owner-group`, so the files are owned by root.

Sky Shriek's `make deb` target in its
[Makefile](https://github.com/AiiyyMan/BGS-SkyShriek/blob/main/Makefile) does
all of this.

### 4. `app-builder.json`, at the top of the repository

The same file the official store uses. Every field below is read:

```json
{
  "package_name": "myapp",
  "version": "0.1.0",
  "app_name": "My App",
  "bin_name": "myapp",
  "description": "One line about the app",
  "store": {
    "summary": "One sentence shown on the app's card",
    "description": "A few short paragraphs for the app's page.\n\nBlank lines are written \\n\\n.",
    "categories": ["Games"],
    "icon": "store/icon.png",
    "screenshots": ["store/screenshots/1-start.png"],
    "license": "MIT",
    "source_repo": "https://github.com/AiiyyMan/myapp",
    "author": { "github": "AiiyyMan", "display_name": "AiiyyMan" },
    "share_code": "MYAP",
    "permissions": {
      "camera": false,
      "microphone": false,
      "imu": false,
      "network": false,
      "additional_hardware": false,
      "background_service": false,
      "external_display": false
    }
  }
}
```

- `package_name`: lower case letters, digits and `-`; never changes once
  published.
- `version`: the package's version. **Each release needs a new one.**
- `categories`: one or two of `System Tools`, `Development`,
  `Hardware & IoT`, `Security`, `Radio & Comms`, `AI`, `Creative & Office`,
  `Media`, `Games`, `Emulators`, `Education`, `Lifestyle`, `Other`, spelled
  exactly like that.
- `icon`: a 256×256 PNG in the repository, for the store and web page.
- `screenshots`: PNGs of the real screen, 320×170, in the order to show.
  Optional but expected.
- `share_code`: four upper-case letters or digits, unique in the catalogue.
  Taken: `SHRK` (Sky Shriek), `TEST` (Test Store),
  `DNGC` (Dungeon Coder), `STAR` (Star Explorer).
- `permissions`: set to `true` whatever the app uses; the store shows them
  before installing.

### 5. The release workflow

Copy Sky Shriek's
[`.github/workflows/release.yml`](https://github.com/AiiyyMan/BGS-SkyShriek/blob/main/.github/workflows/release.yml)
and change its build and package commands for the app. On every push it runs
the tests and builds the `.deb` for `arm64` (cross-compiling with
`aarch64-linux-gnu-gcc` on GitHub's Ubuntu machines). On a push to `main`
whose `version` has no release yet, it publishes a GitHub release `v<version>`
with exactly these files:

- the one `.deb`
- `SHA256SUMS`

A release must not have more than one `.deb`, and must not be a draft or a
pre-release, or the catalogue cannot use it.

### 6. Publish

Push to `main`. Check that the workflow passed and the release
`v<version>` exists with its `.deb`.

### 7. List the app in the catalogue (this repository)

Add the app's repository as one line, `owner/name`, to
[`catalogue/apps.txt`](catalogue/apps.txt), and push. If the app's
repository is renamed, change its line here too.

### 8. Check it arrived

The catalogue workflow runs on every push here and every 30 minutes, and
takes each app's newest release. To rebuild at once, for example after
making an app's repository public, run it by hand: Actions, Catalogue, Run
workflow. In its log, the "Build registry.json" step
lists every app it published and a `problems` line. An app with a problem is
left out and the reason listed (also under `problems` in `registry.json`).
The usual reasons are a version or package name that doesn't match
`app-builder.json`, an unknown category, a missing icon, or a release with no
`.deb`.

To try it before pushing, run the generator yourself (it needs
`dpkg-deb`):

    python3 scripts/make-registry.py catalogue/apps.txt /tmp/catalogue

Finally, on the device, open the Test Store: the app should be listed, and
install, run and remove cleanly.

### Updating an app

Raise `version` in `app-builder.json`, and in the build if it is set there
too, then push to `main`. The new release reaches the catalogue within 30
minutes, and the Test Store offers it as an update.

## How the catalogue is built

[`catalogue.yml`](.github/workflows/catalogue.yml) runs
[`scripts/make-registry.py`](scripts/make-registry.py). For each app it:

- takes the newest release, which must hold exactly one `.deb`;
- checks that the package name, version and architecture match the
  app's `app-builder.json` at that release;
- records the package's size and checksums, which the store checks
  before installing;
- links the icon and screenshots from the release's commit.

It then publishes `registry.json` and the web page with GitHub Pages. The
catalogue is in the official format, so the same `app-builder.json` and
`.deb` can be sent to the official store later.

## The web page

[`site/`](site) is our own page in the style of the official store's site.
It has no analytics, cookies or trackers. It reads `registry.json` and shows
the apps, their categories, and one page per app with its screenshots,
description, permissions, source and release.

## Licence

MIT. See [LICENSE](LICENSE).
