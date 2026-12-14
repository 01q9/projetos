#!/bin/bash
# LineageOS 23.2 a01q low-memory build attempt (VM 7.8GB RAM, no swapon permission)
# Honest: soong analysis alone measured ~30GB commit on Android 14; expect OOM.
set -u
cd ~/workspace/lineage23-a01/build-attempt/src || exit 1
unset USE_CCACHE CCACHE_EXEC
export GOMEMLIMIT=6GiB GOGC=50 ANDROID_QUIET_BUILD=true
export WITH_DEXPREOPT=false DISABLE_PREOPT=true
# shellcheck disable=SC1091
source build/envsetup.sh
lunch lineage_a01q-bp4a-userdebug || exit 1
exec m bacon -j2 WITH_DEXPREOPT=false
