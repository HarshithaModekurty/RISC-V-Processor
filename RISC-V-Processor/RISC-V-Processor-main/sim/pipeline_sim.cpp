// Copyright 2024
// A cycle-accurate(ish) five stage pipeline simulator for the delayed branch
// project.  The model is intentionally verbose so that the trace can be used as
// supporting evidence when presenting the hardware/software co-design flow.

#include <array>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

constexpr std::size_t kNumRegisters = 32;

struct Instruction {
    std::size_t index = 0;           // Sequential index in the program.
    std::string text;                // Original source line (for pretty dumps).
    std::string opcode;              // Lower-case mnemonic.
    std::vector<std::string> operands;
    bool is_branch = false;
    bool is_jump = false;
    bool is_load = false;
    bool is_store = false;
    int dest_reg = -1;               // Destination register index or -1.
    std::array<int, 3> src_regs{ {-1, -1, -1} };
    int src_count = 0;
    int32_t imm = 0;                 // Immediate value where relevant.
    std::string label_target;        // Label name for branches/jumps.
    std::size_t target_index = 0;    // Resolved target index after parsing.
};

struct PipeInstr {
    const Instruction* inst = nullptr;
    std::size_t pc = 0;              // Instruction index.
    bool is_delay_slot = false;      // Tagged when occupying a branch delay slot.
    bool bubble = false;             // Mark inserted bubbles for clarity.
    bool branch_taken = false;       // Only meaningful for branch/jump instructions.
    std::size_t branch_target = 0;
    int dest_reg = -1;
    int32_t dest_value = 0;
    int32_t alu_result = 0;
    int32_t mem_address = 0;
    int32_t mem_write_data = 0;
    bool mem_write = false;
    bool mem_read = false;
};

struct BranchEvent {
    bool occurred = false;
    bool taken = false;
    std::size_t target = 0;
    bool is_jump = false;
    bool from_delay_slot = false;
};

struct PipelineState {
    std::optional<PipeInstr> if_id;
    std::optional<PipeInstr> id_ex;
    std::optional<PipeInstr> ex_mem;
    std::optional<PipeInstr> mem_wb;
    std::optional<PipeInstr> wb_commit;
    std::size_t pc = 0;                      // Index of the next instruction to fetch.
    bool redirect_pending = false;           // Set when a branch chooses a new PC.
    std::size_t redirect_target = 0;
    bool delay_slot_arm = false;             // Tag next fetched instruction as delay slot.
    std::array<int32_t, kNumRegisters> regs{};
    std::unordered_map<int32_t, int32_t> memory;
    std::size_t retired = 0;
};

std::string trim(std::string_view sv) {
    std::size_t start = 0;
    while (start < sv.size() && std::isspace(static_cast<unsigned char>(sv[start]))) {
        ++start;
    }
    std::size_t end = sv.size();
    while (end > start && std::isspace(static_cast<unsigned char>(sv[end - 1]))) {
        --end;
    }
    return std::string(sv.substr(start, end - start));
}

std::vector<std::string> split_operands(const std::string& rest) {
    std::vector<std::string> tokens;
    std::string token;
    for (char c : rest) {
        if (c == ',') {
            if (!token.empty()) {
                tokens.emplace_back(trim(token));
                token.clear();
            }
        } else {
            token.push_back(c);
        }
    }
    if (!token.empty()) {
        tokens.emplace_back(trim(token));
    }
    return tokens;
}

int parse_register(std::string_view token) {
    if (token.size() < 2 || token[0] != 'x') {
        return -1;
    }
    std::size_t pos = 1;
    int value = 0;
    while (pos < token.size() && std::isdigit(static_cast<unsigned char>(token[pos]))) {
        value = value * 10 + (token[pos] - '0');
        ++pos;
    }
    if (value < 0 || value >= static_cast<int>(kNumRegisters)) {
        return -1;
    }
    return value;
}

int32_t parse_immediate(const std::string& text) {
    int base = 10;
    std::size_t idx = 0;
    if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        base = 16;
    }
    return static_cast<int32_t>(std::stol(text, &idx, base));
}

struct ParseResult {
    std::vector<Instruction> program;
    std::unordered_map<std::string, std::size_t> label_map;
};

ParseResult parse_program(const std::string& path) {
    std::ifstream file(path);
    if (!file) {
        throw std::runtime_error("unable to open program: " + path);
    }

    ParseResult result;
    std::string line;
    std::size_t index = 0;
    while (std::getline(file, line)) {
        std::string raw = line;
        auto comment_pos = raw.find('#');
        if (comment_pos != std::string::npos) {
            raw = raw.substr(0, comment_pos);
        }
        std::string trimmed = trim(raw);
        if (trimmed.empty()) {
            continue;
        }
        if (trimmed.back() == ':') {
            std::string label = trim(trimmed.substr(0, trimmed.size() - 1));
            result.label_map[label] = index;
            continue;
        }

        Instruction inst;
        inst.index = index++;
        inst.text = trim(line);
        std::istringstream iss(trimmed);
        iss >> inst.opcode;
        std::string rest;
        std::getline(iss, rest);
        inst.operands = split_operands(rest);
        for (auto& ch : inst.opcode) {
            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }

        result.program.emplace_back(std::move(inst));
    }

    return result;
}

