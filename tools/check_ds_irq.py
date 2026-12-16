"""Static check for GameYob BlocksDS ARM9, not proof of runtime IRQ safety.

Recognizes direct branches and PC-relative r0 literal queue parameters in this
GCC output. No arbitrary indirect targets, jump-table/dataflow or path-feasibility
analysis. Treat all queued callbacks as IRQ roots, including nested enqueues.
"""
import argparse
from collections import defaultdict, deque
import hashlib
from pathlib import Path
import re
import subprocess

# Use the Wonderful toolchain via PATH or pass its bin directory with --bin.
BAD = {"redrawMenu()", "redrawCheatMenu()", "redrawKeyConfigChooser()", "checkBorder()"}
SINKS = {
    "UI": re.compile(r"(?:redraw|checkBorder|textPrint|clearConsole|iprintf|consoleFlush|printLog)"),
    "stdio": re.compile(r"(?:[vsnf]*printf|puts|putchar|f(?:open|close|puts|getc|read|write|seek|tell|flush|putc)|__d_vfprintf)$"),
    "TLS": re.compile(r"(?:__aeabi_read_tp|__tls)$"),
}
BRANCH = re.compile(r"b(?:l|lx|x)?(?:eq|ne|cs|cc|mi|pl|vs|vc|hi|ls|ge|lt|gt|le|al|hs|lo)?(?:\.[nw])?$")
INSN = re.compile(r"^\s*([0-9a-f]+):\s+[0-9a-f]{4}(?: ?[0-9a-f]{4})?\s+([.\w]+)\s*(.*)$")


def audit(elf, bindir, expect_baseline, queue_name):
    def run(tool, *args):
        exe = "arm-none-eabi-" + tool
        return subprocess.check_output([bindir / exe if bindir else exe,
                                        *args, elf], encoding="utf-8", errors="replace")

    print(elf, hashlib.sha256(elf.read_bytes()).hexdigest())
    symbols = {name: int(addr, 16) for addr, name in re.findall(
        r"^([0-9a-f]+) [TtWw] (.+)$", run("nm", "-nC"), re.M)}
    irq = symbols["vblankHandler()"]
    queue = symbols[queue_name]
    names, words, sites = {}, {}, []
    calls, indirect = defaultdict(set), defaultdict(list)
    owner = literal = None
    for line in run("objdump", "-dC").splitlines():
        label = re.match(r"^([0-9a-f]+) <(.+)>:$", line)
        if label:
            owner = int(label[1], 16)
            names[owner] = label[2]
            literal = None
            continue
        match = INSN.match(line)
        if owner is None or not match:
            continue
        addr, op, operands = match.groups()
        pc = int(addr, 16)
        if op == ".word":
            words[pc] = int(operands.split()[0], 16)
        elif BRANCH.fullmatch(op):
            direct = re.match(r"([a-f0-9]+) <", operands)
            if direct:
                dst = int(direct[1], 16)
                if dst != owner:
                    calls[owner].add(dst)
                if dst == queue and owner != queue:
                    sites.append((owner, pc, literal))
            elif not operands.startswith("lr"):
                indirect[owner].append((pc, op, operands))
            if op in ("bl", "blx", "b"):
                literal = None
        elif operands.startswith("r0,") and not op.startswith(("str", "cmp", "tst")):
            ref = re.match(r"r0, \[pc[^\]]*\]\s+@\s+\(?([a-f0-9]+) <", operands)
            literal = int(ref[1], 16) if op == "ldr" and ref else None
        elif op.startswith(("pop", "ldm")) and re.search(r"\br0\b", operands):
            literal = None

    problems = []
    roots = {irq, symbols["clockUpdater()"], symbols["hblankHandler()"],
             symbols["vcountHandler()"], symbols["fifoValue32Handler(unsigned long, void*)"]}
    for caller, pc, literal in sites:
        dst = words.get(literal, 0) & ~1
        print(f"enqueue {pc:08x} {names[caller]} -> {names.get(dst, 'UNRESOLVED')}")
        if dst not in names:
            problems.append(f"unresolved callback at {pc:08x}")
        else:
            roots.add(dst)
    dispatch = [pc for pc, op, _ in indirect[irq] if op.startswith("blx")]
    if not sites or queue not in names or irq not in names or not dispatch:
        problems.append("missing expected queue, handler, registration or dispatch")
    print("IRQ register calls:", " ".join(f"{pc:08x}" for pc in dispatch))
    hits = set()
    verified_baseline = set()
    for root in sorted(roots):
        todo = deque([(root, [root])])
        seen = {root}
        found = {}
        while todo:
            node, path = todo.popleft()
            for category, pattern in SINKS.items():
                if pattern.match(names[node]) and category not in found:
                    found[category] = " -> ".join(names[p] for p in path)
                    hits.add(category)
            for nxt in sorted(calls[node]):
                if nxt in names and nxt not in seen:
                    todo.append((nxt, path + [nxt]))
                    seen.add(nxt)
        print(f"root {names[root]}: {len(seen)} symbols; register branches={sum(len(indirect[n]) for n in seen)}")
        if len(found) == len(SINKS):
            verified_baseline.add(names[root])
        if not expect_baseline and {"consoleInit", "consoleInitEx", "consoleDemoInit"} & {names[n] for n in seen}:
            problems.append(f"console setup reachable from {names[root]}")
        if not found:
            for node in sorted(seen):
                for addr, op, operand in indirect[node]:
                    print(f"  register branch: {names[node]} {addr:08x} {op} {operand}")
        for category, path in found.items():
            print(f"  {category}: {path}")
    print("Static only: direct branch graph + r0 literal enqueues; excludes arbitrary indirect calls and path feasibility.")
    if expect_baseline:
        missing = BAD - verified_baseline
        if missing or hits != set(SINKS):
            problems.append(f"baseline control failed: missing={missing} hits={hits}")
    elif hits:
        problems.append(f"IRQ-reachable sink categories: {sorted(hits)}")
    for problem in problems:
        print("FAIL:", problem)
    if not problems:
        print("BASELINE DETECTED" if expect_baseline else "STATIC CHECK PASS")
    return int(bool(problems))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("elf", type=Path)
    parser.add_argument("--bin", type=Path, help="directory containing arm-none-eabi-nm and objdump")
    parser.add_argument("--queue", default="doAtVBlank(void (*)())")
    parser.add_argument("--expect-baseline", action="store_true")
    args = parser.parse_args()
    raise SystemExit(audit(args.elf, args.bin, args.expect_baseline, args.queue))
