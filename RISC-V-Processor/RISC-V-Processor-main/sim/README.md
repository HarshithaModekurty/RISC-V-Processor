# Pipeline Simulator

The `pipeline_sim` executable models a five-stage, in-order RISC-V pipeline with
explicit branch-delay slots.  It provides cycle-by-cycle traces that highlight
stalling behaviour, delay-slot execution, and branch redirections so you can
capture compelling evidence for the project presentation.

## Build

```bash
cd sim
c++ -std=c++17 -O2 -Wall -Wextra -o pipeline_sim pipeline_sim.cpp
```

## Usage

```bash
./pipeline_sim ../tests/test_program_scheduled.S 80
```

The simulator prints a table for each cycle with the contents of the IF/ID,
ID/EX, EX/MEM, and MEM/WB pipeline registers.  Markers in the trace:

- `@` – the instruction is executing in a branch delay slot.
- `*` – the instruction resolved a branch/jump as taken in the execute stage.
- `(bubble)` – a structural/RAW hazard inserted an empty slot into the pipe.
- `stall` – the decode stage halted because of a dependency on an earlier
  instruction.

At the end of execution, the tool emits a snapshot of the register file and any
memory locations that were written.  These artefacts are ideal for including in
lab reports or demo videos.

## Tips

- Compare the traces for the unscheduled and scheduled assembly files in
  `../tests/` to show how automatic delay-slot filling removes pipeline stalls.
- Pair the trace with the `scheduler` report to connect the software scheduling
  decision with the observed pipeline behaviour.
- Use the optional `max_cycles` argument to truncate traces when exploring
  larger programs.
