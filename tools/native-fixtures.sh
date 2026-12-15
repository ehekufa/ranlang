#!/usr/bin/env bash
# Shared native conformance expectations. Callers provide native_fixture(name, stdout).
run_native_fixtures() {
    native_fixture backend_arrays $'21\n2\n7'
    native_fixture backend_conformance $'3\nmiddle\n1\ntrue\n7'
    native_fixture backend_f64 $'3.75\ntrue'
    native_fixture backend_functions $'5\n3\n5\n5'
    native_fixture backend_language_features $'55\ntrue\nfalse\n7\n42\nvertical\n42\n42\n21'
    native_fixture backend_math_time $'3\n2.5\n0\n0\n1\ntrue\ntrue\ntrue'
    native_fixture backend_struct $'3.75\n-2\nhome\ntrue\n1'
    native_fixture android_aot $'Singularity Android AOT\nstep/undo/redo demo\n41\n42\nПривет, Android!'
    native_fixture array_arguments $'12\n34\n13\n34'
    native_fixture bootstrap_eval_order $'33\n-1\n12\n6\n7\n89'
    native_fixture bootstrap_match $'12\non\ntrue'
    native_fixture bootstrap_null_coalesce $'guest\ndirect\nnamed\nfield fallback\n8\nfunction fallback\n8\n3\n6\nready\nalready set\nfallback called\ndefault\ntrue\ntrue\ntrue\n12\n7\n3\n4\n12\n30\n42\n10\n77\n30\n20\n7\ntrue\nfalse\n7\ntrue\nfalse\n0\ntrue\n12\n-1\n5\n42\ntrue\nfalse\n3.25\n1.5\ntrue\nfalse\ntrue\nfalse\n9\ntrue\n2.75\n-2\ntrue\ntrue\n77\n91\ntrue\nfalse\ntrue\ntrue\ntrue\n42\n7\n9\nfalse\nRan\nR\ncompiler\nno person\nmissing profile\n-3\n42'
    native_fixture bootstrap_text true
    native_fixture countdown $'5\n4\n3\n2\n1\nСтарт!'
    native_fixture control_flow 19
    native_fixture conditions $'2\n3\nready\n5\nlazy\nmatch'
    native_fixture float_math $'3\n0\n1\n0.7853981633974483\ntrue\ntrue\ntrue'
    native_fixture hello $'Привет, Ran!\n42'
    native_fixture owned_buffer $'0\n3\n-21\n3\n42\n65\n7\n42\n1\n2'
    native_fixture manual_memory $'43\n7\n3'
    native_fixture singularity_f64 $'-2\ntrue\nfalse\ntrue\nfalse'
}

expected_fixture_file() {
    cat <<'C'
#include <stdio.h>

int main(void) {
    puts("Hello from Ran");
    return 0;
}
C
}
