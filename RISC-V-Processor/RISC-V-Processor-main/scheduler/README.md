# Delay Slot Scheduler

This utility reads RISC-V assembly and attempts to automatically fill branch delay slots by reordering independent instructions. It is intentionally conservative so that the resulting instruction stream remains semantically correct.

## Build

```bash
mkdir -p build
c++ -std=c++17 -O2 -Wall -Wextra -o build/delay_slot_scheduler delay_slot_scheduler.cpp
```

## Usage

```bash
./build/delay_slot_scheduler --input ../tests/test_program_unscheduled.S --output scheduled.S --report report.txt
```

### Command-line Arguments

- `--input <path>` – source assembly to analyse.
- `--output <path>` – destination file containing the transformed assembly.
- `--report <path>` – optional report summarising scheduling decisions.
- `--max-distance <N>` – limit candidate instructions to the next `N` instructions after the branch (default: 3).
- `--allow-load` – permit loads to be moved into delay slots when there is no aliasing hazard.

## Algorithm Overview

1. Parse the assembly into basic blocks and classify instructions (branch, load, store, ALU, etc.).
2. For each branch, search forward for the closest instruction that:
   - Does not depend on the branch destination register.
   - Does not modify the branch source registers.
   - Has no memory alias conflict unless `--allow-load` is specified.
3. Emit a `nop` if no instruction is safe to move.
4. Produce a human-readable report with constraint violations, useful when debugging.

