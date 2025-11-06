#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

struct Options {
    std::string input;
    std::string output;
    std::optional<std::string> report;
    int max_distance = 3;
    bool allow_load = false;
};

struct Instruction {
    std::string original_line;
    std::string opcode;
    std::vector<std::string> operands;
    bool is_branch = false;
    bool is_jump = false;
    bool is_load = false;
    bool is_store = false;
    bool is_alu = false;
    bool is_nop = false;
    bool label_only = false;
    std::set<std::string> reads;
    std::set<std::string> writes;
};

struct ReportEntry {
    size_t line_number = 0;
    std::string branch_line;
    std::string chosen_instruction;
    std::string reason;
};

bool is_register(std::string_view token) {
    if (token.size() < 2 || token[0] != 'x') {
        return false;
    }
    for (size_t i = 1; i < token.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(token[i]))) {
            return false;
        }
    }
    return true;
}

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

std::vector<std::string> split_operands(const std::string &line) {
    std::vector<std::string> result;
    std::string current;
    bool in_comment = false;
    for (char c : line) {
        if (c == '#') {
            in_comment = true;
        }
        if (in_comment) {
            break;
        }
        if (c == ',') {
            if (!current.empty()) {
                result.push_back(trim(current));
                current.clear();
            }
        } else {
            current.push_back(c);
        }
    }
    if (!current.empty()) {
        result.push_back(trim(current));
    }
    for (auto &token : result) {
        size_t comment_pos = token.find('#');
        if (comment_pos != std::string::npos) {
            token = trim(token.substr(0, comment_pos));
        }
    }
    return result;
}

Instruction classify_instruction(const std::string &line) {
    Instruction inst;
    inst.original_line = line;
    std::string trimmed = trim(line);
    if (trimmed.empty() || trimmed[0] == '#') {
        inst.is_nop = true;
        return inst;
    }
    if (trimmed.back() == ':') {
        inst.label_only = true;
        return inst;
    }
    std::istringstream iss(trimmed);
    std::string opcode;
    iss >> opcode;
    inst.opcode = opcode;
    std::string rest;
    std::getline(iss, rest);
    inst.operands = split_operands(rest);

    static const std::set<std::string> branch_opcodes = {
        "beq", "bne", "blt", "bge", "bltu", "bgeu"
    };
    static const std::set<std::string> jump_opcodes = {
        "jal", "jalr"
    };
    static const std::set<std::string> load_opcodes = {
        "lb", "lh", "lw", "ld", "lbu", "lhu", "lwu"
    };
    static const std::set<std::string> store_opcodes = {
        "sb", "sh", "sw", "sd"
    };
    if (branch_opcodes.count(opcode)) {
        inst.is_branch = true;
    }
    if (jump_opcodes.count(opcode)) {
        inst.is_jump = true;
    }
    if (load_opcodes.count(opcode)) {
        inst.is_load = true;
    }
    if (store_opcodes.count(opcode)) {
        inst.is_store = true;
    }
    if (!inst.is_branch && !inst.is_jump && !inst.is_load && !inst.is_store) {
        inst.is_alu = true;
    }
    if (opcode == "nop") {
        inst.is_nop = true;
    }

    // Extract registers for data dependency checking.
    if (inst.is_branch) {
        if (!inst.operands.empty() && is_register(inst.operands[0])) {
            inst.reads.insert(inst.operands[0]);
        }
        if (inst.operands.size() > 1 && is_register(inst.operands[1])) {
            inst.reads.insert(inst.operands[1]);
        }
    } else if (inst.is_jump) {
        if (!inst.operands.empty() && is_register(inst.operands[0])) {
            inst.writes.insert(inst.operands[0]);
        }
        if (inst.operands.size() > 1 && is_register(inst.operands[1])) {
            inst.reads.insert(inst.operands[1]);
        }
    } else if (inst.is_load) {
        if (!inst.operands.empty() && is_register(inst.operands[0])) {
            inst.writes.insert(inst.operands[0]);
        }
        if (inst.operands.size() > 1) {
            std::string base = inst.operands[1];
            size_t lparen = base.find('(');
            size_t rparen = base.find(')');
            if (lparen != std::string::npos && rparen != std::string::npos && rparen > lparen + 1) {
                std::string reg = base.substr(lparen + 1, rparen - lparen - 1);
                if (is_register(reg)) {
                    inst.reads.insert(reg);
                }
            }
        }
    } else if (inst.is_store) {
        if (!inst.operands.empty() && is_register(inst.operands[0])) {
            inst.reads.insert(inst.operands[0]);
        }
        if (inst.operands.size() > 1) {
            std::string base = inst.operands[1];
            size_t lparen = base.find('(');
            size_t rparen = base.find(')');
            if (lparen != std::string::npos && rparen != std::string::npos && rparen > lparen + 1) {
                std::string reg = base.substr(lparen + 1, rparen - lparen - 1);
                if (is_register(reg)) {
                    inst.reads.insert(reg);
                }
            }
        }
    } else if (inst.is_alu) {
        if (!inst.operands.empty() && is_register(inst.operands[0])) {
            inst.writes.insert(inst.operands[0]);
        }
        for (size_t i = 1; i < inst.operands.size(); ++i) {
            if (is_register(inst.operands[i])) {
                inst.reads.insert(inst.operands[i]);
            }
        }
    }
    return inst;
}

