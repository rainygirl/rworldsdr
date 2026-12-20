#!/bin/sh
# Packages dist/<arch>/rworldsdr (tools/cross-build.sh) as an hpkg:
#
#   tools/make-hpkg.sh arm64|x86_64|x86_gcc2 [version-revision]
#
#   arm64, x86_64   dist/rworldsdr-<version>-<arch>.hpkg
#   x86_gcc2        dist/rworldsdr_x86-<version>-x86_gcc2.hpkg (the hybrid's
#                   secondary architecture, as tools/cross-build.sh builds it)
#
# The version defaults to app_version in src/app.rdef, revision 1. The
# resources (src/app.rdef) are attached with rc and xres and copied to the
# file's attributes (mimeset; resattr and settype in Docker); then
# `package create`. On RenkuOS / Haiku the
# system's tools do it; anywhere else the Linux builds of them in the arm64
# RenkuOS build tree inside a local Docker container, run with a private copy
# of their libraries whose attribute emulation uses an empty directory of
# this run: the build tree's shared attribute database is neither read nor
# changed.
#
#   PACKAGER   packager field (default "RENKU <renku@localhost>")
#   VENDOR     vendor field (default "RENKU")
#   ARM64_CONTEXT, ARM64_CONTAINER, ARM64_GENERATED   for the Docker route
#              (default colima, haiku-builder, /root/renku-arm64-work/generated.arm64)
set -eu

CTX=${ARM64_CONTEXT:-colima}
CONTAINER=${ARM64_CONTAINER:-haiku-builder}
GEN=${ARM64_GENERATED:-/root/renku-arm64-work/generated.arm64}

die() { echo "make-hpkg: $*" >&2; exit 1; }

here=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
arch=${1:-}
version=${2:-}
if [ -z "$version" ]; then
	version=$(sed -n 's/.*major = \([0-9]*\), middle = \([0-9]*\), minor = \([0-9]*\).*/\1.\2.\3/p' \
		"$here/src/app.rdef")-1
fi
case $version in
	[0-9]*.*-[0-9]*) ;;
	*) die "the version needs a revision, as in 1.2.0-1" ;;
esac
plain=${version%-*}

case $arch in
	arm64|x86_64)
		name=rworldsdr
		provides="rworldsdr = $plain
	app:R_WorldSDR = $plain"
		requires="haiku
	lib:libcrypto
	lib:libssl"
		replaces="rworldradio_websdr"
		;;
	x86_gcc2)
		name=rworldsdr_x86
		provides="rworldsdr_x86 = $plain
	app:R_WorldSDR = $plain
	rworldsdr = $plain"
		requires="haiku_x86
	lib:libcrypto_x86
	lib:libssl_x86"
		replaces="rworldsdr
	rworldradio_websdr_x86"
		;;
	*) die "usage: $0 arm64|x86_64|x86_gcc2 [version-revision]" ;;
esac

bin=$here/dist/$arch/rworldsdr
[ -f "$bin" ] || die "missing $bin (run tools/cross-build.sh $arch)"

if [ "$(uname -s)" = Haiku ]; then
	native=1
else
	native=0
	docker --context "$CTX" exec "$CONTAINER" true 2>/dev/null \
		|| die "not on RenkuOS/Haiku, and container $CONTAINER is not running"
fi

