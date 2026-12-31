#!/usr/bin/env bash
# The archives `make dist VERSION=$1` left in out/. GLIBC_MAX=2.31: the newest glibc the library may ask for.
set -euo pipefail; cd "$(dirname "$0")/../out"; P=YharnamMap-Linux-$1-x86_64; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
die() { echo "FAIL  $*" >&2; exit 1; }
sha256sum -c SHA256SUMS; [[ $(wc -l < SHA256SUMS) == 2 ]] || die 'not two archives in SHA256SUMS'
mkdir "$T/tar" "$T/zip"; tar -xzf "$P.tar.gz" -C "$T/tar"; unzip -q "$P.zip" -d "$T/zip"
diff -r "$T/tar" "$T/zip" || die 'the archives differ'
list() { (cd "$1" && find . -type f -printf '%m %P\n' | LC_ALL=C sort -k2); }
diff <(list "$T/tar") <(list "$T/zip") || die 'the archives differ in permissions'
diff - <(list "$T/tar") <<F || die 'other files than these, or other permissions'
644 $P/CHANGELOG.md
644 $P/LICENSE
644 $P/README.md
755 $P/install.sh
644 $P/layer/yharnam_map.json
644 $P/licenses/bcdec.txt
644 $P/licenses/imgui.txt
644 $P/licenses/nlohmann-json.txt
755 $P/out/libyharnam_map.so
F
echo 'ok    both archives hold the same files, and only the expected ones'
so=$T/tar/$P/out/libyharnam_map.so; need=$(objdump -T "$so" | grep -oE '\b(GLIBC|GLIBCXX|CXXABI)_[0-9.]+' | sort -Vu)
top() { grep "^$1_" <<< "$need" | tail -1 | cut -d_ -f2 || true; }
for v in GLIBC GLIBCXX CXXABI; do n=$(top $v); echo "      $v: ${n:-not needed}"; done
[[ -n $(top GLIBC) ]] || die 'no GLIBC version found: is this the library?'
[[ -z $(top GLIBCXX)$(top CXXABI) ]] || die 'the C++ library is not inside'
if [[ -n ${GLIBC_MAX:-} && $(printf '%s\n' "$(top GLIBC)" "$GLIBC_MAX" | sort -V | tail -1) != "$GLIBC_MAX" ]]; then
  die "needs a glibc newer than $GLIBC_MAX"
fi
python3 -I -c 'import ctypes, os, sys; ctypes.CDLL(sys.argv[1], mode=os.RTLD_NOW)' "$so"
echo "ok    the library loads on $(getconf GNU_LIBC_VERSION)"
