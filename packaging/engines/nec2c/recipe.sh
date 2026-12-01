# Compiles nec2c with a plain compiler run. Sourced by build.sh, which sets source, out, cc,
# machine, mingw, suffix and recipe (this folder); sets build, how it was built.
# No -ffast-math or -march: the bundled build must compute what any plain build computes.
flags=(-O2 -w)
if [ "$mingw" = 1 ]; then
    # The C99 printf, so numbers print as on Linux (two-digit exponents), and the compat
    # headers for the POSIX calls MinGW lacks.
    flags+=(-static -D__USE_MINGW_ANSI_STDIO=1 -I"$recipe/compat")
fi
sources=()
for name in calculations geometry input matrix network shared fields ground main misc radiation somnec; do
    sources+=("$source/$name.c")
done
"$cc" "${flags[@]}" "-DPACKAGE_STRING=\"nec2c $version (${commit:0:7})\"" "${sources[@]}" \
    -o "$out/nec2c$suffix" -lm
build="$cc ${flags[*]//$recipe/packaging/engines/nec2c}"
