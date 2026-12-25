#!/usr/bin/env bash
# Switches Input Monitoring on or off for the app, as System Settings would.
# Only for a throwaway machine such as a GitHub runner: it writes to the system's permission database.
# Usage: input-monitoring.sh on|off
set -euo pipefail
[ "${GITHUB_ACTIONS:-}" = true ] || { echo "only on a GitHub runner" >&2; exit 1; }
[ "$1" = on ] && value=2 || value=0
sudo sqlite3 "/Library/Application Support/com.apple.TCC/TCC.db" \
    "INSERT OR REPLACE INTO access (service, client, client_type, auth_value, auth_reason, auth_version, indirect_object_identifier, flags)
     VALUES ('kTCCServiceListenEvent', 'com.enfpdev.nekodesk', 0, $value, 4, 1, 'UNUSED', 0);"
