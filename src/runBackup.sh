#!/bin/sh
set -eu

NICKEL_HS_DIR="/mnt/onboard/.adds/nickel-hs"
BACKUP_DIR="$NICKEL_HS_DIR/backup"
LOG_DIR="$NICKEL_HS_DIR/logs"
LOG_FILE="$LOG_DIR/hs-kobo-backup.log"
FBINK_UTIL="$NICKEL_HS_DIR/bin/fbink-util"
FBINK_LIBRARY="$NICKEL_HS_DIR/lib/libfbink.so.0"
FBINK_NOTIFY="$NICKEL_HS_DIR/bin/fbink-notify"
SNAPSHOT="/tmp/hs-kobo-backup-screen.bin"

mkdir -p "$LOG_DIR"
exec >"$LOG_FILE" 2>&1
echo "=== HS Kobo Backup started: $(date) ==="

restoreScreen() {
    if [ "$snapshot_taken" = "1" ] && [ "$screen_restored" = "0" ]; then
        if [ -x "$FBINK_UTIL" ]; then
            if "$FBINK_UTIL" "$FBINK_LIBRARY" restore "$SNAPSHOT"; then
                screen_restored=1
            else
                echo "Failed to restore the pre-backup screen." >&2
            fi
        fi
    fi
}

export HS_KOBO_BACKUP_SILENT=1

snapshot_taken=0
screen_restored=0
cleanupOnExit() {
    restoreScreen
    rm -f "$SNAPSHOT"
}
trap cleanupOnExit EXIT HUP INT TERM

if [ -x "$FBINK_UTIL" ] &&
   "$FBINK_UTIL" "$FBINK_LIBRARY" snapshot "$SNAPSHOT"; then
    snapshot_taken=1
    if [ -x "$FBINK_NOTIFY" ]; then
        "$FBINK_NOTIFY" "$FBINK_LIBRARY" "Syncing..." || true
    fi
else
    echo "Could not snapshot the screen; continuing without a notification." >&2
fi

set +e
"$BACKUP_DIR/sync.sh" all
backup_status=$?
set -e

if [ "$backup_status" -eq 0 ]; then
    echo "=== HS Kobo Backup completed: $(date) ==="
else
    echo "HS Kobo Backup failed. Check logs." >&2
    if [ "$snapshot_taken" = "1" ] &&
       [ -x "$FBINK_NOTIFY" ]; then
        "$FBINK_NOTIFY" "$FBINK_LIBRARY" "Sync failed. Check log." || true
        sleep 3
    fi
fi

restoreScreen
rm -f "$SNAPSHOT"

exit "$backup_status"