void analyse_instruction(Instruction& inst) {
    auto operand = [&](std::size_t idx) -> const std::string& {
        static const std::string empty;
        if (idx >= inst.operands.size()) {
            return empty;
        }
        return inst.operands[idx];
    };

    auto record_src = [&](int reg) {
        if (reg < 0) return;
        inst.src_regs[inst.src_count++] = reg;
    };

    if (inst.opcode == "nop") {
        return;
    }

    if (inst.opcode == "addi" || inst.opcode == "add" || inst.opcode == "sub" ||
        inst.opcode == "and" || inst.opcode == "or" || inst.opcode == "xor") {
        inst.dest_reg = parse_register(operand(0));
        record_src(parse_register(operand(1)));
        if (inst.opcode == "addi") {
            inst.imm = parse_immediate(operand(2));
        } else {
            record_src(parse_register(operand(2)));
        }
        return;
    }

    if (inst.opcode == "lw") {
        inst.is_load = true;
        inst.dest_reg = parse_register(operand(0));
        std::string mem = operand(1);
        auto lparen = mem.find('(');
        auto rparen = mem.find(')');
        if (lparen != std::string::npos && rparen != std::string::npos && rparen > lparen) {
            inst.imm = parse_immediate(mem.substr(0, lparen));
            inst.src_regs[inst.src_count++] = parse_register(mem.substr(lparen + 1, rparen - lparen - 1));
        }
        return;
    }

    if (inst.opcode == "sw") {
        inst.is_store = true;
        record_src(parse_register(operand(0)));  // Data source.
        std::string mem = operand(1);
        auto lparen = mem.find('(');
        auto rparen = mem.find(')');
        if (lparen != std::string::npos && rparen != std::string::npos && rparen > lparen) {
            inst.imm = parse_immediate(mem.substr(0, lparen));
            record_src(parse_register(mem.substr(lparen + 1, rparen - lparen - 1)));
        }
        return;
    }

    if (inst.opcode == "beq" || inst.opcode == "bne" || inst.opcode == "blt" ||
        inst.opcode == "bge" || inst.opcode == "bltu" || inst.opcode == "bgeu") {
        inst.is_branch = true;
        record_src(parse_register(operand(0)));
        record_src(parse_register(operand(1)));
        if (inst.operands.size() >= 3) {
            inst.label_target = operand(2);
        }
        return;
    }

    if (inst.opcode == "jal") {
        inst.is_jump = true;
        inst.dest_reg = parse_register(operand(0));
        if (inst.operands.size() >= 2) {
            inst.label_target = operand(1);
        }
        return;
    }

    if (inst.opcode == "jalr") {
        inst.is_jump = true;
        inst.dest_reg = parse_register(operand(0));
        record_src(parse_register(operand(1)));
        if (inst.operands.size() >= 3) {
            inst.imm = parse_immediate(operand(2));
        }
        return;
    }

    throw std::runtime_error("unsupported opcode in simulator: " + inst.opcode);
}

std::vector<Instruction> load_program(const std::string& path) {
    ParseResult parsed = parse_program(path);
    for (Instruction& inst : parsed.program) {
        analyse_instruction(inst);
        if ((!inst.label_target.empty()) && !inst.is_store && !inst.is_load) {
            auto it = parsed.label_map.find(inst.label_target);
            if (it == parsed.label_map.end()) {
                throw std::runtime_error("unknown label '" + inst.label_target + "' for instruction: " + inst.text);
            }
            inst.target_index = it->second;
        }
    }
    return parsed.program;
}

std::string stage_to_string(const std::optional<PipeInstr>& stage) {
    if (!stage) {
        return "-";
    }
    if (stage->bubble) {
        return "(bubble)";
    }
    std::ostringstream oss;
    oss << stage->inst->opcode;
    if (stage->is_delay_slot) {
        oss << "@";
    }
    if (stage->branch_taken) {
        oss << "*";
    }
    return oss.str();
}

