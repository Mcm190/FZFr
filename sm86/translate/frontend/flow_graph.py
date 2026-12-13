"""Structured control flow for any reducible branch graph: what flow.py calls when the branches do not nest.

Why: the fallback, a loop around `switch (pc)`, is one phi per register and case to a driver. A FAST Fusion simulation
program with 469 cases took RADV's compiler more than 18 GB and never finished (13/12/2026).

How: Norman Ramsey, "Beyond Relooper: Recursive Translation of Unstructured Control Flow to Structured Control Flow"
(ICFP 2022). The dominator tree is walked; a block several jumps reach is put after a construct that the jumps leave,
a loop header opens a loop, and a block past a loop's end is put after the loop (so invocations meet again there).
GLSL has no labelled break: a jump that leaves more than one construct names its label in `br` and each construct passes
it on. Constructs nobody has to break out of are not written at all, so an if / else stays an if / else.

The result is run against the branch graph on pseudo-random branch outcomes (flow_sim) before it is used.
"""

import sys

import flow_sim

SEEDS = 12
END = -1  # the program's end


class Irreducible(Exception):
    """A loop with two entries."""


class Graph:
    """The basic blocks of a program: first statement -> (end, branch or None, successors)."""

    def __init__(self, stmts: list[str], branches: dict[int, tuple[int, str | None]]):
        n = len(stmts)
        heads = {0} | {t for t, _ in branches.values() if t < n} | {k + 1 for k in branches if k + 1 < n}
        heads |= {k + 1 for k, s in enumerate(stmts) if s.strip() == "return;" and k + 1 < n}
        order = sorted(heads)
        self.blocks: dict[int, tuple[int, int | None, tuple[int, ...]]] = {}
        for h, e in zip(order, [*order[1:], n]):
            last, nxt = e - 1, e if e < n else END
            if last in branches:
                t, c = branches[last]
                t = t if t < n else END
                self.blocks[h] = (last, last, (t,) if c is None or t == nxt else (t, nxt))
            else:
                self.blocks[h] = (e, None, () if stmts[last].strip() == "return;" else (nxt,))
        self._order()
        self._dominators()
        self._loops()

    def succ(self, b: int) -> tuple[int, ...]:
        return tuple(s for s in self.blocks[b][2] if s != END)

    def _order(self) -> None:
        seen, post, stack = {0}, [], [(0, iter(self.succ(0)))]
        while stack:
            b, it = stack[-1]
            for s in it:
                if s not in seen:
                    seen.add(s)
                    stack.append((s, iter(self.succ(s))))
                    break
            else:
                post.append(b)
                stack.pop()
        self.order = post[::-1]
        self.rpo = {b: k for k, b in enumerate(self.order)}
        self.pred: dict[int, list[int]] = {b: [] for b in self.order}
        for b in self.order:
            for s in self.succ(b):
                self.pred[s].append(b)

    def _dominators(self) -> None:
        idom = {0: 0}
        changed = True
        while changed:
            changed = False
            for b in self.order[1:]:
                new = None
                for p in self.pred[b]:
                    if p not in idom:
                        continue
                    while new is not None and p != new:
                        while self.rpo[p] > self.rpo[new]:
                            p = idom[p]
                        while self.rpo[new] > self.rpo[p]:
                            new = idom[new]
                    new = p
                if idom.get(b) != new:
                    idom[b], changed = new, True
        self.idom = idom

    def dominates(self, a: int, b: int) -> bool:
        while self.rpo[b] > self.rpo[a]:
            b = self.idom[b]
        return a == b

    def _loops(self) -> None:
        self.loops: dict[int, set[int]] = {}  # header -> its blocks
        for b in self.order:
            for h in self.succ(b):
                if self.rpo[h] > self.rpo[b]:
                    continue
                if not self.dominates(h, b):
                    raise Irreducible
                body, work = self.loops.setdefault(h, {h}), [b]
                while work:
                    x = work.pop()
                    if x not in body:
                        body.add(x)
                        work += self.pred[x]


