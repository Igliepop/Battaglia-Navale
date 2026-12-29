#!/bin/bash
set -euo pipefail

# CLion may start with a smaller PATH than Terminal.
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
cd "$(dirname "$0")/../.."
root="$PWD"
branch="$(git symbolic-ref --quiet --short HEAD)" || { echo "Check out a branch first." >&2; exit 1; }
sha="$(git rev-parse HEAD)"
repo="$(gh repo view "$(git remote get-url origin)" --json nameWithOwner --jq .nameWithOwner)"

# Push exactly the commit that will be packaged. Uncommitted edits are excluded.
git push origin "HEAD:refs/heads/$branch"

scratch="$(mktemp -d "${TMPDIR:-/tmp}/battaglianavale-release.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT
mkdir -p "$scratch/source" "$root/dist"
git archive "$sha" | tar -x -C "$scratch/source"
cd "$scratch/source"
export PKG_CONFIG_PATH="$(brew --prefix raylib)/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
export CMAKE_PREFIX_PATH="$(brew --prefix sfml):${CMAKE_PREFIX_PATH:-}"
export BUILD_DIR="$scratch/build"
export DIST_DIR="$scratch/dist"
cmake -S . -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD_DIR" --config Release
bash .github/packaging/package-macos.sh

shopt -s nullglob
packages=("$DIST_DIR"/*.pkg)
if (( ${#packages[@]} != 1 )); then
    echo "Expected exactly one macOS package." >&2
    exit 1
fi
package="$root/dist/BattagliaNavale-macOS-$(uname -m)-${sha:0:12}.pkg"
cp "${packages[0]}" "$package"
echo "Package saved to $package"

# The Windows workflow creates the release only when main.cpp changed.
run_number=""
for ((i=0; i<12; i++)); do
    run_number="$(gh api --method GET "repos/$repo/actions/workflows/release.yml/runs" \
        -f "head_sha=$sha" -f "branch=$branch" -f event=push -f per_page=20 \
        --jq '.workflow_runs[0].run_number // empty')"
    [[ -n "$run_number" ]] && break
    sleep 5
done
if [[ -z "$run_number" ]]; then
    echo "No release workflow was found for this push. The local package is ready at $package."
    exit 0
fi

tag="v.0.2.$run_number-beta"
echo "Waiting for GitHub release $tag ..."
for ((i=0; i<180; i++)); do
    if gh release view "$tag" --repo "$repo" >/dev/null 2>&1; then
        gh release upload "$tag" "$package" --repo "$repo" --clobber
        echo "Uploaded $package to $tag"
        exit 0
    fi
    sleep 10
done
echo "Release not available yet. Package remains at $package." >&2
exit 1
