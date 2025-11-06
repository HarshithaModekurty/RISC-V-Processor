#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

struct Instruction {
    std::string text;
    std::string opcode;
    std::vector<std::string> operands;
    bool is_branch = false;
    bool is_jump = false;
    bool is_delay_filled = false;
};

struct PipelineState {
    std::optional<Instruction> if_stage;
    std::optional<Instruction> id_stage;
    std::optional<Instruction> ex_stage;
    std::optional<Instruction> mem_stage;
    std::optional<Instruction> wb_stage;
    bool branch_pending = false;
    bool flush_if = false;
    size_t pc = 0;
};

std::string trim(std::string_view sv) {
    size_t start = 0;
    while (start < sv.size() && std::isspace(static_cast<unsigned char>(sv[start]))) {
        ++start;
    }
    size_t end = sv.size();
    while (end > start && std::isspace(static_cast<unsigned char>(sv[end - 1]))) {
        --end;
    }
    return std::string(sv.substr(start, end - start));
}

std::vector<std::string> split(const std::string &rest) {
    std::vector<std::string> tokens;
    std::string token;
    for (char c : rest) {
        if (c == ',') {
            if (!token.empty()) {
                tokens.push_back(trim(token));
                token.clear();
            }
        } else {
            token.push_back(c);
        }
    }
    if (!token.empty()) {
        tokens.push_back(trim(token));
    }
    return tokens;
}

Instruction parse_line(const std::string &line) {
    Instruction inst;
    inst.text = line;
    std::string trimmed = trim(line);
    if (trimmed.empty() || trimmed[0] == '#') {
        inst.opcode = "nop";
        return inst;
    }
    if (trimmed.back() == ':') {
        inst.opcode = "label";
        return inst;
    }
    std::istringstream iss(trimmed);
    iss >> inst.opcode;
    std::string rest;
    std::getline(iss, rest);
    inst.operands = split(rest);
    static const std::unordered_map<std::string, bool> branch_map = {
        {"beq", true}, {"bne", true}, {"blt", true}, {"bge", true},
        {"bltu", true}, {"bgeu", true}, {"jal", true}, {"jalr", true}
    };
    if (branch_map.count(inst.opcode)) {
        if (inst.opcode == "jal" || inst.opcode == "jalr") {
            inst.is_jump = true;
        } else {
            inst.is_branch = true;
        }
    }
    if (inst.operands.size() >= 1 && inst.operands[0].find("@delay") != std::string::npos) {
        inst.is_delay_filled = true;
    }
    return inst;
}

std::vector<Instruction> load_program(const std::string &path) {
    std::ifstream file(path);
    if (!file) {
        throw std::runtime_error("Unable to open program: " + path);
    }
    std::vector<Instruction> program;
    std::string line;
    while (std::getline(file, line)) {
        Instruction inst = parse_line(line);
        if (inst.opcode == "label") {
            continue;
        }
        program.push_back(inst);
    }
    return program;
}

void print_state(const PipelineState &state, size_t cycle) {
    auto show = [](const std::optional<Instruction> &slot) {
        if (!slot) return std::string("-");
        return slot->opcode;
    };
    std::cout << "Cycle " << cycle << ": IF=" << show(state.if_stage)
              << " ID=" << show(state.id_stage)
              << " EX=" << show(state.ex_stage)
              << " MEM=" << show(state.mem_stage)
              << " WB=" << show(state.wb_stage)
              << (state.branch_pending ? " (branch pending)" : "")
              << '\n';
}

void advance_pipeline(PipelineState &state, const std::vector<Instruction> &program) {
    state.wb_stage = state.mem_stage;
    state.mem_stage = state.ex_stage;
    state.ex_stage = state.id_stage;

    if (state.branch_pending) {
        state.id_stage.reset();
        state.branch_pending = false;
        state.flush_if = true;
    } else {
        state.id_stage = state.if_stage;
    }

    if (state.flush_if) {
        state.if_stage.reset();
        state.flush_if = false;
    } else if (state.pc < program.size()) {
        state.if_stage = program[state.pc++];
    } else {
        state.if_stage.reset();
    }

    if (state.ex_stage && (state.ex_stage->is_branch || state.ex_stage->is_jump)) {
        state.branch_pending = true;
    }
}

int main(int argc, char **argv) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <assembly.s> [cycles]\n";
        return 1;
    }
    std::string program_path = argv[1];
    size_t max_cycles = (argc >= 3) ? static_cast<size_t>(std::stoul(argv[2])) : 50;
    try {
        std::vector<Instruction> program = load_program(program_path);
        PipelineState state;
        for (size_t cycle = 0; cycle < max_cycles; ++cycle) {
            print_state(state, cycle);
            advance_pipeline(state, program);
            bool done = !state.if_stage && !state.id_stage && !state.ex_stage &&
                        !state.mem_stage && !state.wb_stage && state.pc >= program.size();
            if (done) {
                print_state(state, cycle + 1);
                break;
            }
        }
    } catch (const std::exception &ex) {
        std::cerr << "Error: " << ex.what() << '\n';
        return 1;
    }
    return 0;
}
