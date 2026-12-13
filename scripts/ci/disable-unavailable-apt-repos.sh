#!/usr/bin/env bash
set -euo pipefail

# GitHub-hosted Ubuntu images can list packages.microsoft.com. That endpoint
# intermittently returns 403 and makes every apt-get update fail before the
# Ubuntu repositories are considered. NaxUI CI only needs Ubuntu packages.
apt_root="${NAXUI_APT_ROOT:-/etc/apt}"
for file in "$apt_root/sources.list" "$apt_root"/sources.list.d/*.list "$apt_root"/sources.list.d/*.sources; do
    [[ -e "$file" ]] || continue
    if ! grep -Fq 'packages.microsoft.com' "$file"; then
        continue
    fi
    case "$file" in
        *.sources)
            tmp="${file}.naxui.tmp"
            awk 'BEGIN { RS = ""; ORS = "\n\n" } $0 !~ /packages\.microsoft\.com/ { print }' \
                "$file" >"$tmp"
            mv "$tmp" "$file"
            ;;
        *)
            sed -i '/packages.microsoft.com/d' "$file"
            ;;
    esac
done
