#!/usr/bin/env bash
#
# mayhem/build.sh — build this repo's fuzz harness(es). EDIT per repo.
#
# Runs inside the commit image (mayhem/Dockerfile) as `mayhem` in /mayhem. The base image
# (ghcr.io/savantenvs/base) already exports the build contract — use these, don't redefine:
#   CC, CXX             stock clang / clang++
#   LIB_FUZZING_ENGINE  -fsanitize=fuzzer   (link into each harness that has a LLVMFuzzer entry)
#   SANITIZER_FLAGS     -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
#                       (ASan + UBSan, both set to HALT — so Mayhem catches memory AND UB defects)
#   DEBUG_FLAGS         -g -gdwarf-3   (DWARF debug info — always on for fuzz/standalone builds,
#                       independent of the sanitizer off-switch; DWARF version must be < 4)
#   RUST_DEBUG_FLAGS    -C debuginfo=2 -C force-frame-pointers=yes -C llvm-args=-gdwarf-3
#                       (thread through RUSTFLAGS on every cargo-fuzz build)
#   GO_DEBUG_FLAGS      -gcflags=all=-N -l
#                       (thread through go build / go-fuzz-build so the linked ELF keeps symbols)
#   SRC                 /mayhem (the repo source)
#
# Contract: build EVERYTHING here — one runnable binary per fuzz harness, AND the project's test
# suite (so mayhem/test.sh only has to RUN it, never compile). Keep it ADDITIVE (build upstream as
# upstream documents; don't edit upstream files). IMPORTANT: build the PROJECT ITSELF with
# $SANITIZER_FLAGS and $DEBUG_FLAGS (not just the harness) so the fuzzed code is instrumented
# AND carries DWARF < 4 symbols — otherwise ASan/UBSan only see the harness, not the library
# you're trying to find bugs in, and backtraces won't resolve project source lines. Build the TEST
# suite with the project's NORMAL flags (a clean, independent build) so test.sh stays an honest
# functional oracle and won't false-fail on benign UB. Leave the test binary/runner where test.sh
# expects it.
set -euo pipefail

# clang rejects SOURCE_DATE_EPOCH='' (empty) — it must be unset or a valid integer.
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

# Build knobs come from the ENVIRONMENT (overridable), with sane defaults — no if-statements,
# just parameter-expansion fallbacks. Default sanitizers are the base's ASan+UBSan (halting); override
# per build via the Dockerfile's `--build-arg SANITIZER_FLAGS="..."`.
# NB: SANITIZER_FLAGS uses `=` (no colon) on purpose — `=` only fills when the var is UNSET, so an
# explicit EMPTY value (`--build-arg SANITIZER_FLAGS=`) is honored and builds with NO sanitizers
# (useful when you want the program's natural crash / full backtrace, not an ASan report). The other
# knobs use `:=` (default on empty too). MAYHEM_JOBS sets build parallelism (falls back to nproc).
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
# DEBUG_FLAGS carries DWARF debug info INDEPENDENTLY of the sanitizer off-switch (so an empty
# SANITIZER_FLAGS still yields DWARF symbols). DWARF MUST be < 4 (Mayhem triage can't read >=4); clang-19's
# plain `-g` emits DWARF-5, so `-gdwarf-3` is explicit. Apply $DEBUG_FLAGS to the fuzz/harness/standalone
# builds (NOT the test/oracle build). Rust/Go carry the same intent via their language flags below.
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${RUST_DEBUG_FLAGS:=-C debuginfo=2 -C force-frame-pointers=yes -C llvm-args=-gdwarf-3}"
: "${GO_DEBUG_FLAGS:=-gcflags=all=-N -l}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
# COVERAGE_FLAGS: empty by default → no effect on the normal oracle build. Set it via the Dockerfile's
# `--build-arg COVERAGE_FLAGS="-fprofile-instr-generate -fcoverage-mapping"` to instrument the TEST
# build for source-coverage measurement (how much of the project the test suite actually exercises —
# a quality signal for the oracle; complements the anti-reward-hack sabotage check). APPEND it to the
# test build's compile+link flags in step 3 (NOT the fuzz build); after `test.sh` runs, merge with
# `llvm-profdata` and report with `llvm-cov`. Empty value is honored (`=`, not `:=`).
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS RUST_DEBUG_FLAGS GO_DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"

# hyprutils v0.14.5, pinned and prebuilt by mayhem/Dockerfile (SPEC 6.2 item 19)
HU=/opt/toolchains/deps/hyprutils-0.14.5
CXXSTD=-std=c++26
INC=(-I"$HU/include" -I"$SRC/src" -I"$SRC/hyprland-file-picker" -I"$SRC/hyprland-share-picker" -I"$SRC/src/shared")
OUT="$SRC/build-mayhem"          # gitignored by upstream's build-*/ rule
mkdir -p "$OUT/fuzz" "$OUT/test"

