#!/system/bin/sh
# Parse data only; never source or evaluate the user's file.
read_uid_file() {
    [ -r "$1" ] || { echo "UID file missing: $1" >&2; return 2; }
    /system/bin/awk -v allow_empty="${2:-0}" '
    function invalid() { bad = 1; exit 2 }
    {
        sub(/#.*/, "")
        gsub(/^[ \t\r]+|[ \t\r]+$/, "")
        if ($0 == "") next
        if ($0 !~ /^[0-9]+$/) invalid()
        uid = $0 + 0
        if (uid > 4294967294 || uid % 100000 < 10000) invalid()
        key = sprintf("%.0f", uid)
        if (!seen[key]++) {
            if (++unique > 32) invalid()
            output = output (output == "" ? "" : ",") key
        }
    }
    END {
        if (bad || (!unique && !allow_empty)) exit 2
        print output
    }' "$1"
}

resolve_pkg_names() {
    uids="${1:-}"
    pkg_list="${2:-/data/system/packages.list}"
    [ -n "$uids" ] && [ -r "$pkg_list" ] || return 0
    /system/bin/awk -v uids="$uids" '
    BEGIN {
        n = split(uids, items, ",")
        for (i = 1; i <= n; i++) {
            if (items[i] ~ /^[0-9]+$/) {
                u = items[i] + 0
                want[sprintf("%.0f", u)] = 1
                want[sprintf("%.0f", u % 100000)] = 1
            }
        }
    }
    NF >= 2 {
        pkg = $1
        raw_uid = $2
        if (raw_uid !~ /^[0-9]+$/) next
        key = sprintf("%.0f", raw_uid + 0)
        if (!(key in want)) next
        if (length(pkg) >= 128 || pkg !~ /^[A-Za-z0-9_]+(\.[A-Za-z0-9_]+)+$/) next
        if (seen[pkg]++) next
        next_len = length(output) + (output == "" ? 0 : 1) + length(pkg)
        if (count >= 64 || next_len > 2048) next
        output = output (output == "" ? "" : ",") pkg
        count++
    }
    END {
        if (output != "") print output
    }' "$pkg_list"
}
