#!/usr/bin/env python3
"""Show the release state of the Lua apps project against the firmware channels.

The firmware and the apps both move through `main`, `beta` and `stable`. The SDK
that an app branch builds against follows the firmware branch, so the apps and
the firmware have to be promoted in a specific order:

    firmware main   0.9.0-dev      apps main   0.9.0-dev     (build only)
    firmware beta   0.9.0-beta.1   apps beta   0.9.0-beta.1  -> apps/beta/0.9
    firmware stable 0.8.0          apps stable 0.8.0         -> apps/stable/0.8

Run this from the apps repository. It reads the sibling firmware checkout (or
`--firmware`), the CDN and the published catalogs, and prints what is out of
step. It changes nothing.

Examples:
    py tools\\release.py
    py tools\\release.py --ci
    py tools\\release.py --json
    py tools\\release.py --check          # exit 1 when something is out of step
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
import urllib.error
import urllib.request
from dataclasses import dataclass, field
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]
DEFAULT_FIRMWARE = REPO_ROOT.parent / "TactilityWork"
DEFAULT_SITE = "https://shadowtrance.github.io/TactilityLuaApps"
CDN_URL = os.environ.get("TT_CDN", "https://cdn.tactilityproject.org")
CHANNELS = ("main", "beta", "stable")
USER_AGENT = "TactilityLuaApps release.py"


@dataclass
class Channel:
    name: str
    ref: str
    commit: str = ""
    base_version: str = ""
    version: str = ""
    tag: str = ""
    sdk_version: str = ""
    sdk_published: bool = False
    ci: str = ""


@dataclass
class AppsChannel:
    name: str
    sdk_version: str = ""
    catalog: str = ""
    live_apps: int | None = None
    live_created: str = ""
    runtime_version: str = ""


@dataclass
class Report:
    firmware: list[Channel] = field(default_factory=list)
    apps: list[AppsChannel] = field(default_factory=list)
    firmware_commit: str = ""
    site: str = ""
    steps: list[str] = field(default_factory=list)


def run(args: list[str], cwd: Path, check: bool = True) -> str:
    result = subprocess.run(args, cwd=cwd, capture_output=True, text=True)
    if check and result.returncode != 0:
        raise RuntimeError(f"{' '.join(args)}: {result.stderr.strip()}")
    return result.stdout.strip()


def git(root: Path, *args: str, check: bool = True) -> str:
    return run(["git", *args], root, check)


def ref_exists(root: Path, ref: str) -> bool:
    return subprocess.run(
        ["git", "rev-parse", "--verify", "--quiet", ref],
        cwd=root,
        capture_output=True,
        text=True,
    ).returncode == 0


def read_version(version: str) -> str:
    """The SDK/packaging version of a firmware base version: major.minor before 1.0.0."""
    parts = version.split(".")
    if not parts or not parts[0].isdigit():
        return version
    return parts[0] if int(parts[0]) > 0 else ".".join(parts[:2])


def catalog_for(channel: str, version: str) -> str:
    return f"{channel}/{read_version(version)}"


def fetch_json(url: str, timeout: float = 20.0):
    request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(request, timeout=timeout) as response:
        return json.load(response)


def github_repo(root: Path, remote: str) -> str:
    url = git(root, "remote", "get-url", remote, check=False)
    match = re.search(r"github\.com[:/]([^/]+/[^/.]+)", url)
    return match.group(1) if match else ""


def ci_state(repo: str, branch: str) -> str:
    if not repo:
        return ""
    try:
        output = run(
            ["gh", "run", "list", "--repo", repo, "--branch", branch, "--limit", "1",
             "--json", "status,conclusion"],
            REPO_ROOT,
            check=False,
        )
        records = json.loads(output or "[]")
    except (OSError, RuntimeError, ValueError):
        return ""
    if not records:
        return ""
    record = records[0]
    return record.get("conclusion") or record.get("status") or ""


def firmware_channels(args: argparse.Namespace, report: Report) -> None:
    root = args.firmware
    if not root.is_dir():
        raise SystemExit(f"release: firmware checkout not found: {root} (pass --firmware)")

    remote = args.remote
    if not ref_exists(root, f"{remote}/main"):
        remote = "origin"
    if args.fetch:
        run(["git", "fetch", remote, "--tags", "--prune"], root, check=False)

    report.firmware_commit = git(root, "rev-parse", "--short", f"{remote}/main", check=False)
    tags = git(root, "tag", "--list", "v*", check=False).splitlines()
    repo = github_repo(root, remote) if args.ci else ""

    for name in CHANNELS:
        ref = f"{remote}/{name}"
        if not ref_exists(root, ref):
            continue
        channel = Channel(name=name, ref=ref)
        channel.commit = git(root, "rev-parse", "--short", ref, check=False)
        channel.base_version = git(root, "show", f"{ref}:version.txt", check=False).strip()
        if name == "main":
            channel.version = f"{channel.base_version}-dev"
        elif name == "stable":
            channel.version = channel.base_version
        else:
            pattern = re.compile(rf"^v{re.escape(channel.base_version)}-beta\.(\d+)$")
            numbers = []
            for tag in tags:
                match = pattern.match(tag)
                if match:
                    numbers.append((int(match.group(1)), tag))
            if numbers:
                channel.tag = max(numbers)[1]
                channel.version = channel.tag[1:]
            else:
                channel.version = f"{channel.base_version}-beta"

        pointing = git(root, "tag", "--points-at", ref, check=False).splitlines()
        for tag in pointing:
            if tag.startswith(f"v{channel.base_version}"):
                channel.tag = tag
                break

        try:
            index = fetch_json(f"{CDN_URL}/sdk/{channel.version}/index.json")
            channel.sdk_published = bool(index.get("version"))
        except (urllib.error.URLError, ValueError, TimeoutError):
            channel.sdk_published = False
        if args.ci:
            channel.ci = ci_state(repo, name)
        report.firmware.append(channel)


def apps_channels(args: argparse.Namespace, report: Report) -> None:
    for name in CHANNELS:
        ref = f"origin/{name}"
        if not ref_exists(REPO_ROOT, ref):
            ref = name
            if not ref_exists(REPO_ROOT, ref):
                continue
        properties = git(REPO_ROOT, "show", f"{ref}:tactility.properties", check=False)
        version = ""
        for line in properties.splitlines():
            if line.startswith("sdk.version="):
                version = line.split("=", 1)[1].strip()
        channel = AppsChannel(name=name, sdk_version=version)
        if version:
            channel.catalog = catalog_for(name, version)
            try:
                catalog = fetch_json(f"{args.site}/apps/{channel.catalog}/apps.json")
                apps = catalog.get("apps") or []
                channel.live_apps = len(apps)
                channel.live_created = catalog.get("created", "")
                for app in apps:
                    if app.get("appId") == "tactility.luaruntime":
                        channel.runtime_version = app.get("appVersionName", "")
            except (urllib.error.URLError, ValueError, TimeoutError):
                channel.live_apps = None
        report.apps.append(channel)


def next_steps(report: Report) -> list[str]:
    firmware = {channel.name: channel for channel in report.firmware}
    apps = {channel.name: channel for channel in report.apps}
    steps: list[str] = []

    for name in CHANNELS:
        firmware_channel = firmware.get(name)
        apps_channel = apps.get(name)
        if firmware_channel is None:
            continue
        if apps_channel is None:
            steps.append(f"Create the apps '{name}' branch for firmware {firmware_channel.version}")
            continue
        if not apps_channel.sdk_version:
            steps.append(f"Add tactility.properties with sdk.version={firmware_channel.base_version} on '{name}'")
        elif apps_channel.sdk_version != firmware_channel.base_version:
            steps.append(
                f"Set sdk.version={firmware_channel.base_version} on '{name}' "
                f"(now {apps_channel.sdk_version})"
            )
        elif name != "main" and apps_channel.catalog:
            if apps_channel.live_apps is None:
                steps.append(f"Publish '{name}': {apps_channel.catalog} is not live")
            elif firmware_channel.sdk_published is False:
                steps.append(
                    f"No SDK {firmware_channel.version} on the CDN yet: publish the firmware '{name}' first"
                )

    return steps


def describe_ci(value: str) -> str:
    if not value:
        return ""
    return {
        "success": "CI passed",
        "failure": "CI failed",
        "cancelled": "CI cancelled",
        "in_progress": "CI running",
        "queued": "CI queued",
        "skipped": "",
    }.get(value, f"CI {value}")


def print_report(report: Report) -> None:
    print(f"Tactility release manager  ·  {report.firmware_commit or 'firmware not found'}")
    print()
    print("Firmware")
    for channel in report.firmware:
        sdk = "SDK published" if channel.sdk_published else "SDK missing"
        tag = f"tag {channel.tag}" if channel.tag else "no tag at head"
        ci = describe_ci(channel.ci)
        ci = f"  {ci}" if ci else ""
        print(
            f"  {channel.name:6} {channel.version:14} {channel.commit:8} "
            f"{tag:20} {sdk}{ci}"
        )

    print()
    print("Apps")
    for channel in report.apps:
        if channel.name == "main":
            target = "build only"
        elif channel.live_apps is None:
            target = f"{channel.catalog} (not live)"
        else:
            target = f"{channel.catalog} (live: {channel.live_apps} apps, Lua Runtime {channel.runtime_version or '?'})"
        print(f"  {channel.name:6} sdk {channel.sdk_version or '?':8} -> {target}")

    print()
    if report.steps:
        print("Next steps")
        for index, step in enumerate(report.steps, start=1):
            print(f"  {index}. {step}")
    else:
        print("Everything is in step.")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--firmware", type=Path, default=DEFAULT_FIRMWARE, help="firmware checkout (default: sibling TactilityWork)")
    parser.add_argument("--remote", default="upstream", help="firmware git remote (default: upstream, or origin)")
    parser.add_argument("--site", default=DEFAULT_SITE, help="published apps site")
    parser.add_argument("--fetch", action="store_true", help="fetch the firmware remote and tags first")
    parser.add_argument("--ci", action="store_true", help="include the latest GitHub Actions result")
    parser.add_argument("--json", action="store_true", help="print JSON")
    parser.add_argument("--check", action="store_true", help="exit 1 when a step is needed")
    args = parser.parse_args()

    report = Report(site=args.site)
    firmware_channels(args, report)
    apps_channels(args, report)
    report.steps = next_steps(report)

    if args.json:
        print(json.dumps(report.__dict__, indent=2, default=lambda value: value.__dict__ if hasattr(value, "__dict__") else str(value)))
    else:
        print_report(report)

    if args.check and report.steps:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