bool has_dependency(const Instruction &branch, const Instruction &candidate) {
    for (const auto &reg : candidate.reads) {
        if (branch.writes.count(reg)) {
            return true;
        }
    }
    for (const auto &reg : candidate.writes) {
        if (branch.reads.count(reg) || branch.writes.count(reg)) {
            return true;
        }
    }
    for (const auto &reg : branch.reads) {
        if (candidate.writes.count(reg)) {
            return true;
        }
    }
    return false;
}

bool is_memory_conflict(const Instruction &a, const Instruction &b, bool allow_load) {
    if (!a.is_load && !a.is_store) {
        return false;
    }
    if (!b.is_load && !b.is_store) {
        return false;
    }
    if (allow_load && a.is_load && b.is_load) {
        return false;
    }
    return true;
}

Options parse_args(int argc, char **argv) {
    Options opts;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--input" && i + 1 < argc) {
            opts.input = argv[++i];
        } else if (arg == "--output" && i + 1 < argc) {
            opts.output = argv[++i];
        } else if (arg == "--report" && i + 1 < argc) {
            opts.report = argv[++i];
        } else if (arg == "--max-distance" && i + 1 < argc) {
            opts.max_distance = std::stoi(argv[++i]);
        } else if (arg == "--allow-load") {
            opts.allow_load = true;
        } else {
            std::cerr << "Unknown option: " << arg << "\n";
        }
    }
    if (opts.input.empty() || opts.output.empty()) {
        throw std::runtime_error("--input and --output are required");
    }
    return opts;
}

std::vector<Instruction> parse_file(const std::string &path) {
    std::ifstream file(path);
    if (!file) {
        throw std::runtime_error("Failed to open input file: " + path);
    }
    std::vector<Instruction> instructions;
    std::string line;
    while (std::getline(file, line)) {
        instructions.push_back(classify_instruction(line));
    }
    return instructions;
}

void write_output(const std::string &path, const std::vector<Instruction> &instructions) {
    std::ofstream file(path);
    if (!file) {
        throw std::runtime_error("Failed to open output file: " + path);
    }
    for (const auto &inst : instructions) {
        file << inst.original_line << '\n';
    }
}

void write_report(const std::string &path, const std::vector<ReportEntry> &entries) {
    std::ofstream file(path);
    if (!file) {
        throw std::runtime_error("Failed to open report file: " + path);
    }
    for (const auto &entry : entries) {
        file << "Branch at line " << entry.line_number << ": " << entry.branch_line << '\n';
        if (!entry.chosen_instruction.empty()) {
            file << "  Filled with: " << entry.chosen_instruction << '\n';
        }
        file << "  Reason: " << entry.reason << "\n\n";
    }
}

void schedule(Options opts) {
    std::vector<Instruction> instructions = parse_file(opts.input);
    std::vector<ReportEntry> report_entries;
    for (size_t i = 0; i < instructions.size(); ++i) {
        Instruction &inst = instructions[i];
        if (!inst.is_branch && !inst.is_jump) {
            continue;
        }
        ReportEntry entry;
        entry.line_number = i + 1;
        entry.branch_line = inst.original_line;

        bool filled = false;
        for (int distance = 1; distance <= opts.max_distance && i + distance < instructions.size(); ++distance) {
            Instruction &candidate = instructions[i + distance];
            if (candidate.label_only) {
                break; // stop at new basic block
            }
            if (candidate.is_branch || candidate.is_jump) {
                break;
            }
            if (candidate.is_nop) {
                continue;
            }
            if (has_dependency(inst, candidate)) {
                continue;
            }
            if (is_memory_conflict(inst, candidate, opts.allow_load)) {
                continue;
            }
            entry.chosen_instruction = candidate.original_line;
            entry.reason = "Moved instruction into delay slot.";
            std::swap(instructions[i + 1], instructions[i + distance]);
            filled = true;
            break;
        }
        if (!filled) {
            Instruction nop;
            nop.original_line = "    nop";
            nop.opcode = "nop";
            nop.is_nop = true;
            instructions.insert(instructions.begin() + static_cast<long>(i + 1), nop);
            entry.chosen_instruction = "nop";
            entry.reason = "No safe instruction found; inserted nop.";
            ++i; // Skip the inserted nop.
        }
        report_entries.push_back(entry);
    }
    write_output(opts.output, instructions);
    if (opts.report) {
        write_report(*opts.report, report_entries);
    }
}

} // namespace

int main(int argc, char **argv) {
    try {
        Options opts = parse_args(argc, argv);
        schedule(opts);
    } catch (const std::exception &ex) {
        std::cerr << "Error: " << ex.what() << '\n';
        return 1;
    }
    return 0;
}
