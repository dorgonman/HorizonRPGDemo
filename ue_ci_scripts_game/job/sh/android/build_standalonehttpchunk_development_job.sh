#!/bin/bash
set -e

source ../project_common_include.sh

export ANDROID_KEYSTORE_PARAM="-keystore ~/.android/debug.keystore -storepass android -alias androiddebugkey"
SCRIPT_JOB_ROOT=$(cd "${PROJECT_ROOT}/ue_ci_scripts/job/sh/android/"; pwd)
pushd "${SCRIPT_JOB_ROOT}"

export PROJECT_BUILDCOOKRUN_EXTRA_PARAM="-SkipIoStore"
export PROJECT_COOKEROPTION_EXTRA_PARAM=""

./build_standalonehttpchunk_development_job.sh

popd #pushd ${SCRIPT_JOB_ROOT}


