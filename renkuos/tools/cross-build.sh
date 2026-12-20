#!/bin/sh
# Cross-compiles dist/<arch>/rworldsdr on a workstation with Docker,
# without resources: the pkgman recipe (or install.sh) attaches them on Haiku
# with rc + xres. wss:// receivers need OpenSSL, so both builds link it.
#
#   tools/cross-build.sh x86_64   # haiku/cross-compiler:x86_64-r1beta4 image
#   tools/cross-build.sh x86_gcc2 # haiku/cross-compiler:x86_gcc2h-r1beta4, x86 toolchain
#   tools/cross-build.sh arm64    # container with a Haiku arm64 build tree
#
#   SSL_VERSION       HaikuPorts openssl3 for x86_64, default 3.5.10-1
#   X86_CONTEXT       docker context of the x86 cross-compiler images, default desktop-linux
#   ARM64_CONTEXT     docker context of the arm64 container, default colima
#   ARM64_CONTAINER   default haiku-builder
#   ARM64_GENERATED   default /root/renku-arm64-work/generated.arm64
set -e
ARCH="${1:-x86_64}"
HERE="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$HERE/dist/$ARCH"
mkdir -p "$OUT"
X86_CTX="${X86_CONTEXT:-desktop-linux}"
SRCS="main MainWindow Views AudioOut SdrClient WebSocket Stations JsonValue"
CXXFLAGS="-O2 -Wall -Wno-multichar -std=c++11 -DHAVE_OPENSSL"

case "$ARCH" in
x86_64)
	SSL_URL=https://eu.hpkg.haiku-os.org/haikuports/master/x86_64/current/packages
	SSL_VERSION="${SSL_VERSION:-3.5.10-1}"
	( cd "$HERE" && tar cf - src ) \
		| docker --context "$X86_CTX" run --rm -i --platform linux/amd64 haiku/cross-compiler:x86_64-r1beta4 sh -c "
			set -e
			mkdir -p /work/ssl && cd /work && tar xf -
			for p in openssl3 openssl3_devel; do
				wget -q -O \$p.hpkg $SSL_URL/\$p-$SSL_VERSION-x86_64.hpkg \\
					|| { echo \"cross-build: no \$p-$SSL_VERSION on HaikuPorts; set SSL_VERSION\" >&2; exit 1; }
				package extract -C /work/ssl \$p.hpkg
			done
			for s in $SRCS; do
				x86_64-unknown-haiku-g++ -c src/\$s.cpp $CXXFLAGS -Isrc -I/work/ssl/develop/headers -o \$s.o >&2
			done
			x86_64-unknown-haiku-g++ -o rworldsdr *.o -Xlinker -soname=_APP_ \
				-L/work/ssl/develop/lib -lbe -lmedia -lnetwork -lssl -lcrypto >&2
			tar cf - rworldsdr" \
		| tar xf - -C "$OUT"
	;;
x86_gcc2)
	# gcc2 hybrid: built with the x86 secondary toolchain (gcc 13), as the
	# recipe's x86 packages are. Libraries come from develop/lib/x86.
	SSL_URL=https://eu.hpkg.haiku-os.org/haikuports/master/x86_gcc2/current/packages
	SSL_VERSION="${SSL_VERSION:-3.5.10-1}"
	( cd "$HERE" && tar cf - src ) \
		| docker --context "$X86_CTX" run --rm -i --platform linux/amd64 haiku/cross-compiler:x86_gcc2h-r1beta4 sh -c "
			set -e
			mkdir -p /work/ssl && cd /work && tar xf -
			for p in openssl3_x86 openssl3_x86_devel; do
				wget -q -O \$p.hpkg $SSL_URL/\$p-$SSL_VERSION-x86_gcc2.hpkg \\
					|| { echo \"cross-build: no \$p-$SSL_VERSION on HaikuPorts; set SSL_VERSION\" >&2; exit 1; }
				package extract -C /work/ssl \$p.hpkg
			done
			CXX=/tools/cross-tools-x86/bin/i586-pc-haiku-g++
			for s in $SRCS; do
				\$CXX -c src/\$s.cpp $CXXFLAGS -Isrc -I/work/ssl/develop/headers/x86 -o \$s.o >&2
			done
			\$CXX -o rworldsdr *.o -Xlinker -soname=_APP_ \
				-L/work/ssl/develop/lib/x86 -L/work/ssl/lib/x86 -lbe -lmedia -lnetwork -lssl -lcrypto >&2
			tar cf - rworldsdr" \
		| tar xf - -C "$OUT"
	;;
arm64)
	CTX="${ARM64_CONTEXT:-colima}"
	CONTAINER="${ARM64_CONTAINER:-haiku-builder}"
	GEN="${ARM64_GENERATED:-/root/renku-arm64-work/generated.arm64}"
	P="$GEN/objects/haiku/arm64/packaging/packages_build/minimum"
	WORK="/tmp/websdr-cross-$$"
	( cd "$HERE" && tar cf - src ) \
		| docker --context "$CTX" exec -i "$CONTAINER" sh -c "
			set -e
			mkdir -p $WORK/sysroot/boot/system $WORK/lib && cd $WORK && tar xf -
			ln -sfn $P/hpkg_-haiku_devel.hpkg/contents/develop $WORK/sysroot/boot/system/develop
			SYSLIBS=\$(ls -d $GEN/build_packages/gcc_syslibs-*-arm64/lib | head -1)
			ln -sfn \$SYSLIBS/libstdc++.so.6 $WORK/lib/libstdc++.so
			ln -sfn \$SYSLIBS/libgcc_s.so.1 $WORK/lib/libgcc_s.so
			SSL=\$(ls -d $GEN/build_packages/openssl3-*-arm64 | head -1)
			CXX=\"$GEN/cross-tools-arm64/bin/aarch64-unknown-haiku-g++ --sysroot=$WORK/sysroot\"
			for s in $SRCS; do
				\$CXX -c src/\$s.cpp $CXXFLAGS -Isrc -I\$SSL/develop/headers -o \$s.o >&2
			done
			\$CXX -o rworldsdr *.o -Xlinker -soname=_APP_ \
				-L$P/hpkg_-haiku.hpkg/contents/lib \
				-L$GEN/objects/haiku/arm64/release/kits/media \
				-L\$SSL/develop/lib -L$WORK/lib \
				-lbe -lmedia -lnetwork -lssl -lcrypto >&2
			tar cf - rworldsdr
			rm -rf $WORK" \
		| tar xf - -C "$OUT"
	;;
*)
	echo "usage: $0 x86_64|x86_gcc2|arm64" >&2
	exit 1
	;;
esac
file "$OUT/rworldsdr"
