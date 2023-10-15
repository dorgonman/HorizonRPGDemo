#!/bin/bash
set -e
BASE_PATH=$(cd "$(dirname "$0")"; pwd)
# using config setting if it is Multi, possible value is Multi, ETC2, DXT, ASTC[Client, Server]
export COOK_FLAVOR="Multi"

export FIND=find
if [[ "$OSTYPE" == "msys" ]]; 
then
	FIND=$(where find | grep Git ) || true
fi


PROJECT_ROOT=$(cd "${BASE_PATH}/../../../../"; pwd)