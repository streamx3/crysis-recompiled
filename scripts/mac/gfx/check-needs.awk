# check-needs.awk: compares one vkcaps output with dxvk-needs.txt and prints one verdict line per requirement.
#
#   awk -v dev=0 -f check-needs.awk dxvk-needs.txt vkcaps-output.txt
#
# dev: which device of the vkcaps output (DEV0, DEV1, ...). Written for POSIX awk (macOS awk, mawk, gawk).
# Part of the Mac graphics probe (scripts/mac/gfx). Tested with mawk and gawk on Linux; macOS awk untested.
#
# Output, one line each:
#   REQ PASS|FAIL <key> value=<what vkcaps printed> at=<DXVK file:line> use=<tag>
#   OPT yes|no   <key> ...
# then KEY=VALUE summary lines: DXVK_DEVICE_ACCEPTED (would unpatched DXVK 3.1.1 take this device), REQ_TOTAL,
# REQ_FAIL, REQ_FAILED, REQ_FAILED_USED_BY_D3D9 (use game, clip, core or common: a patch cannot simply drop them),
# REQ_FAILED_NOT_USED_BY_D3D9_OR_THIS_GAME (use wire, swvp or notd3d9: a DXVK patch can make them optional, as
# dxvk-patches/0007 does for fillModeNonSolid), OPT_PRESENT, OPT_ABSENT.
BEGIN {
    if (dev == "") dev = 0
    P = "DEV" dev "."
}
FNR == NR {
    if ($0 ~ /^#/ || NF < 3) next
    nreq++
    K[nreq] = $1; KEY[nreq] = $2; AT[nreq] = $3; USE[nreq] = (NF >= 4 ? $4 : "-")
    next
}
{
    i = index($0, "=")
    if (i > 0) C[substr($0, 1, i - 1)] = substr($0, i + 1)
}
function verstr_ok(have, want,    a, b, na, nb) {
    na = split(have, a, ".")
    nb = split(want, b, ".")
    if (na < 2 || nb < 2) return 0
    if (a[1] + 0 != b[1] + 0) return (a[1] + 0 > b[1] + 0)
    return (a[2] + 0 >= b[2] + 0)
}
function has_ext(name) { return ((P "EXT." name) in C) }
function check(j,    key, v, rest, grp, mem, d, lim, want, ok, val, n) {
    key = KEY[j]
    ok = 0; val = "absent"
    if (key ~ /^api:/) {
        want = substr(key, 5)
        if ((P "apiVersion") in C) { val = C[P "apiVersion"]; ok = verstr_ok(val, want) }
    } else if (key == "queue:graphics") {
        if ((P "QUEUE.graphics_family") in C) { val = C[P "QUEUE.graphics_family"]; ok = (val != "none") }
    } else if (key ~ /^limit:/) {
        rest = substr(key, 7)
        d = index(rest, ">=")
        lim = substr(rest, 1, d - 1); want = substr(rest, d + 2) + 0
        if ((P "PROP." lim) in C) { val = C[P "PROP." lim]; ok = (val + 0 >= want) }
    } else if (key ~ /^ext:/) {
        v = substr(key, 5)
        if (has_ext(v)) { val = "listed(spec " C[P "EXT." v] ")"; ok = 1 } else val = "not listed"
    } else if (key ~ /^feat:/) {
        rest = substr(key, 6)
        d = 0
        for (n = length(rest); n > 0; n--) if (substr(rest, n, 1) == ".") { d = n; break }
        grp = substr(rest, 1, d - 1); mem = substr(rest, d + 1)
        if ((P "FEAT." grp "." mem) in C) { val = C[P "FEAT." grp "." mem]; ok = (val == "1") }
        else if (grp ~ /^VK_/ && !has_ext(grp)) val = "extension not listed"
        else val = "not reported"
    } else {
        val = "unknown key"
    }
    VAL[j] = val
    return ok
}
END {
    if (!((P "apiVersion") in C)) {
        print "NO_DEVICE=" P " is not in the vkcaps output (no device, or the run failed)"
        print "DXVK_DEVICE_ACCEPTED=unknown"
        exit 0
    }
    print "DEVICE=" C[P "name"] " (Vulkan " C[P "apiVersion"] ")"
    total = 0; fail = 0; failed = ""; relevant = ""; irrelevant = ""; optyes = 0; optno = 0
    for (j = 1; j <= nreq; j++) {
        ok = check(j)
        if (K[j] == "opt") {
            if (ok) optyes++; else optno++
            printf "OPT %-3s %s value=%s at=%s\n", (ok ? "yes" : "no"), KEY[j], VAL[j], AT[j]
            continue
        }
        total++
        printf "REQ %-4s %s value=%s at=%s use=%s\n", (ok ? "PASS" : "FAIL"), KEY[j], VAL[j], AT[j], USE[j]
        if (!ok) {
            fail++
            failed = failed (failed == "" ? "" : ",") KEY[j]
            if (USE[j] == "wire" || USE[j] == "swvp" || USE[j] == "notd3d9") irrelevant = irrelevant (irrelevant == "" ? "" : ",") KEY[j] "(" USE[j] ")"
            else relevant = relevant (relevant == "" ? "" : ",") KEY[j] "(" USE[j] ")"
        }
    }
    print "DXVK_DEVICE_ACCEPTED=" (fail == 0 ? "yes" : "no")
    print "REQ_TOTAL=" total
    print "REQ_FAIL=" fail
    print "REQ_FAILED=" (failed == "" ? "none" : failed)
    print "REQ_FAILED_USED_BY_D3D9=" (relevant == "" ? "none" : relevant)
    print "REQ_FAILED_NOT_USED_BY_D3D9_OR_THIS_GAME=" (irrelevant == "" ? "none" : irrelevant)
    print "OPT_PRESENT=" optyes
    print "OPT_ABSENT=" optno
    if ((P "DXVKSET.create") in C) print "DXVKSET_CREATE=" C[P "DXVKSET.create"]
    if ((P "TRI.result") in C) print "TRIANGLE=" C[P "TRI.result"]
    if ((P "TRI.pipeline_ms") in C) print "PIPELINE_MS=" C[P "TRI.pipeline_ms"]
}
