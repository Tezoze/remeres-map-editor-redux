#!/usr/bin/env bash
# Build the editor and its tests on Arch Linux. See docs/build/arch-linux.md.
#   tools/arch/build.sh                  everything
#   tools/arch/build.sh rme              only the editor
#   tools/arch/build.sh test_map_diff    only that target
# JOBS limits the number of parallel compilers.
set -euo pipefail
cd "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../.."

BUILD=build-arch
DEPS=$BUILD/deps
TOOLCHAIN=$DEPS/conan_toolchain.cmake

# Conan runs again only when the list of libraries changed.
if [[ ! -f $TOOLCHAIN || tools/arch/conanfile.txt -nt $TOOLCHAIN ]]; then
	if [[ ! -x $BUILD/venv/bin/conan ]]; then
		python3 -m venv "$BUILD/venv"
		"$BUILD/venv/bin/pip" install --quiet 'conan>=2.5,<3'
	fi
	"$BUILD/venv/bin/conan" profile show >/dev/null 2>&1 || "$BUILD/venv/bin/conan" profile detect
	"$BUILD/venv/bin/conan" install tools/arch --output-folder="$DEPS" --build=missing \
		-s build_type=Release -s compiler.cppstd=gnu20
	touch "$TOOLCHAIN"
fi

launcher=()
if command -v ccache >/dev/null; then
	launcher=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
fi

cmake -S . -B "$BUILD" -G Ninja \
	-DCMAKE_TOOLCHAIN_FILE="$PWD/$TOOLCHAIN" \
	-DCMAKE_BUILD_TYPE=Release \
	-DCMAKE_PREFIX_PATH=/usr/share/WebP/cmake \
	-DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
	-DRME_LINK_DATA=ON \
	"${launcher[@]}"

targets=()
if (($# > 0)); then
	targets=(--target "$@")
fi
cmake --build "$BUILD" --parallel "${JOBS:-$(nproc)}" "${targets[@]}"
