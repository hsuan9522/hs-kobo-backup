#!/bin/sh
set -eu

NICKEL_HS_DIR="/mnt/onboard/.adds/nickel-hs"
BACKUP_DIR="$NICKEL_HS_DIR/backup"
LOG_DIR="$NICKEL_HS_DIR/logs"
LOG_FILE="$LOG_DIR/hs-kobo-backup.log"

mkdir -p "$LOG_DIR"
exec >"$LOG_FILE" 2>&1
echo "=== HS Kobo Backup started: $(date) ==="

FBINK_NOTIFY="$NICKEL_HS_DIR/bin/fbink-notify"
FBINK_LIBRARY="$NICKEL_HS_DIR/lib/libfbink.so.0"

notifyUser() {
    if [ -x "$FBINK_NOTIFY" ]; then
        "$FBINK_NOTIFY" "$FBINK_LIBRARY" "$1" 2>/dev/null || true
    fi
}

showFailure() {
    status=$?
    if [ "$status" -ne 0 ]; then
        notifyUser "HS Kobo Backup failed. Check logs."
    fi
}
trap showFailure EXIT

"$BACKUP_DIR/sync.sh" all

echo "=== HS Kobo Backup completed: $(date) ==="
notifyUser "HS Kobo Backup completed."