def _tree(g: Graph) -> list[tuple]:
    """("st", k), ("if", k, then, other), ("block", label, body), ("loop", label, body), ("br", label), ("end",).
    A block's label is where the jumps that leave it go, a loop's is its header."""
    after: dict[int, list[int]] = {b: [] for b in g.order}  # header -> the blocks put after its loop
    inside: dict[int, list[int]] = {b: [] for b in g.order}  # block -> the blocks put after it
    placed: set[int] = set()
    for b in g.order[1:]:
        p = g.idom[b]
        left = [h for h, body in g.loops.items() if p in body and b not in body]
        forward = [q for q in g.pred[b] if g.rpo[q] < g.rpo[b]]
        if left:
            after[min(left, key=lambda h: -len(g.loops[h]))].append(b)
            placed.add(b)
        elif len(forward) > 1:
            inside[p].append(b)
            placed.add(b)

    def jump(src: int, dst: int) -> list[tuple]:
        if dst == END:
            return [("end",)]
        if g.rpo[dst] <= g.rpo[src] or dst in placed:
            return [("br", dst)]
        return tree(dst)

    def wrap(body: list[tuple], blocks: list[int]) -> list[tuple]:
        """body, then each of blocks (in order), each block jumped to by leaving a construct before it."""
        for b in sorted(blocks, key=g.rpo.__getitem__):
            body = [("block", b, body), *tree(b)]
        return body

    def own(b: int) -> list[tuple]:
        end, br, succ = g.blocks[b]
        out: list[tuple] = [("st", k) for k in range(b, end)]
        if len(succ) == 2:
            out.append(("if", br, jump(b, succ[0]), jump(b, succ[1])))
        elif succ:
            out += jump(b, succ[0])
        return out

    def tree(b: int) -> list[tuple]:
        body = wrap(own(b), inside[b])
        if b in g.loops:
            body = [("loop", b, body)]
        return wrap(body, after[b])

    return tree(0)


class _Writer:
    """The tree as statements: ("st", k), ("if", k, then, other), ("once", body), ("loop", body), ("break",),
    ("continue",), ("set", label), ("return",), ("is", label, body) for `if (br == label)`, ("any",) for
    `if (br != 0) break;` and ("not", label) for `if (br != label) break;`."""

    def __init__(self, tree: list[tuple]):
        self.ids: dict[int, int] = {}
        self.kept: set[int] = set()  # blocks somebody breaks out of
        self.cross: dict[tuple[str, int], set[int]] = {}  # construct -> labels of the jumps that leave it and go on
        self.named: set[int] = set()  # labels that `br` has held
        self._leaves(tree, None)
        self._seq(tree, None, [])  # twice: the first finds `named`
        self.out = self._seq(tree, None, [])

    def _leaves(self, seq: list[tuple], fall: int | None) -> set[int]:
        """The labels that jumps in seq go to by leaving the construct around it. fall: where its end goes by itself."""
        out: set[int] = set()
        for k, x in enumerate(seq):
            here = fall if k == len(seq) - 1 else None
            if x[0] == "br" and x[1] != here:
                out.add(x[1])
            elif x[0] == "if":
                out |= self._leaves(x[2], here) | self._leaves(x[3], here)
            elif x[0] == "block":
                e = self._leaves(x[2], x[1])
                if x[1] in e:
                    self.kept.add(x[1])
                    self.cross["block", x[1]] = e = e - {x[1]}
                out |= e
            elif x[0] == "loop":
                e = self.cross["loop", x[1]] = self._leaves(x[2], x[1]) - {x[1]}
                out |= e - {here}
        return out

    def _id(self, label: int) -> int:
        return self.ids.setdefault(label, len(self.ids) + 1)

    def _clear(self, label: int) -> list[tuple]:
        return [("set", 0)] if label in self.named else []

    def _hop(self, label: int, around: list) -> list[tuple]:
        """Out of the construct around, towards label; `br` is cleared when this arrives there."""
        if around[-1][1] != label:
            return [("break",)]
        return [*self._clear(label), ("continue",) if around[-1][0] == "loop" else ("break",)]

    def _seq(self, seq: list[tuple], fall: int | None, around: list) -> list[tuple]:
        out: list[tuple] = []
        for k, x in enumerate(seq):
            here = fall if k == len(seq) - 1 else None
            if x[0] == "st":
                out.append(x)
            elif x[0] == "end":
                out.append(("return",))
            elif x[0] == "if":
                out.append(("if", x[1], self._seq(x[2], here, around), self._seq(x[3], here, around)))
            elif x[0] == "br":
                if x[1] == here:
                    continue
                if around[-1][1] != x[1]:
                    passed = []
                    for c in reversed(around):
                        if c[1] == x[1]:
                            break
                        passed.append(c)
                    if any(c[0] == "block" or len(self.cross[c]) > 1 for c in passed):
                        self.named.add(x[1])
                        out.append(("set", self._id(x[1])))
                    out.append(("break",))
                else:
                    out.append(("continue",) if around[-1][0] == "loop" else ("break",))
            elif x[0] == "block" and x[1] not in self.kept:
                out += self._seq(x[2], x[1], around)
            else:
                c = (x[0], x[1])
                out.append(("once" if x[0] == "block" else "loop", self._seq(x[2], x[1], [*around, c])))
                out += self._passed_on(c, here, around)
        return out

    def _passed_on(self, c: tuple, here: int | None, around: list) -> list[tuple]:
        """After construct c: the jumps that left it on their way further out."""
        cross = self.cross[c]
        if c[0] == "loop" and len(cross) == 1:  # the only way out of the loop
            (label,) = cross
            return self._clear(label) if label == here else self._hop(label, around)
        out: list[tuple] = []
        rest = set(cross)
        if around and around[-1][1] in rest and around[-1][1] != here:
            rest.discard(around[-1][1])
            out.append(("is", self._id(around[-1][1]), self._hop(around[-1][1], around)))
        if c[0] == "block":
            return [*out, ("any",)] if rest else out
        if here in rest:
            if rest - {here}:
                out.append(("not", self._id(here)))
            out += self._clear(here)
        elif rest:
            out.append(("break",))
        return out


