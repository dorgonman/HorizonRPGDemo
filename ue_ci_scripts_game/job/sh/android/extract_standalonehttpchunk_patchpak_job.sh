#!/bin/bash
set -e

source ../project_common_include.sh


SCRIPT_JOB_ROOT=$(cd "${PROJECT_ROOT}/ue_ci_scripts/job/sh/android/"; pwd)
pushd "${SCRIPT_JOB_ROOT}"

./extract_standalonehttpchunk_patchpak_job.sh

popd #pushd ${SCRIPT_JOB_ROOT}


