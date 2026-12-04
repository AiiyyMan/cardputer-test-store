# Test Store catalogue

The list of apps in the
[Test Store](https://github.com/AiiyyMan/cardputer-test-store-app), our
fork of the official CardputerZero store, and the web page that shows them.

- catalogue: https://aiiyyman.github.io/cardputer-test-store/registry.json
- web page: https://aiiyyman.github.io/cardputer-test-store/ (one app:
  `#/apps/<share code>`, for example `#/apps/SHRK`)

## How an app gets into the catalogue

1. The app's repository has an `app-builder.json` with a `store` section
   (the same file the official store uses: summary, description,
   categories, icon, screenshots, share code, permissions).
2. Its GitHub workflow builds the `.deb` for the device and, on a push to
   `main` with a new `version`, publishes it as a GitHub release. Sky
   Shriek's [`release.yml`](https://github.com/AiiyyMan/bgs-skyshriek/blob/main/.github/workflows/release.yml)
   is the example to copy.
3. Its repository is listed in [`catalogue/apps.txt`](catalogue/apps.txt).

## How the catalogue is built

[`catalogue.yml`](.github/workflows/catalogue.yml) runs
[`scripts/make-registry.py`](scripts/make-registry.py) on every push and
every 30 minutes. For each app it:

- takes the newest release, which must hold exactly one `.deb`;
- checks that the package name, version and architecture match the
  app's `app-builder.json`;
- records the package's size and checksums, which the store checks
  before installing.

It then publishes `registry.json` and the web page with GitHub Pages. An
app with a problem is skipped and listed under `problems` in
`registry.json`; the others are still published.

The catalogue is in the official format, so the same `app-builder.json`
and `.deb` can be sent to the official store later.

To build it by hand:

    python3 scripts/make-registry.py catalogue/apps.txt public

`GITHUB_TOKEN`, if set, is used for GitHub's API.

## The web page

[`site/`](site) is our own page, in the style of the official store's
site, which has no licence and loads analytics. Ours has no analytics,
cookies or trackers. It reads `registry.json` and shows the apps, their
categories, and one page per app with its screenshots, description,
permissions, source and release.

## Licence

MIT. See [LICENSE](LICENSE).
