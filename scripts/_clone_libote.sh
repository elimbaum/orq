#!/bin/bash

LIBOTE_REPO="https://github.com/osu-crypto/libOTe.git"
# This file needs to change with every new commit to trigger a new build on GitHub CI
# ORQ and SecureJoin have to link one libOTe. Change this hash to rebuild the cache.
LIBOTE_COMMIT="047d68e50ca28e32e121631ce6846dcb9b5bda69"

mkdir -p libOTe-install

if [ ! -d libOTe ]; then
    git clone "$LIBOTE_REPO" libOTe
fi
cd libOTe

# This script previously cloned a fork; retarget origin if needed.
if ! git remote get-url origin | grep -q 'osu-crypto/libOTe'; then
    git remote set-url origin "$LIBOTE_REPO"
fi
git fetch origin
git checkout "$LIBOTE_COMMIT"
git submodule update --init
