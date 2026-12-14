#!/bin/bash
cd ~/workspace/lineage23-a01/build-attempt/src || exit 1
../bin/repo sync -c --no-tags --no-clone-bundle --optimized-fetch --force-sync -j8 >> ../sync.log 2>&1
echo "SYNC_EXIT=$? $(date -Is)" >> ../sync.log
