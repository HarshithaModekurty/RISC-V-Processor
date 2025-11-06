#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")"/.. && pwd)"

echo "[1/3] Building pipeline simulator"
(
  cd "$repo_root/sim"
  c++ -std=c++17 -O2 -Wall -Wextra -o pipeline_sim pipeline_sim.cpp
)

echo "[2/3] Ensuring scheduler binary is available"
(
  cd "$repo_root/scheduler"
  if [[ ! -x build/delay_slot_scheduler ]]; then
    mkdir -p build
    c++ -std=c++17 -O2 -Wall -Wextra -o build/delay_slot_scheduler delay_slot_scheduler.cpp
  fi
)

output_dir="$repo_root/reports"
mkdir -p "$output_dir"

unscheduled="$repo_root/tests/test_program_unscheduled.S"
scheduled="$repo_root/tests/test_program_scheduled.S"
manual="$repo_root/tests/test_program_manual.S"

echo "[3/3] Generating traces"
"$repo_root/sim/pipeline_sim" "$unscheduled" 80 | tee "$output_dir/trace_unscheduled.txt"
"$repo_root/sim/pipeline_sim" "$scheduled" 80 | tee "$output_dir/trace_scheduled.txt"
"$repo_root/sim/pipeline_sim" "$manual" 80 | tee "$output_dir/trace_manual.txt"

echo "Traces saved in $output_dir"