void print_state(const PipelineState& state, std::size_t cycle, const BranchEvent& event, bool hazard) {
    std::cout << "Cycle " << std::setw(3) << cycle << " | IF/ID=" << std::setw(10) << stage_to_string(state.if_id)
              << " | ID/EX=" << std::setw(10) << stage_to_string(state.id_ex)
              << " | EX/MEM=" << std::setw(10) << stage_to_string(state.ex_mem)
              << " | MEM/WB=" << std::setw(10) << stage_to_string(state.mem_wb)
              << " | Retired=" << std::setw(3) << state.retired;
    if (hazard) {
        std::cout << " | stall";
    }
    if (event.occurred) {
        std::cout << " | branch " << (event.is_jump ? "jump" : "cond")
                  << (event.taken ? " taken" : " not-taken");
        if (event.taken) {
            std::cout << " -> pc=" << event.target;
        }
    }
    std::cout << '\n';
}

bool has_hazard(const PipelineState& state, const PipeInstr& candidate) {
    if (!candidate.inst || candidate.inst->src_count == 0) {
        return false;
    }
    auto hazard_with = [&](const std::optional<PipeInstr>& stage) {
        if (!stage || !stage->inst) return false;
        if (stage->dest_reg <= 0) return false;
        for (int i = 0; i < candidate.inst->src_count; ++i) {
            if (candidate.inst->src_regs[i] == stage->dest_reg) {
                return true;
            }
        }
        return false;
    };
    return hazard_with(state.id_ex) || hazard_with(state.ex_mem) || hazard_with(state.mem_wb);
}

PipeInstr make_pipe_instr(const Instruction& inst, bool is_delay_slot) {
    PipeInstr pipe;
    pipe.inst = &inst;
    pipe.pc = inst.index;
    pipe.dest_reg = inst.dest_reg;
    pipe.is_delay_slot = is_delay_slot;
    return pipe;
}

void execute_stage(PipelineState& state, PipeInstr& current, BranchEvent& event) {
    const Instruction& inst = *current.inst;
    auto read_reg = [&](int reg) -> int32_t {
        if (reg <= 0) return 0;
        return state.regs[reg];
    };

    if (inst.opcode == "nop") {
        current.dest_reg = -1;
        return;
    }

    if (inst.opcode == "addi") {
        current.dest_value = read_reg(inst.src_regs[0]) + inst.imm;
        return;
    }
    if (inst.opcode == "add") {
        current.dest_value = read_reg(inst.src_regs[0]) + read_reg(inst.src_regs[1]);
        return;
    }
    if (inst.opcode == "sub") {
        current.dest_value = read_reg(inst.src_regs[0]) - read_reg(inst.src_regs[1]);
        return;
    }
    if (inst.opcode == "and") {
        current.dest_value = read_reg(inst.src_regs[0]) & read_reg(inst.src_regs[1]);
        return;
    }
    if (inst.opcode == "or") {
        current.dest_value = read_reg(inst.src_regs[0]) | read_reg(inst.src_regs[1]);
        return;
    }
    if (inst.opcode == "xor") {
        current.dest_value = read_reg(inst.src_regs[0]) ^ read_reg(inst.src_regs[1]);
        return;
    }
    if (inst.is_load) {
        current.mem_address = read_reg(inst.src_regs[0]) + inst.imm;
        current.mem_read = true;
        return;
    }
    if (inst.is_store) {
        current.mem_address = read_reg(inst.src_regs[1]) + inst.imm;
        current.mem_write_data = read_reg(inst.src_regs[0]);
        current.mem_write = true;
        current.dest_reg = -1;
        return;
    }
    if (inst.is_branch) {
        int32_t lhs = read_reg(inst.src_regs[0]);
        int32_t rhs = read_reg(inst.src_regs[1]);
        bool taken = false;
        if (inst.opcode == "beq") {
            taken = (lhs == rhs);
        } else if (inst.opcode == "bne") {
            taken = (lhs != rhs);
        } else if (inst.opcode == "blt") {
            taken = (lhs < rhs);
        } else if (inst.opcode == "bge") {
            taken = (lhs >= rhs);
        } else if (inst.opcode == "bltu") {
            taken = (static_cast<uint32_t>(lhs) < static_cast<uint32_t>(rhs));
        } else if (inst.opcode == "bgeu") {
            taken = (static_cast<uint32_t>(lhs) >= static_cast<uint32_t>(rhs));
        }
        current.branch_taken = taken;
        current.branch_target = inst.target_index;
        event = {true, taken, inst.target_index, false, current.is_delay_slot};
        return;
    }
    if (inst.is_jump) {
        current.branch_taken = true;
        event = {true, true, inst.target_index, true, current.is_delay_slot};
        if (inst.opcode == "jal") {
            current.dest_value = static_cast<int32_t>((current.pc + 1) * 4);
        } else if (inst.opcode == "jalr") {
            int32_t base = read_reg(inst.src_regs[0]);
            current.branch_target = static_cast<std::size_t>((base + inst.imm) / 4);
            current.dest_value = static_cast<int32_t>((current.pc + 1) * 4);
            return;
        }
        current.branch_target = inst.target_index;
        return;
    }

    throw std::runtime_error("execute path missing for opcode: " + inst.opcode);
}

