#include "cpu_common.h"
/* 每个阶段通过 CPU 结构体中的暂存值传递数据。请补全以下六个阶段。 */
void fetch(CPU *cpu)
{
    uint64_t byte0 = read_mem(cpu, cpu->pc, 1);
    if (cpu->stat != AOK) return;
    cpu->icode = (int)(byte0 >> 4);
    cpu->ifun = (int)(byte0 & 15);
    cpu->rA = RNONE;
    cpu->rB = RNONE;
    cpu->valC = 0;
    cpu->valP = cpu->pc + 1;
    if (cpu->icode > I_POPQ) {
        cpu->stat = INS;
        return;
    }
    if (cpu->icode == I_HALT) {
        cpu->stat = HLT;
        return;
    }
    int need_regids = cpu->icode == I_RRMOVQ || cpu->icode == I_IRMOVQ ||
                      cpu->icode == I_RMMOVQ || cpu->icode == I_MRMOVQ ||
                      cpu->icode == I_ALU || cpu->icode == I_PUSHQ ||
                      cpu->icode == I_POPQ;
    if (need_regids) {
        uint64_t byte1 = read_mem(cpu, cpu->pc + 1, 1);
        if (cpu->stat != AOK) return;
        cpu->rA = (int)(byte1 >> 4);
        cpu->rB = (int)(byte1 & 15);
        cpu->valP = cpu->pc + 2;
    }
    int need_valC = cpu->icode == I_IRMOVQ || cpu->icode == I_RMMOVQ ||
                    cpu->icode == I_MRMOVQ || cpu->icode == I_JMP ||
                    cpu->icode == I_CALL;
    if (need_valC) {
        uint64_t valC = read_mem(cpu, cpu->valP, 8);
        if (cpu->stat != AOK) return;
        cpu->valC = valC;
        cpu->valP += 8;
    }
}

void decode(CPU *cpu)
{
    int srcA = RNONE;
    int srcB = RNONE;
    switch (cpu->icode) {
    case I_RRMOVQ:              /* 包含 rrmovq 和 cmovXX */
    case I_RMMOVQ:
    case I_ALU:
    case I_PUSHQ:
        srcA = cpu->rA;
        break;
    case I_POPQ:
    case I_RET:
        srcA = RSP;
        break;
    default:
        srcA = RNONE;
        break;
    }
    switch (cpu->icode) {
    case I_RMMOVQ:
    case I_MRMOVQ:
    case I_ALU:
        srcB = cpu->rB;
        break;
    case I_PUSHQ:
    case I_POPQ:
    case I_CALL:
    case I_RET:
        srcB = RSP;
        break;
    default:
        srcB = RNONE;
        break;
    }
    cpu->valA = srcA == RNONE ? 0 : cpu->reg[srcA];
    cpu->valB = srcB == RNONE ? 0 : cpu->reg[srcB];
}

void execute(CPU *cpu)
{
    uint64_t aluA = 0, aluB = 0;
    switch (cpu->icode) {
    case I_RRMOVQ:
        aluA = cpu->valA;
        break;
    case I_ALU:
        aluA = cpu->valA;
        aluB = cpu->valB;
        break;
    case I_IRMOVQ:
        aluA = cpu->valC;
        break;
    case I_RMMOVQ:
    case I_MRMOVQ:
        aluA = cpu->valC;
        aluB = cpu->valB;
        break;
    case I_PUSHQ:
    case I_CALL:
        aluA = (uint64_t)-8;
        aluB = cpu->valB;
        break;
    case I_POPQ:
    case I_RET:
        aluA = 8;
        aluB = cpu->valB;
        break;
    default:
        break;
    }

    if (cpu->icode == I_ALU) {
        switch (cpu->ifun) {
        case 0:
            cpu->valE = aluB + aluA;
            cpu->of = (int)((~(aluA ^ aluB) & (aluA ^ cpu->valE)) >> 63);
            break;
        case 1:
            cpu->valE = aluB - aluA;
            cpu->of = (int)(((aluA ^ aluB) & (aluB ^ cpu->valE)) >> 63);
            break;
        case 2:
            cpu->valE = aluB & aluA;
            cpu->of = 0;
            break;
        case 3:
            cpu->valE = aluB ^ aluA;
            cpu->of = 0;
            break;
        default:
            cpu->valE = 0;
            cpu->of = 0;
            break;
        }
        cpu->zf = (cpu->valE == 0);
        cpu->sf = (int)(cpu->valE >> 63);
    } else {
        cpu->valE = aluB + aluA;
    }

    cpu->cnd = (cpu->icode == I_RRMOVQ || cpu->icode == I_JMP)
                   ? check_cond(cpu, cpu->ifun)
                   : 0;
}

void memory_stage(CPU *cpu)
{
    cpu->valM = 0;

    switch (cpu->icode) {
    case I_RMMOVQ:
    case I_PUSHQ:
        write_mem(cpu, cpu->valE, 8, cpu->valA);
        break;
    case I_CALL:
        write_mem(cpu, cpu->valE, 8, cpu->valP);
        break;
    case I_MRMOVQ:
        cpu->valM = read_mem(cpu, cpu->valE, 8);
        break;
    case I_POPQ:
    case I_RET:
        cpu->valM = read_mem(cpu, cpu->valA, 8);
        break;
    default:
        break;
    }
}

void write_back(CPU *cpu)
{
    int dstE = RNONE;
    int dstM = RNONE;

    switch (cpu->icode) {
    case I_RRMOVQ:
        if (cpu->cnd) dstE = cpu->rB;
        break;
    case I_IRMOVQ:
    case I_ALU:
        dstE = cpu->rB;
        break;
    case I_PUSHQ:
    case I_POPQ:
    case I_CALL:
    case I_RET:
        dstE = RSP;
        break;
    default:
        break;
    }

    switch (cpu->icode) {
    case I_MRMOVQ:
        dstM = cpu->rA;
        break;
    case I_POPQ:
        dstM = cpu->rA;
        break;
    default:
        break;
    }

    if (dstE != RNONE)
        cpu->reg[dstE] = cpu->valE;
    if (dstM != RNONE)
        cpu->reg[dstM] = cpu->valM;
}

void update_pc(CPU *cpu)
{
    cpu->pc = cpu->valP;

    if (cpu->icode == I_CALL || (cpu->icode == I_JMP && cpu->cnd))
        cpu->pc = cpu->valC;
    else if (cpu->icode == I_RET)
        cpu->pc = cpu->valM;
}
