#include <bits/stdc++.h>
using namespace std;

// Minimal RV32I interpreter for Logisim-style .data input.
// Supports common integer instructions and ECALL to terminate.

static inline uint32_t get32(const vector<uint8_t>& mem, uint32_t addr) {
    return (uint32_t)mem[addr] | ((uint32_t)mem[addr + 1] << 8) |
           ((uint32_t)mem[addr + 2] << 16) | ((uint32_t)mem[addr + 3] << 24);
}

static inline uint8_t get8(const vector<uint8_t>& mem, uint32_t addr) {
    return mem[addr];
}

static inline void set8(vector<uint8_t>& mem, uint32_t addr, uint8_t val) {
    mem[addr] = val;
}

static inline void set16(vector<uint8_t>& mem, uint32_t addr, uint16_t val) {
    mem[addr] = val & 0xFF;
    mem[addr + 1] = (val >> 8) & 0xFF;
}

static inline void set32(vector<uint8_t>& mem, uint32_t addr, uint32_t val) {
    mem[addr] = val & 0xFF;
    mem[addr + 1] = (val >> 8) & 0xFF;
    mem[addr + 2] = (val >> 16) & 0xFF;
    mem[addr + 3] = (val >> 24) & 0xFF;
}

static inline int32_t sext32(uint32_t v, int bits) {
    int32_t s = (int32_t)v;
    int shift = 32 - bits;
    return (s << shift) >> shift;
}

// Parse Logisim-like .data from stdin: supports '@addr' and hex bytes.
static vector<uint8_t> load_data_into_memory(size_t mem_size = (1u << 27)) { // 128MB
    vector<uint8_t> mem(mem_size, 0);
    string line;
    uint32_t cur = 0;
    while (true) {
        string chunk;
        if (!std::getline(cin, chunk)) break;
        // Trim spaces
        auto trim = [&](string& s) {
            size_t i = 0; while (i < s.size() && isspace((unsigned char)s[i])) ++i;
            size_t j = s.size(); while (j > i && isspace((unsigned char)s[j - 1])) --j;
            s = s.substr(i, j - i);
        };
        line = chunk;
        trim(line);
        if (line.empty()) continue;
        // Ignore comments or headers
        if (line.rfind("#", 0) == 0 || line.rfind("//", 0) == 0) continue;
        if (line.find("v2.0") != string::npos) continue;
        if (line[0] == '@') {
            // Address line
            string addr_hex = line.substr(1);
            // Remove spaces
            string addr_clean; for (char c : addr_hex) if (!isspace((unsigned char)c)) addr_clean.push_back(c);
            cur = (uint32_t)strtoul(addr_clean.c_str(), nullptr, 16);
            continue;
        }
        // Otherwise, sequence of hex bytes possibly separated by spaces
        string hexs;
        for (char c : line) {
            if (!isspace((unsigned char)c)) hexs.push_back(c);
        }
        // Read two hex chars per byte
        for (size_t i = 0; i + 1 < hexs.size(); i += 2) {
            string byte_hex = hexs.substr(i, 2);
            if (!isxdigit((unsigned char)byte_hex[0]) || !isxdigit((unsigned char)byte_hex[1])) break;
            uint8_t b = (uint8_t)strtoul(byte_hex.c_str(), nullptr, 16);
            if (cur < mem.size()) mem[cur] = b;
            ++cur;
        }
    }
    return mem;
}