void memory_stage(PipelineState& state, PipeInstr& current) {
    if (!current.inst) return;
    if (current.mem_write) {
        state.memory[current.mem_address] = current.mem_write_data;
    }
    if (current.mem_read) {
        current.dest_value = state.memory[current.mem_address];
    }
}

void writeback_stage(PipelineState& state, const PipeInstr& current) {
    if (!current.inst) return;
    if (current.dest_reg > 0) {
        state.regs[current.dest_reg] = current.dest_value;
    }
}

bool pipeline_empty(const PipelineState& state, std::size_t program_size) {
    return !state.if_id && !state.id_ex && !state.ex_mem && !state.mem_wb && !state.wb_commit &&
           state.pc >= program_size;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <assembly.s> [max_cycles]\n";
        return 1;
    }
    std::string program_path = argv[1];
    std::size_t max_cycles = 200;
    if (argc >= 3) {
        max_cycles = static_cast<std::size_t>(std::stoul(argv[2]));
    }

    try {
        std::vector<Instruction> program = load_program(program_path);
        PipelineState state;

        std::cout << "Loaded program with " << program.size() << " instructions from '" << program_path << "'\n";

        for (std::size_t cycle = 0; cycle < max_cycles; ++cycle) {
            BranchEvent branch_event;

            // Evaluate branch/jump decisions in EX stage (id_ex holds the current instruction in EX).
            if (state.id_ex && state.id_ex->inst) {
                execute_stage(state, *state.id_ex, branch_event);
                if ((state.id_ex->inst->is_branch || state.id_ex->inst->is_jump) && state.id_ex->branch_taken) {
                    state.redirect_pending = true;
                    state.redirect_target = state.id_ex->branch_target;
                }
            }

            // Memory stage.
            if (state.ex_mem && state.ex_mem->inst) {
                memory_stage(state, *state.ex_mem);
            }

            // Writeback stage.
            if (state.mem_wb && state.mem_wb->inst) {
                writeback_stage(state, *state.mem_wb);
                state.retired += (!state.mem_wb->bubble && state.mem_wb->inst->opcode != "nop") ? 1 : 0;
            }

            bool hazard = false;
            // Determine if the decode stage must stall.
            if (state.if_id && state.if_id->inst) {
                hazard = has_hazard(state, *state.if_id);
            }

            // Prepare next pipeline state.
            std::optional<PipeInstr> next_mem_wb = state.ex_mem;
            std::optional<PipeInstr> next_ex_mem = state.id_ex;
            std::optional<PipeInstr> next_id_ex;
            std::optional<PipeInstr> next_if_id;

            bool branch_arms_delay_slot = false;
            if (!hazard && state.if_id && state.if_id->inst) {
                next_id_ex = state.if_id;
                if (next_id_ex->inst->is_branch || next_id_ex->inst->is_jump) {
                    branch_arms_delay_slot = true;
                }
            } else {
                if (hazard && state.if_id) {
                    next_if_id = state.if_id;  // hold instruction in decode
                }
            }

            // Fetch stage.
            if (!hazard) {
                if (state.redirect_pending) {
                    state.pc = state.redirect_target;
                    state.redirect_pending = false;
                }
                if (state.pc < program.size()) {
                    bool mark_delay = state.delay_slot_arm;
                    state.delay_slot_arm = false;
                    const Instruction& inst = program[state.pc++];
                    next_if_id = make_pipe_instr(inst, mark_delay);
                } else {
                    next_if_id.reset();
                }
            }

            if (branch_arms_delay_slot) {
                state.delay_slot_arm = true;
            }

            // Shift pipeline registers.
            state.wb_commit = state.mem_wb;
            state.mem_wb = next_mem_wb;
            state.ex_mem = next_ex_mem;
            state.id_ex = next_id_ex;
            state.if_id = next_if_id;

            print_state(state, cycle, branch_event, hazard);

            if (pipeline_empty(state, program.size())) {
                std::cout << "Pipeline drained after " << cycle + 1 << " cycles" << '\n';
                break;
            }
        }

        std::cout << "Register file snapshot:" << '\n';
        for (std::size_t i = 0; i < state.regs.size(); ++i) {
            if (state.regs[i] == 0) continue;
            std::cout << "x" << std::setw(2) << i << " = " << state.regs[i] << '\n';
        }
        if (state.memory.empty()) {
            std::cout << "Memory writes: (none)" << '\n';
        } else {
            std::cout << "Memory writes:" << '\n';
            for (const auto& [addr, value] : state.memory) {
                std::cout << "  [" << addr << "] = " << value << '\n';
            }
        }
    } catch (const std::exception& ex) {
        std::cerr << "Error: " << ex.what() << '\n';
        return 1;
    }
    return 0;
}
