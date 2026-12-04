#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 AiiyyMan
# SPDX-License-Identifier: MIT
"""Builds the Test Store's catalogue (registry.json) from GitHub releases.

    scripts/make-registry.py catalogue/apps.txt OUTPUT_DIR

For each repository in apps.txt it takes the newest release's .deb, checks
that its package name and version match the app-builder.json at that
release, and writes an entry in the same format as the official
CardputerZero catalogue, so the Test Store (a fork of the official store)
reads it unchanged. Icons and screenshots are linked from the release's
commit. Set GITHUB_TOKEN to avoid GitHub's rate limit.

Only the standard library and dpkg-deb are used."""
import datetime
import hashlib
import json
import os
import subprocess
import sys
import tempfile
import urllib.request
import uuid

API = "https://api.github.com"
RAW = "https://raw.githubusercontent.com"
CATEGORIES = {"System Tools", "Development", "Hardware & IoT", "Security", "Radio & Comms", "AI",
              "Creative & Office", "Media", "Games", "Emulators", "Education", "Lifestyle", "Other"}
PERMISSIONS = ["camera", "microphone", "imu", "network", "additional_hardware",
               "background_service", "external_display"]


def fetch(url, accept="application/json"):
    request = urllib.request.Request(url, headers={"Accept": accept, "User-Agent": "cardputer-test-store"})
    token = os.environ.get("GITHUB_TOKEN")
    if token and url.startswith(API):
        request.add_header("Authorization", "Bearer " + token)
    with urllib.request.urlopen(request, timeout=60) as response:
        return response.read()


def deb_field(path, name):
    return subprocess.run(["dpkg-deb", "-f", path, name], check=True,
                          capture_output=True, text=True).stdout.strip()


def entry(repo, work):
    release = json.loads(fetch(f"{API}/repos/{repo}/releases/latest"))
    tag = release["tag_name"]
    debs = [a for a in release["assets"] if a["name"].endswith(".deb")]
    if len(debs) != 1:
        raise ValueError(f"{repo} {tag}: expected one .deb, found {len(debs)}")
    asset = debs[0]
    data = fetch(asset["browser_download_url"], "application/octet-stream")
    deb = os.path.join(work, asset["name"])
    with open(deb, "wb") as f:
        f.write(data)

    builder = json.loads(fetch(f"{RAW}/{repo}/{tag}/app-builder.json", "text/plain"))
    store = builder["store"]
    package, version = deb_field(deb, "Package"), deb_field(deb, "Version")
    if package != builder["package_name"]:
        raise ValueError(f"{repo}: package {package} != app-builder.json {builder['package_name']}")
    if version != builder["version"]:
        raise ValueError(f"{repo}: version {version} != app-builder.json {builder['version']}")
    if deb_field(deb, "Architecture") not in ("arm64", "all"):
        raise ValueError(f"{repo}: not an arm64 package")
    bad = [c for c in store["categories"] if c not in CATEGORIES]
    if bad:
        raise ValueError(f"{repo}: unknown categories {bad}")

    files = f"{RAW}/{repo}/{tag}/"
    icon = files + store["icon"]
    shots = [files + s for s in store.get("screenshots", [])]
    published = release.get("published_at") or release["created_at"]
    return {
        # From the package name, which never changes, so renaming or moving
        # the repository keeps the app's ID.
        "uuid": str(uuid.uuid5(uuid.NAMESPACE_URL, f"deb:{package}")),
        "share_code": store["share_code"].upper(),
        "title": builder["app_name"],
        "summary": store["summary"],
        "description": store["description"],
        "locales": {},
        "i18n": {},
        "categories": store["categories"],
        "author": store["author"],
        "version": version,
        "published_at": published,
        "updated_at": published,
        # Everything in our catalogue is ours, so it is approved to install.
        "review": {"status": "approved"},
        "license": store["license"],
        "source_repo": store.get("source_repo", f"https://github.com/{repo}"),
        "download": {
            "type": "deb",
            "package": package,
            "url": asset["browser_download_url"],
            "md5": hashlib.md5(data).hexdigest(),
            "sha256": hashlib.sha256(data).hexdigest(),
            "size": len(data),
        },
        "depends": deb_field(deb, "Depends"),
        "permissions": {k: bool(store.get("permissions", {}).get(k, False)) for k in PERMISSIONS},
        "risk_flags": [],
        "assets": {"icon": icon, "screenshots": shots},
        "icon": icon,
        "screenshots": shots,
        "release": {"tag": tag, "url": release["html_url"]},
    }


def main():
    apps_file, out = sys.argv[1], sys.argv[2]
    repos = [line.split("#")[0].strip() for line in open(apps_file)]
    repos = [r for r in repos if r]
    apps, problems = [], []
    with tempfile.TemporaryDirectory() as work:
        for repo in repos:
            try:
                apps.append(entry(repo, work))
                print(f"{repo}: {apps[-1]['download']['package']} {apps[-1]['version']}")
            except Exception as error:  # one broken app must not hide the others
                problems.append(f"{repo}: {error}")
                print(f"{repo}: SKIPPED: {error}", file=sys.stderr)
    codes = [a["share_code"] for a in apps]
    if len(codes) != len(set(codes)):
        raise SystemExit("two apps share a share code")
    registry = {
        "schema_version": 1,
        "generated_at": datetime.datetime.now(datetime.timezone.utc).replace(microsecond=0).isoformat(),
        "registry_id": "cardputer-test-store",
        "apps": sorted(apps, key=lambda a: a["title"].lower()),
        "problems": problems,
    }
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "registry.json"), "w") as f:
        json.dump(registry, f, indent=1, ensure_ascii=False)
        f.write("\n")
    print(f"{len(apps)} apps, {len(problems)} skipped")


if __name__ == "__main__":
    main()
