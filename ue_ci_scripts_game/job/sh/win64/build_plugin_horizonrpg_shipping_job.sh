#!/bin/bash
set -e


BASE_PATH=$(cd "$(dirname "$0")"; pwd)
PROJECT_ROOT=$(cd "${BASE_PATH}/../../../../"; pwd)
pushd "${PROJECT_ROOT}"
	export BUILD_CONFIG="Shipping"
	export BUILD_PLATFORM="Win64"
    # export UAT_COMPILE_PARAM="-StrictIncludes"
    rm -rf "${PROJECT_ROOT}/Intermediate"
	source ue_ci_scripts/function/sh/public/ue_build_function.sh
	pluginFile=${PROJECT_ROOT}/Plugins/HorizonRPG/HorizonRPG.uplugin
	UEBuildPlugin ${pluginFile}
popd #pushd ${PROJECT_ROOT}