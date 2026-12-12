set -eux
ROOT=$HOME/workspace/odin4-arm64
ZIG=/tmp/zig-x86_64-linux-0.17.1/zig
mkdir -p $ROOT/toolchain $ROOT/deps/install/lib/pkgconfig $ROOT/deps/install/include
for n in gcc g++ cc c++ ar ranlib; do :; done
cat > $ROOT/toolchain/aarch64-linux-musl-gcc <<EOF
#!/bin/sh
exec $ZIG cc -target aarch64-linux-musl "\$@"
EOF
cat > $ROOT/toolchain/aarch64-linux-musl-g++ <<EOF
#!/bin/sh
exec $ZIG c++ -target aarch64-linux-musl "\$@"
EOF
cat > $ROOT/toolchain/aarch64-linux-musl-ar <<EOF
#!/bin/sh
exec $ZIG ar "\$@"
EOF
cat > $ROOT/toolchain/aarch64-linux-musl-ranlib <<EOF
#!/bin/sh
exec $ZIG ranlib "\$@"
EOF
chmod +x $ROOT/toolchain/*
export PATH=$ROOT/toolchain:$PATH
# libusb
cd $ROOT/deps
[ -d libusb-1.0.27 ] || tar --no-same-owner -xf libusb.tar.bz2
cd libusb-1.0.27
CC=aarch64-linux-musl-gcc AR=aarch64-linux-musl-ar RANLIB=aarch64-linux-musl-ranlib ./configure --host=aarch64-linux-musl --prefix=$ROOT/deps/install --disable-udev --enable-static --disable-shared --disable-examples-build --disable-tests-build
make -j4
make install
ls -lh $ROOT/deps/install/lib/libusb-1.0.a $ROOT/deps/install/include/libusb-1.0/libusb.h
cat $ROOT/deps/install/lib/pkgconfig/libusb-1.0.pc
