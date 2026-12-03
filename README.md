# Workshop

Our own app store for the M5Stack **CardputerZero**. It installs and updates
our apps straight from their GitHub repositories, so a change pushed to
GitHub is on the device a minute later, without the terminal.

![Screenshot](docs/screenshot.png)

For each app it shows:

- **HERE / ON DEVICE**: the branch and commit installed on this device
- **NEWEST**: the newest commit of the app's default branch, and an
  **UPDATE** badge when the device is behind
- **VERSION**: the version the app's `app-builder.json` gives
- **APP STORE**: the version in the official CardputerZero store, and
  whether that is the same as ours or behind

`B` on an app lists all its branches, so a branch under test can be put on
the device without merging it first. Picking the default branch again goes
back.

## Keys

| Screen | Keys |
|--------|------|
| List | `Fn`+`F`/`X` (up/down) or `1`–`9` choose, `Enter` open, `S` check for updates, `Esc` quit |
| App | `Enter` install or update, `B` try a branch, `D` remove, `Esc` back |

It checks for updates every time it opens.

## Setting it up (once)

On the CardputerZero:

    git clone https://github.com/AiiyyMan/cardputer-test-store
    cd cardputer-test-store
    make
    sudo make setup

Workshop is then in the launcher's main menu. After that it updates itself:
it is the first app in its own list.

## Adding an app

Add a line to [`apps.txt`](apps.txt) and push it; every Workshop picks it up
the next time it checks. The app's repository needs a `Makefile` whose
default target builds the app and whose `install` target copies it into
`$(APPLAUNCH)`, like Sky Shriek's and Dungeon Coder's. Only these may be
installed: `bin/*`, `applications/*.desktop`, `share/images/*.png` and
`lib/<app id>/*`.

The `store package` column is the app's package name in the official store
(`-` if it has none), which is how its store version is looked up.

## How it works

The screen runs small shell scripts and shows their output:

| Script | Does |
|--------|------|
| `scripts/ws-sync` | fetches `apps.txt`, then each app's branches (`git ls-remote`), its `app-builder.json` version, and its version in the official store (the store's public package list on GitHub). Prints a table, so it is also useful on its own. |
| `scripts/ws-install ID [BRANCH]` | fetches the branch into `~/.workshop/src/ID`, runs `make`, then `make install` into a temporary folder |
| `scripts/ws-remove ID` | takes an app out |
| `scripts/workshop-helper` | the only part that runs as root: copies the temporary folder into `/usr/share/APPLaunch`, keeping a list of each app's files so it can remove them. It refuses anything outside the folders above, links, and files that belong to another app or to a package from the official store. |

`sudo make setup` installs the helper as `/usr/local/sbin/workshop-helper`
and a sudo rule that lets you run that one helper without a password.
`sudo make uninstall` removes the Workshop, the helper and the rule.

What the scripts learn is kept in `~/.workshop`. A build's full output is in
`~/.workshop/build-ID.log`.

## Testing without a device

    make headless
    WORKSHOP_HOME=/tmp/ws WORKSHOP_ROOT=/tmp/ws-root WORKSHOP_SCRIPT='%%%@' ./workshop-headless

`WORKSHOP_ROOT` sends installs to a pretend launcher folder instead of the
real one (it is ignored when the helper is run through sudo).
`WORKSHOP_SCRIPT` presses keys: `%` waits 3 seconds, `@` saves a
screenshot, `{` `}` are up and down, `$` Enter, `#` Esc.
