"""Texture handles that sit in a register (TEX.B, TEX with URc) instead of a fixed constant word.

A separately bound texture and sampler are two constant words the program ORs together: the texture's index in the low
20 bits, the sampler's above. The texture's word may be picked at run time (a material index). This finds, by data flow
over the registers, which words can reach each texture instruction. A single texture word becomes one combined image
sampler of those two slots; an index becomes an array of them over the texture slots from the first one reachable, and
the registers on the way carry the word's byte address, which the instruction turns into the array index."""

import re
from dataclasses import dataclass, field

from program import Insn

from glsl.common import PT, RZ, URZ, Unsupported, reg

# Bank 2 of the graphics stages: 32 combined handles, 128 separate textures, separate samplers (8 bytes each)
GRAPHICS = (2, (0x168, 0x568), (0x568, 0x968))
WRITE = re.compile(r"\b(u?r)(\d+) = ")
OR = {252: "ab", 250: "ac", 238: "bc"}


@dataclass(frozen=True)
class Val:
    """What a register may hold: texture words as (byte address or lowest one, indexed), sampler words, and for an
    address still being computed its known lowest value."""

    tex: frozenset = frozenset()
    samp: frozenset = frozenset()
    addr: int | None = None
    via: frozenset = frozenset()  # pcs of the instructions that made it

    def __or__(self, o: "Val") -> "Val":
        return Val(self.tex | o.tex, self.samp | o.samp, self.addr if self.addr == o.addr else None, self.via | o.via)


@dataclass
class Handles:
    bank: int = 2
    at: dict[int, Val] = field(default_factory=dict)  # pc of a texture instruction -> its handle
    carry: dict[int, str] = field(default_factory=dict)  # pc of an instruction on an indexed handle's way -> what it makes

    def key(self, pc: int) -> tuple:
        """(bank, word, sampler word, array length or 0) of the texture instruction at pc."""
        v = self.at[pc]
        samp = next(iter(v.samp))
        if len(v.tex) == 1 and not next(iter(v.tex))[1]:
            return self.bank, next(iter(v.tex))[0] // 4, samp // 4, 0
        low = min(a for a, _ in v.tex)
        return self.bank, low // 4, samp // 4, (self.end - low) // 8

    end: int = 0


def in_register(i: Insn) -> bool:
    return i.op in ("TEX", "TLD", "TLD4", "TXD", "TMML", "TXQ") and not i.has("bank5")


def handle_reg(i: Insn) -> tuple[str, int]:
    """The register of the handle: URc, else the first of group 1 (Rb), or of group 0 for TXD (Mesa NAK
    nak_nir_lower_tex.c); the scalar form packs coordinates first (tex_regs)."""
    if i.has("URc"):
        return "ur", i.v("URc")
    return "r", i.v("Ra") if i.op in ("TXD", "TXQ", "TMML") else i.v("Rb")


def const_word(i: Insn) -> tuple[int, int] | None:
    for k, iv in i.f.items():
        if k.startswith("ConstBankAddress"):
            bank, a = (v for _, v in iv.slot_values)
            return bank, a if i.op in ("LDC", "ULDC") else a * 4
    return None


