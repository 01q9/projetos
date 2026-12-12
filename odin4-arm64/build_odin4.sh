set -eux
ROOT=$HOME/workspace/odin4-arm64
export PATH=$ROOT/toolchain:$PATH
export PKG_CONFIG_PATH=$ROOT/deps/install/lib/pkgconfig
export PKG_CONFIG_LIBDIR=$ROOT/deps/install/lib/pkgconfig
cat > $ROOT/toolchain-aarch64-musl.cmake <<EOF
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)
set(CMAKE_C_COMPILER $ROOT/toolchain/aarch64-linux-musl-gcc)
set(CMAKE_CXX_COMPILER $ROOT/toolchain/aarch64-linux-musl-g++)
set(CMAKE_AR $ROOT/toolchain/aarch64-linux-musl-ar)
set(CMAKE_RANLIB $ROOT/toolchain/aarch64-linux-musl-ranlib)
set(CMAKE_FIND_ROOT_PATH $ROOT/deps/install)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
EOF
rm -rf $ROOT/build
cmake -S $ROOT/src -B $ROOT/build -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=$ROOT/toolchain-aarch64-musl.cmake -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DODIN4_BUILD_GUI=OFF -DODIN4_BUILD_TESTS=OFF -DCMAKE_EXE_LINKER_FLAGS="-static -L/home/hatch/workspace/odin4-arm64/deps/install/lib" -DCMAKE_FIND_LIBRARY_SUFFIXES=".a" -DCRYPTOPP_INCLUDE_DIR=/home/hatch/workspace/odin4-arm64/deps/install/include/cryptopp -DCRYPTOPP_STATIC_LIB=/home/hatch/workspace/odin4-arm64/deps/install/lib/libcryptopp.a -DCMAKE_CXX_FLAGS=-I/home/hatch/workspace/odin4-arm64/deps/install/include
cmake --build $ROOT/build --target odin4 -j4
ls -lh $ROOT/build/odin4
file $ROOT/build/odin4
