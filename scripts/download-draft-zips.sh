#!/usr/bin/env bash
# usage: download-draft-zips.sh <tag> <out dir>     (needs GH_TOKEN, run in a repository checkout or set GITHUB_REPOSITORY)
# Downloads the .zip assets of the DRAFT GitHub release for <tag> into <out dir> and writes its id to
# <out dir>/.release-id. Exit 1 when there is no draft or it has no zips.
set -uo pipefail
tag=${1:?tag}; out=${2:?out dir}
repo=${GITHUB_REPOSITORY:?GITHUB_REPOSITORY must be set}
[[ "$tag" =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "error: bad tag '$tag'" >&2; exit 2; }
id=$(gh api "repos/$repo/releases" --paginate -q ".[] | select(.tag_name==\"$tag\" and .draft) | .id" | head -1)
[[ -n "$id" ]] || { echo "error: no draft release for $tag: run 'Release prepare' first" >&2; exit 1; }
mkdir -p "$out"
count=0
while read -r aid name; do
  [[ -n "$aid" ]] || continue
  gh api -H "Accept: application/octet-stream" "repos/$repo/releases/assets/$aid" > "$out/$name" || { echo "error: cannot download $name" >&2; exit 1; }
  count=$((count + 1))
done < <(gh api "repos/$repo/releases/$id/assets" -q '.[] | select(.name|endswith(".zip")) | "\(.id) \(.name)"')
[[ "$count" -gt 0 ]] || { echo "error: draft $tag has no zip assets" >&2; exit 1; }
echo "$id" > "$out/.release-id"
ls -l "$out"
