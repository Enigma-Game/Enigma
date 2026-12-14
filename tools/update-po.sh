#!/bin/sh
# Update data/locale/enigma.pot and merge changes into all data/locale/*.po files.
# Replaces the legacy Autotools "make -C data/locale update-po" target.
set -eu

TOP_DIR="$(cd "$(dirname "$0")/.." && pwd)"
LOCALE_DIR="$TOP_DIR/data/locale"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

XGETTEXT="${XGETTEXT:-xgettext}"
MSGMERGE="${MSGMERGE:-msgmerge}"
XSLTPROC="${XSLTPROC:-xsltproc}"
LUA="${LUA:-lua}"

find "$TOP_DIR/data/levels" -name '.svn' -prune -o -name 'enigma_cross' -prune -o -name '*.xml' -type f ! -name 'index.xml' \
    -exec "$XSLTPROC" --path "$TOP_DIR/data/schemas" --encoding UTF-8 "$TOP_DIR/tools/i18n_level.xsl" '{}' \; \
    >> "$TMP_DIR/level_i18n.tmp"
find "$TOP_DIR/data/levels" -name '.svn' -prune -o -type f -name 'index.xml' \
    -exec "$XSLTPROC" --path "$TOP_DIR/data/schemas" --encoding UTF-8 "$TOP_DIR/tools/i18n_index.xsl" '{}' \; \
    >> "$TMP_DIR/level_i18n.tmp"

"$LUA" "$TOP_DIR/tools/sub_quote_gettext.lua" "$TMP_DIR/level_i18n.tmp" > "$TMP_DIR/level_i18n.cc"

# shellcheck disable=SC2046
"$XGETTEXT" --default-domain=enigma \
    --directory="$TOP_DIR" \
    --directory="$TMP_DIR" \
    --add-comments=TRANSLATORS: \
    --keyword=_ --keyword=N_ \
    $(cat "$LOCALE_DIR/POTFILES.in") \
    level_i18n.cc \
    --copyright-holder='Free Software Foundation, Inc.' \
    --from-code='utf-8' \
    --msgid-bugs-address='enigma-devel@nongnu.org' \
    -o "$TMP_DIR/enigma.po"

if [ -f "$TMP_DIR/enigma.po" ]; then
    mv "$TMP_DIR/enigma.po" "$LOCALE_DIR/enigma.pot"
fi

for po in "$LOCALE_DIR"/*.po; do
    lang="$(basename "$po" .po)"
    echo "Updating $lang.po..."
    "$MSGMERGE" --update "$po" "$LOCALE_DIR/enigma.pot"
    (cd "$TMP_DIR" && "$LUA" "$TOP_DIR/tools/merge_level_i18n.lua" "$lang")
done