# The GUI-free parser units (upstream builds them as FILE_PICKER_DATA_SOURCES, the share-picker's
# PickerData and the daemon's FileChooserData; they need no Wayland/D-Bus/hyprtoolkit).
FILE_PICKER=(Glob MimeDatabase PickerOptions Places QuickSearch Directory)

# 1) Project sources, instrumented (ASan+UBSan halting + SanCov), DWARF 3.
FUZZ_CXXFLAGS="$CXXSTD $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link -O1"
cxx_fuzz() { $CXX $FUZZ_CXXFLAGS "${INC[@]}" -c "$1" -o "$2"; }
for f in "${FILE_PICKER[@]}"; do cxx_fuzz "hyprland-file-picker/$f.cpp" "$OUT/fuzz/fp_$f.o"; done
cxx_fuzz hyprland-share-picker/PickerData.cpp "$OUT/fuzz/sp_PickerData.o"
cxx_fuzz src/shared/FileChooserData.cpp       "$OUT/fuzz/FileChooserData.o"
cxx_fuzz src/shared/RestoreTokenStore.cpp     "$OUT/fuzz/RestoreTokenStore.o"
cxx_fuzz src/helpers/UUID.cpp                 "$OUT/fuzz/UUID.o"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o "$OUT/fuzz/lsan_off.o"
$CC  $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/fuzz/standalone_main.o"

FP_OBJS=(); for f in "${FILE_PICKER[@]}"; do FP_OBJS+=("$OUT/fuzz/fp_$f.o"); done
SP_OBJS=("$OUT/fuzz/sp_PickerData.o")
FC_OBJS=("$OUT/fuzz/FileChooserData.o")
TS_OBJS=("$OUT/fuzz/RestoreTokenStore.o" "$OUT/fuzz/UUID.o" "$HU/lib/libhyprutils-subset.a" -luuid)

# 2) Harnesses: libFuzzer binary + standalone reproducer each. share-picker and file-picker objects
#    are never linked together (both define escapeMarkup).
link_target() {
    local name="$1"; shift
    $CXX $FUZZ_CXXFLAGS "${INC[@]}" -c "mayhem/harnesses/$name.cpp" -o "$OUT/fuzz/h_$name.o"
    $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OUT/fuzz/h_$name.o" "$@" "$OUT/fuzz/lsan_off.o" -o "$SRC/$name"
    $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$OUT/fuzz/standalone_main.o" "$OUT/fuzz/h_$name.o" "$@" "$OUT/fuzz/lsan_off.o" -o "$SRC/$name-standalone"
}
link_target share_picker_lists  "${SP_OBJS[@]}"
link_target share_picker_region "${SP_OBJS[@]}"
link_target file_chooser_output "${FC_OBJS[@]}"
link_target picker_options      "${FP_OBJS[@]}"
link_target mime_database       "${FP_OBJS[@]}"
link_target glob_match          "${FP_OBJS[@]}"
link_target user_dirs           "${FP_OBJS[@]}"
link_target directory_sort      "${FP_OBJS[@]}"
link_target restore_token_store "${TS_OBJS[@]}"

# 3) Upstream's own test suites with NORMAL flags (as their CMakeLists build them): the three
#    standalone data tests and the GoogleTest RestoreTokenStore suite. test.sh only runs them.
TEST_CXXFLAGS="$CXXSTD -O2 $COVERAGE_FLAGS"
FP_SRCS=(); for f in "${FILE_PICKER[@]}"; do FP_SRCS+=("hyprland-file-picker/$f.cpp"); done
$CXX $TEST_CXXFLAGS "${INC[@]}" hyprland-file-picker/FilePickerDataTest.cpp "${FP_SRCS[@]}" -o "$OUT/test/hyprland-file-picker-data-test"
$CXX $TEST_CXXFLAGS "${INC[@]}" hyprland-share-picker/PickerDataTest.cpp hyprland-share-picker/PickerData.cpp -o "$OUT/test/hyprland-share-picker-data-test"
$CXX $TEST_CXXFLAGS "${INC[@]}" tests/FileChooserDataTest.cpp src/shared/FileChooserData.cpp -o "$OUT/test/xdph-file-chooser-data-test"
$CXX $TEST_CXXFLAGS "${INC[@]}" tests/shared/RestoreTokenStore.cpp src/shared/RestoreTokenStore.cpp src/helpers/UUID.cpp \
    "$HU/lib/libhyprutils-subset.a" -lgtest_main -lgtest -luuid -pthread -o "$OUT/test/xdph_tests"

echo "build.sh: done"
