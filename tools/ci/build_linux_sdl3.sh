#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build the pinned SDL3 libraries of the Linux package into a local prefix.
# Usage: build_linux_sdl3.sh WORK_DIR PREFIX
# Same versions, sources and maintained patch as the published Linux package.
# Set NH_SDL3_CONFIGURE_ONLY=1 to stop after configuring SDL3 itself.
set -euo pipefail

work=${1:?usage: build_linux_sdl3.sh WORK_DIR PREFIX}
prefix=${2:?usage: build_linux_sdl3.sh WORK_DIR PREFIX}
patches=$(dirname -- "$(realpath -e -- "${BASH_SOURCE[0]}")")/patches
mkdir -p "$work" "$prefix"
work=$(realpath -e -- "$work")
prefix=$(realpath -e -- "$prefix")

fetch() { # name url sha256
	local archive=$work/$1.tar.gz
	curl --fail --silent --show-error --location --retry 5 --retry-all-errors --output "$archive" "$2"
	echo "$3  $archive" | sha256sum --check --quiet
	mkdir "$work/$1"
	tar -xzf "$archive" -C "$work/$1" --strip-components=1
}

build() { # name cmake-options...
	local name=$1; shift
	cmake -S "$work/$name" -B "$work/$name-build" -G Ninja \
		-DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=ON \
		-DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_PREFIX_PATH="$prefix" \
		-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache \
		-DCMAKE_C_FLAGS="-ffile-prefix-map=$work=sdl3-source" "$@"
	[[ -z ${NH_SDL3_CONFIGURE_ONLY:-} ]] || exit 0
	cmake --build "$work/$name-build" --parallel "$(nproc)"
	cmake --install "$work/$name-build"
}

releases=https://github.com/libsdl-org
fetch SDL3 "$releases/SDL/releases/download/release-3.4.14/SDL3-3.4.14.tar.gz" \
	30d4aa2b3037718142b32dffd4e72f917ebb6cc5227150e7bb9c45efb2153aeb
fetch SDL3_image "$releases/SDL_image/releases/download/release-3.4.4/SDL3_image-3.4.4.tar.gz" \
	29751304a13d25ac513f24305fa25b06a6edd9607718c90129b8350d35fc5573
fetch SDL3_mixer "$releases/SDL_mixer/releases/download/release-3.2.0/SDL3_mixer-3.2.0.tar.gz" \
	1f86fae7226d58f2ad210ca4d9e06488db722230032803423d83bad6d35fc395
fetch SDL3_ttf "$releases/SDL_ttf/archive/refs/tags/release-3.2.2.tar.gz" \
	ff6b81d3dc39d843cc3ead6dedd68043a79513d266792ea89445547ef4e9b073
patch --directory="$work/SDL3_image" --strip=1 < "$patches/sdl3-image-3.4.4-interlace.patch"

build SDL3 -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST_LIBRARY=OFF -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF \
	-DSDL_X11_XTEST=OFF
build SDL3_image -DSDLIMAGE_VENDORED=OFF -DSDLIMAGE_STRICT=OFF -DSDLIMAGE_SAMPLES=OFF -DSDLIMAGE_TESTS=OFF
build SDL3_mixer -DSDLMIXER_VENDORED=OFF -DSDLMIXER_STRICT=OFF -DSDLMIXER_EXAMPLES=OFF -DSDLMIXER_TESTS=OFF
build SDL3_ttf -DSDLTTF_VENDORED=OFF -DSDLTTF_STRICT=OFF -DSDLTTF_SAMPLES=OFF -DSDLTTF_HARFBUZZ=ON -DSDLTTF_PLUTOSVG=OFF
