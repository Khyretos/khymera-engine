#!/bin/bash
# Makes the GitHub Releases match .github/releases/ (.github/workflows/publish-release.yml, docs/RELEASES.md):
#   <tag>.sha256   the tested downloads, sha256sum's format; the files are fetched from $FROM/<tag>/ and checked
#   <tag>.md       the release text
#   <tag>.hidden   while this file is there the release is a draft that visitors don't see (a faulty download)
# A release that already holds exactly these files is left alone. One with other files is hidden first, gets the new
# files and text, and is shown again only when GitHub's own SHA-256 of every file is the tested one.
# Needs gh with GH_TOKEN, REPO (owner/name), FROM (an address) and RUNNER_TEMP. Usage: publish_release.sh [FOLDER]
set -euo pipefail
folder=$(cd "${1:-.github/releases}" && pwd)

release() { gh api "repos/$REPO/releases?per_page=100" --jq ".[] | select(.tag_name == \"$1\") | $2"; } # drafts too
held() { release "$1" '.assets[] | select(.name | endswith(".sha256") | not) | (.digest | ltrimstr("sha256:")) + "  " + .name' | sort; }

for list in "$folder"/*.sha256; do
	[ -f "$list" ] || continue
	tag=$(basename "$list" .sha256)
	id=$(release "$tag" .id)
	if [ -f "$folder/$tag.hidden" ]; then
		if [ -n "$id" ]; then gh api -X PATCH "repos/$REPO/releases/$id" -F draft=true --silent; fi
		echo "$tag: hidden"
		continue
	fi
	if [ -n "$id" ] && [ "$(release "$tag" .draft)" = false ] && [ "$(held "$tag")" = "$(sort "$list")" ]; then
		echo "$tag: already published with these files, left alone"
		continue
	fi
	dist="$RUNNER_TEMP/$tag"
	mkdir -p "$dist"
	while read -r sum name; do
		curl -fsSL --retry 5 --retry-all-errors -o "$dist/$name" "$FROM/$tag/$name"
		echo "$sum  $name" >"$dist/$name.sha256"
	done <"$list"
	(cd "$dist" && sha256sum --check --strict "$list")
	pre=false
	case "$tag" in *-*) pre=true ;; esac
	if [ -z "$id" ]; then
		gh release create "$tag" "$dist"/* --repo "$REPO" --verify-tag --draft --title "Khymera Engine $tag" --notes-file "$folder/$tag.md"
		id=$(release "$tag" .id)
	else
		gh api -X PATCH "repos/$REPO/releases/$id" -F draft=true --silent
		gh release upload "$tag" "$dist"/* --repo "$REPO" --clobber
		gh release edit "$tag" --repo "$REPO" --notes-file "$folder/$tag.md"
	fi
	if [ "$(held "$tag")" != "$(sort "$list")" ]; then
		echo "::error::$tag: GitHub holds other files than the tested ones; the release stays hidden"
		exit 1
	fi
	gh api -X PATCH "repos/$REPO/releases/$id" -F draft=false -F prerelease=$pre --silent
	echo "$tag: published"
done