int main() {
    ios::sync_with_stdio(false);
    cin.tie(nullptr);

    auto mem = load_data_into_memory();
    uint32_t pc = 0; // assume entry at 0
    uint32_t regs[32] = {0};

    const uint64_t max_steps = 200000000ULL; // safety limit
    uint64_t steps = 0;
    while (steps++ < max_steps) {
        if (pc + 3 >= mem.size()) break;
        uint32_t inst = get32(mem, pc);
        uint32_t opcode = inst & 0x7F;
        uint32_t rd = (inst >> 7) & 0x1F;
        uint32_t funct3 = (inst >> 12) & 0x7;
        uint32_t rs1 = (inst >> 15) & 0x1F;
        uint32_t rs2 = (inst >> 20) & 0x1F;
        uint32_t funct7 = (inst >> 25) & 0x7F;
        uint32_t next_pc = pc + 4;

        auto write_rd = [&](uint32_t val) {
            if (rd != 0) regs[rd] = val;
        };

        switch (opcode) {
            case 0x37: { // LUI
                uint32_t imm = inst & 0xFFFFF000;
                write_rd(imm);
                break;
            }
            case 0x17: { // AUIPC
                uint32_t imm = inst & 0xFFFFF000;
                write_rd(pc + imm);
                break;
            }
            case 0x6F: { // JAL
                int32_t imm = 0;
                int32_t b20 = (inst >> 31) & 0x1;
                int32_t b10_1 = (inst >> 21) & 0x3FF;
                int32_t b11 = (inst >> 20) & 0x1;
                int32_t b19_12 = (inst >> 12) & 0xFF;
                imm = (b20 << 20) | (b19_12 << 12) | (b11 << 11) | (b10_1 << 1);
                imm = sext32(imm, 21);
                write_rd(pc + 4);
                next_pc = pc + imm;
                break;
            }
            case 0x67: { // JALR
                int32_t imm = sext32((inst >> 20), 12);
                uint32_t t = (regs[rs1] + imm) & ~1u;
                write_rd(pc + 4);
                next_pc = t;
                break;
            }
            case 0x63: { // BRANCH
                int32_t imm = 0;
                int32_t b12 = (inst >> 31) & 0x1;
                int32_t b10_5 = (inst >> 25) & 0x3F;
                int32_t b4_1 = (inst >> 8) & 0xF;
                int32_t b11 = (inst >> 7) & 0x1;
                imm = (b12 << 12) | (b11 << 11) | (b10_5 << 5) | (b4_1 << 1);
                imm = sext32(imm, 13);
                bool take = false;
                uint32_t a = regs[rs1], b = regs[rs2];
                switch (funct3) {
                    case 0: take = (a == b); break; // BEQ
                    case 1: take = (a != b); break; // BNE
                    case 4: take = ((int32_t)a < (int32_t)b); break; // BLT
                    case 5: take = ((int32_t)a >= (int32_t)b); break; // BGE
                    case 6: take = (a < b); break; // BLTU
                    case 7: take = (a >= b); break; // BGEU
                    default: break;
                }
                if (take) next_pc = pc + imm;
                break;
            }
            case 0x03: { // LOAD
                int32_t imm = sext32((inst >> 20), 12);
                uint32_t addr = regs[rs1] + imm;
                uint32_t val = 0;
                switch (funct3) {
                    case 0: { // LB
                        int8_t v = (int8_t)get8(mem, addr);
                        val = (int32_t)v;
                        break;
                    }
                    case 1: { // LH
                        int16_t v = (int16_t)(get8(mem, addr) | (get8(mem, addr + 1) << 8));
                        val = (int32_t)v;
                        break;
                    }
                    case 2: { // LW
                        val = get32(mem, addr);
                        break;
                    }
                    case 4: { // LBU
                        val = get8(mem, addr);
                        break;
                    }
                    case 5: { // LHU
                        val = (uint16_t)(get8(mem, addr) | (get8(mem, addr + 1) << 8));
                        break;
                    }
                    default: break;
                }
                write_rd(val);
                break;
            }
            case 0x23: { // STORE
                int32_t imm = ((int32_t)((inst >> 25) & 0x7F) << 5) | ((inst >> 7) & 0x1F);
                imm = sext32(imm, 12);
                uint32_t addr = regs[rs1] + imm;
                uint32_t val = regs[rs2];
                switch (funct3) {
                    case 0: set8(mem, addr, val & 0xFF); break; // SB
                    case 1: set16(mem, addr, val & 0xFFFF); break; // SH
                    case 2: set32(mem, addr, val); break; // SW
                    default: break;
                }
                break;
            }
            case 0x13: { // OP-IMM
                int32_t imm = sext32((inst >> 20), 12);
                uint32_t a = regs[rs1];
                uint32_t res = 0;
                switch (funct3) {
                    case 0: res = a + imm; break; // ADDI
                    case 2: res = ((int32_t)a < imm) ? 1u : 0u; break; // SLTI
                    case 3: res = (a < (uint32_t)imm) ? 1u : 0u; break; // SLTIU
                    case 4: res = a ^ (uint32_t)imm; break; // XORI
                    case 6: res = a | (uint32_t)imm; break; // ORI
                    case 7: res = a & (uint32_t)imm; break; // ANDI
                    case 1: { // SLLI
                        uint32_t shamt = rs2; // actually from imm[4:0]
                        shamt = (inst >> 20) & 0x1F;
                        res = a << shamt;
                        break;
                    }
                    case 5: { // SRLI/SRAI
                        uint32_t shamt = (inst >> 20) & 0x1F;
                        if (funct7 == 0x20) { // SRAI
                            res = (uint32_t)((int32_t)a >> shamt);
                        } else { // SRLI
                            res = a >> shamt;
                        }
                        break;
                    }
                    default: break;
                }
                write_rd(res);
                break;
            }
            case 0x33: { // OP
                uint32_t a = regs[rs1], b = regs[rs2];
                uint32_t res = 0;
                switch (funct3) {
                    case 0: {
                        if (funct7 == 0x20) res = a - b; // SUB
                        else res = a + b; // ADD
                        break;
                    }
                    case 1: res = a << (b & 0x1F); break; // SLL
                    case 2: res = ((int32_t)a < (int32_t)b) ? 1u : 0u; break; // SLT
                    case 3: res = (a < b) ? 1u : 0u; break; // SLTU
                    case 4: res = a ^ b; break; // XOR
                    case 5: {
                        if (funct7 == 0x20) res = (uint32_t)((int32_t)a >> (b & 0x1F)); // SRA
                        else res = a >> (b & 0x1F); // SRL
                        break;
                    }
                    case 6: res = a | b; break; // OR
                    case 7: res = a & b; break; // AND
                    default: break;
                }
                write_rd(res);
                break;
            }
            case 0x73: { // SYSTEM: ECALL/EBREAK
                // Treat 0x00000073 as ECALL; exit and print a0
                // Many CO RISC-V tests use ECALL to terminate with a0
                cout << (int32_t)regs[10] << "\n";
                return 0;
            }
            default: {
                // Unsupported opcode; stop to avoid infinite loop
                cout << (int32_t)regs[10] << "\n";
                return 0;
            }
        }
        pc = next_pc;
        regs[0] = 0; // x0 is always 0
    }
    // Fallback if no ECALL encountered
    cout << (int32_t)regs[10] << "\n";
    return 0;
}
