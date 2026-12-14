"""Static helpers over a RAM dump (from ram.py dump).
xref.py RAM.bin ADDR [ADDR...] [--range lo hi]  -> instructions that build ADDR (lui+addiu/ori/load/store)
xref.py RAM.bin dis START COUNT                 -> disassemble"""
import struct, sys, os
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', '..', 'psxrecomp', 'tools'))
from disasm_helper import dis

ram = open(sys.argv[1], 'rb').read()


def word(a):
    return struct.unpack_from('<I', ram, a & 0x1FFFFF)[0]


def disr(a, n):
    for i in range(n):
        pc = a + 4 * i
        print('%08X  %08X  %s' % (pc, word(pc), dis(pc, word(pc))))


def xrefs(targets, lo=0x80010000, hi=0x80100000, slack=0):
    hits = []
    hi_by_reg = {}
    for pc in range(lo, hi, 4):
        w = word(pc)
        op = w >> 26; rs = (w >> 21) & 31; rt = (w >> 16) & 31
        imm = w & 0xFFFF; simm = imm - 0x10000 if imm & 0x8000 else imm
        if op == 15:
            hi_by_reg[rt] = (imm << 16, pc)
            continue
        if rs in hi_by_reg and pc - hi_by_reg[rs][1] < 64:
            base = hi_by_reg[rs][0]
            if op in (9, 13, 32, 33, 34, 35, 36, 37, 38, 40, 41, 42, 43, 46):
                full = (base | imm) if op == 13 else (base + simm) & 0xFFFFFFFF
                for t in targets:
                    if t - slack <= full <= t + slack:
                        hits.append((pc, full, dis(pc, w)))
    return hits


if sys.argv[2] == 'dis':
    disr(int(sys.argv[3], 16), int(sys.argv[4], 0))
else:
    args = sys.argv[2:]
    lo, hi = 0x80010000, 0x80100000
    if '--range' in args:
        k = args.index('--range'); lo = int(args[k + 1], 16); hi = int(args[k + 2], 16); args = args[:k]
    slack = 0
    if '--slack' in args:
        k = args.index('--slack'); slack = int(args[k + 1], 0); args = args[:k] + args[k + 2:]
    for pc, full, d in xrefs([int(a, 16) for a in args], lo, hi, slack):
        print('%08X  ->%08X  %s' % (pc, full, d))