def trace(insns: list[Insn], writes: dict[int, set], succ: dict[int, list[int]], areas: tuple) -> Handles:
    """writes: pc -> the registers it writes; succ: index -> the indices that may follow it; areas as GRAPHICS."""
    bank, (tex0, tex1), (samp0, samp1) = areas
    out = Handles(bank, end=tex1)

    def load(a: int, indexed: bool, pc: int) -> Val | None:
        if tex0 <= a < tex1 or (indexed and a < tex0):
            return Val(tex=frozenset({(max(a, tex0), indexed)}), via=frozenset({pc}))
        return Val(samp=frozenset({a}), via=frozenset({pc})) if samp0 <= a < samp1 and not indexed else None

    def operand(i: Insn, slot: str, st: dict) -> Val | None:
        for kind, name in (("r", f"R{slot}"), ("ur", f"UR{slot}")):
            if i.has(name):
                return st.get((kind, i.v(name)))
        c = const_word(i)
        return load(c[1], False, i.pc) if c and c[0] == bank and not i.has(f"S{slot}") else None

    def made(i: Insn, st: dict) -> Val | None:
        c = const_word(i)
        if i.op in ("LDC", "ULDC"):
            if not c or c[0] != bank or i.sym("sz") not in ("32", ""):
                return None
            name = ("ur", "URa") if i.op == "ULDC" else ("r", "Ra")
            n = i.v(name[1], URZ if i.op == "ULDC" else RZ)
            if n == (URZ if i.op == "ULDC" else RZ):
                return load(c[1], False, i.pc)
            at = st.get((name[0], n))
            return load(c[1] + (at.addr if at and at.addr else 0), True, i.pc)
        if i.op in ("MOV", "UMOV") or (i.op == "IMAD" and i.v("Ra", RZ) == RZ and i.v("Rb", RZ) == RZ and not i.has("Sb")):
            v = operand(i, "c" if i.op == "IMAD" else "b", st)
            return v and Val(v.tex, v.samp, v.addr, v.via | {i.pc})
        if i.op in ("LOP3", "ULOP3") and i.v("imm8") in OR:
            a, b = (operand(i, s, st) for s in OR[i.v("imm8")])
            return Val(a.tex | b.tex, a.samp | b.samp, None, a.via | b.via | {i.pc}) if a and b else None
        if i.op in ("LEA", "ULEA") and i.has("Sb") and i.v("scaleU5") == 3 and i.sym("hilo") == "LO":
            return Val(addr=i.v("Sb"))
        return None

    states: list[dict | None] = [None] * len(insns)
    states[0] = {}
    work = [0]
    while work:
        k = work.pop()
        while True:
            i, st = insns[k], dict(states[k])
            v = made(i, st)
            guarded = i.v("Pg", PT) != PT or bool(i.v("Pg@not", 0)) or i.v("UPg", PT) != PT
            dst = ("ur", i.v("URd")) if i.has("URd") else ("r", i.v("Rd", RZ))
            for w in writes[i.pc]:
                old = st.pop(w, None)
                if w == dst and v:
                    st[w] = v | old if guarded and old and (old.tex or old.samp) else v
            nxt = []
            for s in succ[k]:
                if s >= len(insns):
                    continue
                if states[s] is None:
                    states[s] = st
                    nxt.append(s)
                    continue
                merged = dict(states[s])
                for w, x in st.items():
                    merged[w] = merged[w] | x if w in merged else x
                if merged != states[s]:
                    states[s] = merged
                    nxt.append(s)
            if not nxt:
                break
            k, *rest = nxt
            work += rest
    by_pc = {i.pc: i for i in insns}
    for k, i in enumerate(insns):
        if not in_register(i) or states[k] is None:
            continue
        v = states[k].get(handle_reg(i))
        if not v or not v.tex or len(v.samp) > 1:
            raise Unsupported(f"{i.cls}: handle from {v}")
        if not v.samp:
            if i.op not in ("TLD", "TXQ"):
                raise Unsupported(f"{i.cls}: handle without a sampler")
            v = Val(v.tex, frozenset({-4}), None, v.via)
        out.at[i.pc] = v
        if out.key(i.pc)[3]:
            for pc in v.via:
                out.carry[pc] = carried(by_pc[pc], states[insns.index(by_pc[pc])], operand, bank, tex0, tex1)
    return out


def carried(i: Insn, st: dict, operand, bank: int, tex0: int, tex1: int) -> str:
    """The byte address of the texture's word, in place of the handle instruction i makes ("" for a sampler's)."""
    c = const_word(i)
    if i.op in ("LDC", "ULDC"):
        name, zero, pre = ("URa", URZ, "ur") if i.op == "ULDC" else ("Ra", RZ, "r")
        n = i.v(name, zero)
        if n == zero:
            return f"{c[1]:#x}u" if tex0 <= c[1] < tex1 else "0u"
        return f"({pre}{n} + {c[1]:#x}u)"
    slots = OR[i.v("imm8")] if i.op in ("LOP3", "ULOP3") else "c" if i.op == "IMAD" else "b"
    for s in slots:
        v = operand(i, s, st)
        if v and v.tex:
            for pre, name in (("r", f"R{s}"), ("ur", f"UR{s}")):
                if i.has(name):
                    return reg(i.v(name)) if pre == "r" else f"ur{i.v(name)}"
            return f"{c[1]:#x}u"
    return "0u"


def flow_succ(insns: list[Insn], targets: set[int]) -> dict[int, list[int]]:
    index = {i.pc: k for k, i in enumerate(insns)}
    back = [index[i.pc] + 1 for i in insns if i.op == "CALL"]
    out = {}
    for k, i in enumerate(insns):
        guarded = i.v("Pg", PT) != PT or bool(i.v("Pg@not", 0)) or i.v("UPg", PT) != PT or i.v("Pp", PT) != PT
        if i.op in ("BRA", "CALL"):
            to = index.get(i.pc + 16 + 4 * i.sv("sImm" if i.op == "BRA" else "Sa"), len(insns))
            out[k] = [k + 1, to] if guarded or i.op == "CALL" else [to]
        elif i.op == "RET":
            out[k] = back + ([k + 1] if guarded else [])
        elif i.op in ("BRX", "BRXU"):
            out[k] = [index[t] for t in targets if t in index]
        elif i.op == "EXIT" and not guarded:
            out[k] = []
        else:
            out[k] = [k + 1]
    return out
