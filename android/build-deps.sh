#!/bin/bash
# build-deps.sh ABI-TRIPLE ARCH : FFmpeg, dav1d, json-c, mbedTLS for Android, static. Set R to a folder with src/ and sdk/ in it
set -e
T=$1; A=$2; R=${R:?}; P=$R/out/$A; B=$R/sdk/android-ndk-r28c/toolchains/llvm/prebuilt/linux-x86_64/bin; API=28
export CC=$B/$T$API-clang CXX=$B/$T$API-clang++ AR=$B/llvm-ar RANLIB=$B/llvm-ranlib STRIP=$B/llvm-strip
mkdir -p $P $R/w/$A; cd $R/w/$A
cat > cross.txt <<X
[binaries]
c='$CC'
cpp='$CXX'
ar='$AR'
strip='$STRIP'
[host_machine]
system='android'
cpu_family='$A'
cpu='$A'
endian='little'
X
meson setup dav1d $R/src/dav1d --cross-file cross.txt --prefix $P --libdir lib --default-library static --buildtype release -Denable_tools=false -Denable_tests=false
ninja -C dav1d install
TC="-DCMAKE_TOOLCHAIN_FILE=$R/sdk/android-ndk-r28c/build/cmake/android.toolchain.cmake -DANDROID_PLATFORM=$API -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$P -DCMAKE_POLICY_VERSION_MINIMUM=3.5"
[ $A = aarch64 ] && TC="$TC -DANDROID_ABI=arm64-v8a" || TC="$TC -DANDROID_ABI=x86_64"
cmake -S $R/src/json-c -B json -G Ninja $TC -DBUILD_SHARED_LIBS=OFF -DBUILD_TESTING=OFF -DBUILD_APPS=OFF -DDISABLE_EXTRA_LIBS=ON; ninja -C json install
python3 $R/src/mbedtls/scripts/config.py -f $R/src/mbedtls/include/mbedtls/mbedtls_config.h set MBEDTLS_PLATFORM_GMTIME_R_ALT
cmake -S $R/src/mbedtls -B mbed -G Ninja $TC -DENABLE_TESTING=OFF -DENABLE_PROGRAMS=OFF; ninja -C mbed install
mkdir -p ff; cd ff
PKG_CONFIG_LIBDIR=$P/lib/pkgconfig $R/src/ffmpeg/configure --prefix=$P --target-os=android --arch=$A --enable-cross-compile --cc=$CC --cxx=$CXX --ar=$AR --ranlib=$RANLIB --strip=$STRIP --nm=$B/llvm-nm --pkg-config=pkg-config --pkg-config-flags=--static --enable-pic --enable-static --disable-shared --disable-programs --disable-doc --disable-avdevice --disable-avfilter --disable-postproc --disable-encoders --disable-muxers --enable-muxer=spdif --disable-vulkan --disable-debug --enable-libdav1d --enable-jni --enable-mediacodec --extra-ldflags="-Wl,-z,max-page-size=16384" $([ $A = x86_64 ] && echo --disable-asm)
make -j3 && make install
