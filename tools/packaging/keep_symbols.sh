#!/usr/bin/env bash
# keep_symbols.sh: locks the symbols archives package.sh made, so a release run can keep them without giving them away.
# A crash report from a released program becomes names and lines only with the symbols of exactly that build.
#
#   tools/packaging/keep_symbols.sh DIST OUT          moves DIST/*-symbols.* into OUT, encrypted
#   tools/packaging/keep_symbols.sh --open FILE.enc PRIVATE_KEY.pem   writes FILE next to it again
#
# Each archive gets its own random key (AES-256); that key is locked with symbols_public.pem, and only the matching
# private key, which is not in the repository, opens it. See docs/RELEASES.md "Symbols".
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)

if [ "${1:-}" = --open ]; then
	file=$2
	key=$3
	openssl pkeyutl -decrypt -inkey "$key" -pkeyopt rsa_padding_mode:oaep -in "$file.key" |
		openssl enc -d -aes-256-cbc -pbkdf2 -pass stdin -in "$file" -out "${file%.enc}"
	echo "opened ${file%.enc}"
	exit 0
fi

dist=$1
out=$2
mkdir -p "$out"
found=0
for f in "$dist"/*-symbols.*; do
	[ -e "$f" ] || continue
	case "$f" in *.sha256) rm -f "$f" && continue ;; esac
	name=$(basename "$f")
	pass=$(openssl rand -hex 32)
	printf '%s\n' "$pass" | openssl enc -aes-256-cbc -pbkdf2 -pass stdin -in "$f" -out "$out/$name.enc"
	printf '%s\n' "$pass" | openssl pkeyutl -encrypt -pubin -inkey "$here/symbols_public.pem" -pkeyopt rsa_padding_mode:oaep -out "$out/$name.enc.key"
	rm -f "$f"
	found=1
done
[ "$found" = 1 ] || { echo "keep_symbols.sh: no symbols archive in $dist" >&2 && exit 1; }
ls -l "$out"
