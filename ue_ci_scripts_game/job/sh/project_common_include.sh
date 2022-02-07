#!/bin/bash
set -e
BASE_PATH=$(cd "$(dirname "$0")"; pwd)
# using config setting if it is Multi, possible value is Multi, ETC2, DXT, ASTC[Client, Server]
export COOK_FLAVOR="Multi"