stage=$here/dist/.stage-$arch
app="$stage/apps/R WorldSDR"
doc=$stage/documentation/packages/$name
rm -rf "$stage"
mkdir -p "$app/data" "$stage/data/fonts/ttfonts" "$stage/data/deskbar/menu/Applications" "$doc"
install -m 0755 "$bin" "$app/R WorldSDR"
install -m 0644 "$here/data/receivers.json" "$here/data/flags.bin" "$here/data/flags@2x.bin" "$app/data/"
for f in "$here"/fonts/*.ttf; do
	install -m 0644 "$f" "$stage/data/fonts/ttfonts/RWorldSDR-$(basename "$f")"
done
ln -s "../../../../apps/R WorldSDR/R WorldSDR" "$stage/data/deskbar/menu/Applications/R WorldSDR"
install -m 0644 "$here/README.md" "$here/fonts/OFL-Doto.txt" "$here/fonts/OFL-Geist.txt" "$doc/"
cp "$here/src/app.rdef" "$stage/app.rdef"

cat > "$stage/.PackageInfo" <<INFO
name		$name
version		$version
architecture	$arch
summary		"FM, AM and shortwave stations heard on public WebSDR receivers"
description	"R WorldSDR lists the FM, AM and shortwave broadcasts heard on about a hundred public OpenWebRX and KiwiSDR receivers around the world and plays them in-process: a station-radio panel with RDS, signal and level meters, a waterfall with station labels, search, and a filter by receiver location. It scales with the system's UI scale and is drawn at twice the size on a Retina screen."
packager	"${PACKAGER:-RENKU <renku@localhost>}"
vendor		"${VENDOR:-RENKU}"
copyrights {
	"2026 Lee JunHaeng"
	"2024 The Doto Project Authors"
	"2024 The Geist Project Authors"
}
licenses {
	"MIT"
	"SIL Open Font License v1.1"
}
provides {
	$provides
}
requires {
	$requires
}
replaces {
	$replaces
}
urls {
	"https://github.com/rainygirl/rworldsdr"
}
INFO

out=$here/dist/$name-$version-$arch.hpkg
rm -f "$out"
if [ $native = 1 ]; then
	(
		cd "$stage"
		rc -o app.rsrc app.rdef
		xres -o "apps/R WorldSDR/R WorldSDR" app.rsrc
		rm app.rsrc app.rdef
		mimeset -f "apps/R WorldSDR/R WorldSDR"
		package create -q -z zlib "$out"
	)
	package list "$out"
else
	remote=/tmp/rworldsdr-hpkg.$$
	docker --context "$CTX" exec "$CONTAINER" mkdir -p "$remote/root"
	COPYFILE_DISABLE=1 tar --no-xattrs --no-mac-metadata -cf - -C "$stage" . \
		| docker --context "$CTX" exec -i "$CONTAINER" tar xf - --no-same-owner -C "$remote/root"
	# The tools' attribute emulation, <generated>/attributes/<inode>/, keeps
	# the attributes of deleted files, so a staged file with a reused inode
	# would carry another file's type or icon into the package. The private
	# copy of libroot_build.so points it at an empty directory of this run
	# instead (a path of the same length replaces the built-in one).
	docker --context "$CTX" exec -i "$CONTAINER" sh -s "$GEN/objects/linux/lib" "$remote" <<'EOS'
set -e
mkdir -p "$2/lib" && cp "$1"/*.so "$2/lib/"
old=$(grep -ao '/[[:alnum:]/._-]*/attributes' "$2/lib/libroot_build.so" | head -1)
new="$2/a"; while [ ${#new} -lt ${#old} ]; do new="${new}a"; done
[ -n "$old" ] && [ ${#new} -eq ${#old} ] || { echo "cannot redirect $old" >&2; exit 1; }
OLD=$old NEW=$new perl -0777 -pi -e 's/\Q$ENV{OLD}\E\0/$ENV{NEW}\0/' "$2/lib/libroot_build.so"
grep -q "$new" "$2/lib/libroot_build.so" && mkdir "$new"
EOS
	# zlib, as the published rworldsdr packages of every arch are
	compression="-z zlib"
	docker --context "$CTX" exec "$CONTAINER" sh -c "
		set -e
		export LD_LIBRARY_PATH='$remote/lib'
		T=$GEN/objects/linux/arm64/release/tools
		cd '$remote/root'
		\$T/rc/rc -o ../app.rsrc app.rdef
		\$T/xres -o 'apps/R WorldSDR/R WorldSDR' ../app.rsrc
		rm app.rdef
		# what mimeset does on Haiku: the resources as attributes, ELF type
		\$T/resattr/resattr -O -o 'apps/R WorldSDR/R WorldSDR' ../app.rsrc
		\$T/settype -t application/x-vnd.Be-elfexecutable 'apps/R WorldSDR/R WorldSDR'
		\$T/package/package create -q $compression ../pkg.hpkg
		\$T/package/package list ../pkg.hpkg"
	docker --context "$CTX" cp "$CONTAINER:$remote/pkg.hpkg" "$out"
	docker --context "$CTX" exec "$CONTAINER" rm -rf "$remote"
fi
rm -rf "$stage"
echo "$out"
