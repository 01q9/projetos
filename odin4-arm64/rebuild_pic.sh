set -eux
ROOT=$HOME/workspace/odin4-arm64
export PATH=$ROOT/toolchain:$PATH
cd $ROOT/deps/libusb-1.0.27
make clean || true
CC=aarch64-linux-musl-gcc CFLAGS="-O2 -fPIC" AR=aarch64-linux-musl-ar RANLIB=aarch64-linux-musl-ranlib ./configure --host=aarch64-linux-musl --prefix=$ROOT/deps/install --disable-udev --enable-static --disable-shared --disable-examples-build --disable-tests-build
make -j4 && make install
cd $ROOT/deps/cryptopp-src
rm -f *.o libcryptopp.a
make -j4 libcryptopp.a CXX=aarch64-linux-musl-g++ AR=aarch64-linux-musl-ar RANLIB=aarch64-linux-musl-ranlib CXXFLAGS="-O2 -fPIC -DNDEBUG -DCRYPTOPP_DISABLE_ASM"
cp libcryptopp.a $ROOT/deps/install/lib/
ls -lh $ROOT/deps/install/lib/libusb-1.0.a $ROOT/deps/install/lib/libcryptopp.a
