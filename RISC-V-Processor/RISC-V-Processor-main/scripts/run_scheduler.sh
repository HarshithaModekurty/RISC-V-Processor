#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
PROJECT_ROOT=$(cd -- "${SCRIPT_DIR}/.." && pwd)
BUILD_DIR="${PROJECT_ROOT}/scheduler/build"
mkdir -p "${BUILD_DIR}"

if [[ ! -x "${BUILD_DIR}/delay_slot_scheduler" ]]; then
  c++ -std=c++17 -O2 -Wall -Wextra -o "${BUILD_DIR}/delay_slot_scheduler" "${PROJECT_ROOT}/scheduler/delay_slot_scheduler.cpp"
fi

INPUT=${1:-"${PROJECT_ROOT}/tests/test_program_unscheduled.S"}
OUTPUT=${2:-"${PROJECT_ROOT}/tests/test_program_scheduled.S"}
REPORT=${3:-"${PROJECT_ROOT}/tests/scheduling_report.txt"}

"${BUILD_DIR}/delay_slot_scheduler" --input "${INPUT}" --output "${OUTPUT}" --report "${REPORT}"

echo "Scheduled output written to ${OUTPUT}"
echo "Report written to ${REPORT}"