def _text(seq: list[tuple], stmts: list[str], conds: dict[int, str], pad: str) -> list[str]:
    out: list[str] = []
    inner = pad + "    "
    for x in seq:
        kind = x[0]
        if kind == "st":
            if stmts[x[1]]:
                out.append(pad + stmts[x[1]])
        elif kind == "if":
            then, other = _text(x[2], stmts, conds, inner), _text(x[3], stmts, conds, inner)
            if then:
                out += [f"{pad}if ({conds[x[1]]}) {{", *then, *([pad + "} else {", *other] if other else []), pad + "}"]
            elif other:
                out += [f"{pad}if (!({conds[x[1]]})) {{", *other, pad + "}"]
        elif kind == "once":
            out += [pad + "do {", *_text(x[1], stmts, conds, inner), pad + "} while (false);"]
        elif kind == "loop":
            out += [pad + "for (;;) {", inner + "if (++loops >= LOOP_CAP) return;"]
            out += [*_text(x[1], stmts, conds, inner), pad + "}"]
        elif kind == "set":
            out.append(f"{pad}br = {x[1]}u;")
        elif kind == "is":
            out += [f"{pad}if (br == {x[1]}u) {{", *_text(x[2], stmts, conds, inner), pad + "}"]
        elif kind == "any":
            out.append(pad + "if (br != 0u) break;")
        elif kind == "not":
            out.append(f"{pad}if (br != {x[1]}u) break;")
        else:
            out.append(f"{pad}{kind};")
    return out


def _run(seq: list[tuple], mk: list[str], nb: dict, seed: int) -> tuple[list[int], bool]:
    """The instructions the statements run, as flow_sim.run_original gives them for the graph; and whether the run was
    cut at STEPS."""
    r, st = flow_sim.Run(seed), {"br": 0, "steps": 0}

    def ex(nodes: list[tuple]) -> str:
        for x in nodes:
            if r.done or st["steps"] >= flow_sim.STEPS:
                return "return"
            st["steps"] += 1
            kind, how = x[0], ""
            if kind == "st":
                if mk[x[1]]:
                    r.stmt(mk[x[1]].rstrip(";"))
            elif kind == "if":
                how = ex(x[2] if r.ask(nb[x[1]][1]) else x[3])
            elif kind == "once":
                how = "return" if ex(x[1]) == "return" else ""
            elif kind == "loop":
                while (how := ex(x[1])) not in ("return", "break"):
                    st["steps"] += 1  # an empty loop ends too
                    if st["steps"] >= flow_sim.STEPS:
                        return "return"
                how = "" if how == "break" else how
            elif kind == "set":
                st["br"] = x[1]
            elif kind == "is":
                how = ex(x[2]) if st["br"] == x[1] else ""
            elif kind == "any":
                how = "break" if st["br"] else ""
            elif kind == "not":
                how = "break" if st["br"] != x[1] else ""
            else:
                how = kind
            if how:
                return how
        return ""

    ex(seq)
    return r.trace, st["steps"] >= flow_sim.STEPS


def structure(stmts: list[str], branches: dict[int, tuple[int, str | None]]) -> list[str] | None:
    """Lines of main's body, None when a loop has two entries or the result does not run as the graph does."""
    mk, nb = flow_sim.markers(stmts), flow_sim.named(branches)
    limit = sys.getrecursionlimit()
    sys.setrecursionlimit(max(limit, 20000))
    try:
        out = _Writer(_tree(Graph(stmts, branches))).out
        for seed in range(SEEDS):
            a, (b, cut) = flow_sim.run_original(mk, nb, seed), _run(out, mk, nb, seed)
            # a run cut at STEPS: both forms count their steps in their own way, so one ends before the other
            n = min(len(a), len(b)) if cut else None
            if a[:n] != b[:n]:
                return None
        conds = {k: c for k, (_, c) in branches.items() if c is not None}
        return ["        uint br = 0u;", *_text(out, stmts, conds, "        ")]  # indented as flow.py's: first_store.py
    except Irreducible:
        return None
    finally:
        sys.setrecursionlimit(limit)
