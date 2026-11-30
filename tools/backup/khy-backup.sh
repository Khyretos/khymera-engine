#!/usr/bin/env bash
# khy-backup.sh [--init] [--check] [REF...]: copy this repository's branches and tags into a private bare repository on
# another machine over SSH (tools/backup/README.md). Never forces: a branch that was rewritten since the last copy is
# kept beside the old one under refs/rewritten/<time>/, so nothing already there is lost. Without REFs: every local
# branch and tag.
#   KHY_BACKUP_SSH   user@host or an alias from ~/.ssh/config. Empty: KHY_BACKUP_PATH is a folder on this machine
#                    (an external disk).
#   KHY_BACKUP_PATH  the bare repository, relative to the remote home (default kk-backups/khymera-engine.git)
#   KHY_BACKUP_KEY   an SSH key file, when the alias doesn't name one
set -euo pipefail
HOST=${KHY_BACKUP_SSH:-}
[ -n "$HOST" ] || case ${KHY_BACKUP_PATH:-} in /*) ;; *) echo "set KHY_BACKUP_SSH (user@host or an ssh alias), or KHY_BACKUP_PATH to a folder" >&2; exit 2 ;; esac
REPO=${KHY_BACKUP_PATH:-kk-backups/khymera-engine.git}
SRC=$(git -C "$(dirname "${BASH_SOURCE[0]}")" rev-parse --show-toplevel)
SSH=(ssh -o BatchMode=yes -o ConnectTimeout=15)
[ -n "${KHY_BACKUP_KEY:-}" ] && SSH+=(-i "$KHY_BACKUP_KEY")
export GIT_SSH_COMMAND="${SSH[*]}"
URL=${HOST:+$HOST:}$REPO
# Run a command where the backup lives.
there_run() { if [ -n "$HOST" ]; then "${SSH[@]}" "$HOST" "$1"; else sh -c "$1"; fi; }
init=0 check=0 refs=()
for a in "$@"; do
    case $a in --init) init=1 ;; --check) check=1 ;; *) refs+=("$a") ;; esac
done

if [ $init = 1 ]; then
    # Owner only, no hooks, no remotes: it receives copies and passes nothing on.
    there_run "umask 077 && mkdir -p \"\$(dirname '$REPO')\" && { [ -d '$REPO' ] || git init --bare --quiet '$REPO'; } && chmod 700 \"\$(dirname '$REPO')\" '$REPO' && rm -f '$REPO'/hooks/*"
fi

if [ ${#refs[@]} = 0 ]; then
    mapfile -t refs < <(git -C "$SRC" for-each-ref --format='%(refname)' refs/heads refs/tags)
fi
stamp=$(date -u +%Y%m%dT%H%M%SZ)
declare -A there
while read -r sha name; do there[$name]=$sha; done < <(git -C "$SRC" ls-remote "$URL")
specs=() wanted=()
for r in "${refs[@]}"; do
    full=$(git -C "$SRC" rev-parse --symbolic-full-name "$r")
    [ -n "$full" ] || { echo "no such branch or tag: $r" >&2; exit 2; }
    sha=$(git -C "$SRC" rev-parse "$full")
    old=${there[$full]:-}
    to=$full
    if [ -n "$old" ] && [ "$old" != "$sha" ] && ! git -C "$SRC" merge-base --is-ancestor "$old" "$sha" 2>/dev/null; then
        to="refs/rewritten/$stamp/${full#refs/}"
    fi
    wanted+=("$sha $to")
    [ "${there[$to]:-}" = "$sha" ] || specs+=("$sha:$to")
done
if [ ${#specs[@]} -gt 0 ]; then
    git -C "$SRC" push --quiet --no-verify "$URL" "${specs[@]}"
fi

# Verify: every wanted ref is there with the right commit.
declare -A now
while read -r sha name; do now[$name]=$sha; done < <(git -C "$SRC" ls-remote "$URL")
bad=0
for w in "${wanted[@]}"; do
    read -r sha name <<< "$w"
    [ "${now[$name]:-}" = "$sha" ] || { echo "MISSING or different: $name (wanted $sha)" >&2; bad=1; }
done
echo "backup: ${#wanted[@]} refs checked, ${#specs[@]} pushed, $([ $bad = 0 ] && echo all present || echo NOT all present)"
[ $bad = 0 ] || exit 1

if [ $check = 1 ]; then
    # A fresh copy back from the other machine, every object checked.
    tmp=$(mktemp -d "${TMPDIR:-/tmp}/khy-backup-check.XXXXXX")
    trap 'rm -rf "$tmp"' EXIT
    git clone --quiet --mirror "$URL" "$tmp/copy.git"
    git -C "$tmp/copy.git" fsck --full --no-progress
    echo "backup: fresh clone passed git fsck ($(git -C "$tmp/copy.git" for-each-ref | wc -l) refs, $(git -C "$tmp/copy.git" rev-list --all --count) commits)"
fi
