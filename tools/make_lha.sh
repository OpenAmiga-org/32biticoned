#!/bin/bash
# Puts the AmigaOS 4 release together and packs it: dist/32biticoned.lha
#
#   (build src/iconed first, see README.md "Building")
#   tools/make_lha.sh            pack dist/32biticoned.lha
#   tools/make_lha.sh --release  also copy it and its readme to $RELEASES
#                                (the readme goes beside the archive, not in it)
#
# Layout of the archive:
#   32biticoned.info              drawer icon
#   32biticoned/
#     iconed(.info)               the program (stripped)
#     Images/                     toolbar images for systems without AISS,
#                                 and the start window picture (splash)
#     GettingStarted.guide(.info) the manual
#     beta2-changes.readme(.info) what is new since 2.0 beta 1
#     LICENSE(.info)              MIT licence
#
# Needs: lha (LHa for UNIX), ppc-amigaos-strip (STRIP=...), iconv, python3.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
LHA="${LHA:-$HOME/linux_archivers/lha/lha}"
STRIP="${STRIP:-ppc-amigaos-strip}"
RELEASES="${RELEASES:-/media/sf_claude_folder/releases}"
STAGE="$ROOT/build/stage"
OUT="$ROOT/dist/32biticoned.lha"
BIN="$ROOT/src/iconed"
I="$ROOT/package/icons"

# version and date from the $VER tag in src/main.cpp: "iconed 1.6 (15.12.2026)"
vs=$(sed -n 's/.*\$VER: iconed \([0-9]*\.[0-9]* ([0-9.]*)\).*/\1/p' "$ROOT/src/main.cpp")
ver=${vs%% *}
date=$(echo "$vs" | sed 's/.*(\(.*\))/\1/')
if [ -z "$ver" ] || [ -z "$date" ]; then
	echo "no \$VER tag found in src/main.cpp" >&2
	exit 1
fi
if ! strings "$BIN" | grep -F "\$VER: iconed $vs" >/dev/null; then
	echo "src/iconed is not iconed $vs; build it first" >&2
	exit 1
fi
# the readme's newest History entry must be this version
top=$(sed -n 's/^### \([0-9.]*\) (\([0-9.]*\))$/\1 (\2)/p' "$ROOT/package/32biticoned.readme" | head -1)
if [ "$top" != "$ver ($date)" ]; then
	echo "package/32biticoned.readme: newest History entry is '$top', expected '$ver ($date)'" >&2
	exit 1
fi
for f in 32biticoned iconed GettingStarted.guide beta2-changes.readme LICENSE; do
	if [ ! -f "$I/$f.info" ]; then
		echo "package/icons/$f.info is missing (made with tools/make_icons.py and mkicon in an AmigaOS 4 guest)" >&2
		exit 1
	fi
done

rm -rf "$STAGE"
D="$STAGE/32biticoned"
mkdir -p "$D/Images" "$ROOT/dist"
cp "$BIN" "$D/iconed"
"$STRIP" "$D/iconed"
cp "$ROOT"/package/32biticoned/Images/* "$D/Images/"
cp "$ROOT/package/32biticoned/GettingStarted.guide" "$D/"
# what is new since beta 1, ISO-8859-1 as the readme
iconv -f UTF-8 -t ISO-8859-1 "$ROOT/package/32biticoned/beta2-changes.readme" > "$D/beta2-changes.readme"
# the licence names people with non-ASCII letters: ISO-8859-1 too
iconv -f UTF-8 -t ISO-8859-1 "$ROOT/LICENSE" > "$D/LICENSE"
# Amiga readmes are ISO-8859-1
sed -e "s/@VERSION@/$ver/g" -e "s/@DATE@/$date/g" "$ROOT/package/32biticoned.readme" \
	| iconv -f UTF-8 -t ISO-8859-1 > "$STAGE/32biticoned.readme"
# icons saved by icon.library itself (tools/make_icons.py)
cp "$I/32biticoned.info" "$STAGE/"
cp "$I/iconed.info" "$I/GettingStarted.guide.info" "$I/beta2-changes.readme.info" "$I/LICENSE.info" "$D/"

rm -f "$OUT"
(cd "$STAGE" && "$LHA" aq2o5 "$OUT" 32biticoned.info 32biticoned)
"$LHA" l "$OUT"
echo "iconed $ver ($date) -> $OUT"

# the GitHub page's changelog, from the readme
python3 -I "$ROOT/tools/update_readme.py"

if [ "${1:-}" = "--release" ]; then
	# the releases folder keeps only the newest version
	rm -f "${RELEASES:?}"/32biticoned*.lha "${RELEASES:?}"/32biticoned*.readme
	cp "$OUT" "$RELEASES/32biticoned.lha"
	cp "$STAGE/32biticoned.readme" "$RELEASES/32biticoned.readme"
	echo "copied to $RELEASES"
fi
