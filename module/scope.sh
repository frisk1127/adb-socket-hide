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
