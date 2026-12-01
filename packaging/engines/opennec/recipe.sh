# Builds onec with upstream's Makefile, in a copy of the source so the checkout stays clean
# for the source archive. Sourced by build.sh, which sets source, out, cc, machine, mingw and
# suffix; sets build, how it was built.
#   BACKEND=original  the built-in matrix code; the Makefile's default (auto) would link
#                     OpenBLAS, MKL or reference BLAS whenever one is installed
#   OPENMP=0          no OpenMP (also the Makefile's default), so no libgomp to ship
#   RELEASE=1         -O2 without debug symbols, stripped
# On Windows (MinGW-w64): STATIC_LINK=1, so onec.exe carries the C, GCC and winpthreads
# runtimes (onec uses pthreads for --jobs) and imports only Windows DLLs; and the C99 printf,
# so numbers print as on Linux (two-digit exponents). The Makefile takes no extra compiler
# options on its command line without dropping its own, so those ride on CC.
#
# Also on Windows: MinGW-w64 13's winnt.h, which <windows.h> always reads, has a bit-field
# named CR (IMAGE_ARM64_RUNTIME_FUNCTION_ENTRY), and OpenNEC's internals.h defines CR as a
# macro before src/main.c, the only file that includes <windows.h>, includes it. So main.c is
# compiled first with <windef.h> (which reads winnt.h) read ahead of OpenNEC's headers, with
# NOMINMAX, as OpenNEC declares a min function. Only that much: the rest of <windows.h>
# (winbase.h) defines names OpenNEC uses itself, such as FILE_TYPE_UNKNOWN, and is still read
# where main.c includes it, after OpenNEC's headers. The source itself is built unchanged.
compiler=$cc
options=(BACKEND=original OPENMP=0 RELEASE=1)
first=()
if [ "$mingw" = 1 ]; then
    compiler="$cc -D__USE_MINGW_ANSI_STDIO=1"
    options+=(STATIC_LINK=1)
    first=("CC=$compiler -DNOMINMAX -include windef.h" src/main.o)
fi
work=$(mktemp -d)
cp -R "$source/." "$work"
rm -rf "$work/.git"
run_make() {
    make --no-print-directory -C "$work" "${options[@]}" "$@" >> "$work/make.log" 2>&1 \
        || { cat "$work/make.log" >&2; exit 1; }
}
if [ "${#first[@]}" -gt 0 ]; then run_make "${first[@]}"; fi
run_make -j"$(nproc 2> /dev/null || echo 2)" "CC=$compiler" onec
grep -E '^(Using|Building|OpenMP)' "$work/make.log" || true
cp "$work/onec$suffix" "$out/onec$suffix"
rm -rf "$work"
build="make ${options[*]} CC=\"$compiler\""
if [ "${#first[@]}" -gt 0 ]; then build="make ${options[*]} \"${first[0]}\" src/main.o, then $build"; fi
