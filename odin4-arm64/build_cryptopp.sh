set -eux
ROOT=$HOME/workspace/odin4-arm64
export PATH=$ROOT/toolchain:$PATH
cd $ROOT/deps
mkdir -p cryptopp-src && cd cryptopp-src
[ -f GNUmakefile ] || unzip -o -q ../cryptopp.zip
make -j4 libcryptopp.a CXX=aarch64-linux-musl-g++ AR=aarch64-linux-musl-ar RANLIB=aarch64-linux-musl-ranlib CXXFLAGS="-O2 -DNDEBUG -DCRYPTOPP_DISABLE_ASM"
mkdir -p $ROOT/deps/install/include/cryptopp $ROOT/deps/install/lib
cp *.h $ROOT/deps/install/include/cryptopp/
cp libcryptopp.a $ROOT/deps/install/lib/
ls -lh $ROOT/deps/install/lib/libcryptopp.a
