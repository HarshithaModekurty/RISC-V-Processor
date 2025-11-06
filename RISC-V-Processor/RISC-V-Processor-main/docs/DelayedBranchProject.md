# Delayed Branch Project Guide

This document walks through the end-to-end flow for a delayed-branch pipeline with automatic delay-slot filling. The emphasis is on turning the high-level specification into hardware (Verilog) and tooling (C++ scheduler and simulator) that can be demonstrated for coursework.

## 1. Understand the Specification

1. **Delayed branch slots** – every branch or jump executes the following instruction before the change of control takes effect.
2. **Automatic scheduling** – move an independent instruction into the delay slot when possible; otherwise insert a `nop`.
3. **Compiler-in-hardware** – rudimentary dependency analysis is performed in hardware during decode.
4. **Exception handling** – the delay-slot instruction may raise an exception which must still be precise.
5. **Validation** – compare manual assembly with pre-filled delay slots against the automatically scheduled result.

## 2. Repository Layout

```
RISC-V-Processor-main/
├── docs/DelayedBranchProject.md     – project overview (this file)
├── scheduler/delay_slot_scheduler.cpp – host-side tool that fills delay slots
├── scheduler/README.md              – build and usage instructions
├── sim/pipeline_sim.cpp             – five-stage pipeline model with delay slots
├── tests/                           – sample assembly programs
├── scripts/run_scheduler.sh         – helper script to exercise the toolchain
└── Verilog RTL (existing files)     – updated to include delay-slot logic
```

## 3. Implementation Steps

1. **Baseline RTL review** – understand provided `RISCV_TOP` single-cycle baseline. The new design introduces pipeline registers and a branch-delay controller.
2. **Add pipeline registers** – IF/ID, ID/EX, EX/MEM, MEM/WB.
3. **Delay-slot controller** – determines whether the instruction in IF/ID may be moved into the branch delay slot.
4. **Hazard detection** – monitors RAW dependencies and structural hazards to veto slot filling.
5. **Exception tagging** – pipeline registers carry an `exception_valid` flag from the delay slot so writeback can maintain precision.
6. **Scheduler tool** – parse assembly, detect branches, move safe instructions into slots.
7. **Simulator** – verify that both the hardware pipeline model and software scheduler agree on committed instruction order.
8. **Testing** – compile a C program with custom flags (e.g., `-fno-delayed-branch`) and run it through the scheduler.

## 4. Recommended Workflow

1. Use the C++ scheduler to pre-process assembly before loading it into instruction memory.
2. Load the scheduled assembly into the Verilog `Instruction_Memory` for simulation.
3. Run the C++ pipeline simulator with the same assembly to confirm matching behaviour. The
   helper script `scripts/run_pipeline_suite.sh` builds the tools and collects traces for the
   unscheduled, scheduled, and manual reference programs in one go.
4. Compare against a manually scheduled assembly to demonstrate equivalence.

## 5. Future Work Ideas

- Add scoreboard-based scheduling inside the hardware for multiple outstanding branches.
- Extend the simulator to model caches and memory ordering effects.
- Integrate with an LLVM pass to automate delay-slot filling directly from C source.

