#!/bin/bash
set -euo pipefail

# CLion may start with a smaller PATH than Terminal.
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
cd "$(dirname "$0")/../.."
root="$PWD"
branch="$(git symbolic-ref --quiet --short HEAD)" || { echo "Check out a branch first." >&2; exit 1; }
sha="$(git rev-parse HEAD)"
repo="$(gh repo view "$(git remote get-url origin)" --json nameWithOwner --jq .nameWithOwner)"
# Compare the remote branch before and after this push.
remote_ref="$(git ls-remote --heads origin "refs/heads/$branch")"
before="${remote_ref%%[[:space:]]*}"
if [[ -n "$before" ]] && ! git cat-file -e "$before^{commit}" 2>/dev/null; then
    git fetch origin "refs/heads/$branch"
fi

# Push exactly the commit that will be packaged. Uncommitted edits are excluded.
git push origin "HEAD:refs/heads/$branch"

if [[ -z "$before" ]]; then
    # For a new branch, compare with main when possible.
    before="$(git merge-base "$sha" origin/main 2>/dev/null || true)"
fi
if [[ -n "$before" ]]; then
    if git diff --quiet "$before" "$sha" -- main.cpp; then
        echo "main.cpp did not change in this push. Skipping macOS packaging."
        exit 0
    fi
elif ! git diff-tree --root --no-commit-id --name-only -r "$sha" -- main.cpp | grep -q '^main.cpp$'; then
    echo "No main.cpp change found. Skipping macOS packaging."
    exit 0
fi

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
# Read the workflow run number without waiting for the Windows build.
run_number=""
for ((i=0; i<12; i++)); do
    run_number="$(gh api --method GET "repos/$repo/actions/workflows/release.yml/runs" \
        -f "head_sha=$sha" -f "branch=$branch" -f event=push -f per_page=20 \
        --jq '.workflow_runs[0].run_number // empty')"
    [[ -n "$run_number" ]] && break
    sleep 5
done
if [[ -z "$run_number" ]]; then
    package="$root/dist/BattagliaNavale-macOS-$(uname -m)-${sha:0:12}.pkg"
    cp "${packages[0]}" "$package"
    echo "No release workflow run found. Package saved to $package" >&2
    exit 1
fi

tag="v.0.2.$run_number-beta"
package="$root/dist/BattagliaNavale-macOS-$(uname -m)-$tag.pkg"
cp "${packages[0]}" "$package"
echo "Package saved to $package"

if ! gh release view "$tag" --repo "$repo" >/dev/null 2>&1; then
    gh release create "$tag" --repo "$repo" --target "$sha" \
        --title "Battaglia Navale $tag" \
        --notes "Build for $sha." --prerelease || {
            # Another publisher may have created the release concurrently.
            gh release view "$tag" --repo "$repo" >/dev/null
        }
fi
gh release upload "$tag" "$package" --repo "$repo" --clobber
echo "Uploaded $package to $tag"
