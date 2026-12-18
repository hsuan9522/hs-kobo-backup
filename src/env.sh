FOLDER="/mnt/onboard/.adds/nickel-hs"
KOBO_DB="/mnt/onboard/.kobo/KoboReader.sqlite"
MY_DB="${FOLDER}/HsKobo.sqlite"
SQLITE="${FOLDER}/sqlite3"

export LD_LIBRARY_PATH="${FOLDER}/lib:${LD_LIBRARY_PATH:-}"
FBINK_NOTIFY="${FOLDER}/bin/fbink-notify"
FBINK_LIBRARY="${FOLDER}/lib/libfbink.so.0"

showStatus() {
    if [ "${HS_KOBO_BACKUP_SILENT:-0}" != "1" ] && [ -x "$FBINK_NOTIFY" ]; then
        "$FBINK_NOTIFY" "$FBINK_LIBRARY" "$1" 2>/dev/null || true
    fi
}

ensureDatabase() {
    if [ ! -f "$MY_DB" ]; then
        cp "$FOLDER/HsKobo.sqlite.template" "$MY_DB"
    fi
}
