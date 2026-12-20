#!/usr/bin/env bash
set -euo pipefail

REPO="latanyas199133-afk/Mygdmods"
TAG="${1:-group-finder-v1.4.1}"

command -v gh >/dev/null 2>&1 || { echo "Missing GitHub CLI (gh). Install it from https://cli.github.com/"; exit 1; }
command -v geode >/dev/null 2>&1 || { echo "Missing Geode CLI. Install it from https://github.com/geode-sdk/cli/releases"; exit 1; }

echo "Checking GitHub release $TAG..."
if ! gh release view "$TAG" --repo "$REPO" >/dev/null 2>&1; then
  echo "Release $TAG does not exist yet."
  echo "Build and publish it from GitHub Actions first:"
  echo "https://github.com/$REPO/actions/workflows/groupfinder-android64.yml"
  exit 1
fi

ASSET_URL="$(gh release view "$TAG" --repo "$REPO" --json assets --jq '.assets[] | select(.name | endswith(".geode")) | .url' | head -n 1)"
if [[ -z "$ASSET_URL" ]]; then
  echo "No .geode package is attached to release $TAG."
  exit 1
fi

echo
echo "Ready to submit Group Finder to the Geode Index."
echo "Package: $ASSET_URL"
echo
echo "The Geode CLI will ask you to authenticate and confirm the submission."
echo "A new mod submission still requires approval by a Geode Index admin."
echo

geode index login
geode index mods create
