# RISC-V Delayed Branch Project

This repository extends the original single-cycle RISC-V design with collateral for a course project on delayed branches with automatic delay-slot filling. It now contains:

- Verilog RTL stubs for the processor core.
- A host-side scheduler that reorders independent instructions into branch delay slots.
- A five-stage pipeline simulator to visualise how the scheduled program flows.
- Documentation and test assembly files for demonstrating manual versus automatic scheduling.

## Quick Start

1. **Build the scheduler**

   ```bash
   cd scheduler
   mkdir -p build
   c++ -std=c++17 -O2 -Wall -Wextra -o build/delay_slot_scheduler delay_slot_scheduler.cpp
   ```

2. **Run automatic scheduling**

   ```bash
   ../scripts/run_scheduler.sh ../tests/test_program_unscheduled.S ../tests/test_program_auto.S ../tests/report.txt
   ```

3. **Simulate the pipeline**

   ```bash
   cd ../sim
   c++ -std=c++17 -O2 -Wall -Wextra -o pipeline_sim pipeline_sim.cpp
   ./pipeline_sim ../tests/test_program_auto.S 30
   ```

4. **Capture full traces** – From the repository root, run `./scripts/run_pipeline_suite.sh`
   to build the tools and dump cycle-by-cycle traces for the unscheduled, scheduled,
   and manually tuned assembly.  The text reports land in `reports/` and make for a
   compelling appendix in your project submission.

5. **Compare against manual scheduling** – Inspect `tests/test_program_manual.S` alongside the generated file.

## Project Steps

The detailed breakdown lives in `docs/DelayedBranchProject.md` and walks you through the requirements, hardware updates, and evaluation approach.

## Notes

- The Verilog files (`RISCV_TOP.v`, `Instruction_Memory.v`, etc.) remain the baseline provided by the course kit. You can evolve them by following the guide.
- The simulator and scheduler are designed to be lightweight and require only a standard C++17 compiler.

