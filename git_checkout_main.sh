#!/bin/sh
set -e
git fetch
git checkout -f main
git pull

./git_submodule_update.sh
pushd nuget/
./install_package_from_hsgame-locall.sh
popd 