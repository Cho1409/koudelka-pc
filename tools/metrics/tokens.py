"""Registro de tokens por tarefa, para comparar antes e depois das regras de economia.

  python tools/metrics/tokens.py add <tarefa> <agente> <total> [--in N --out N --notes TXT]
  python tools/metrics/tokens.py transcript <tarefa> <arquivo.jsonl> [--agent claude] [--notes TXT]
  python tools/metrics/tokens.py summary [--since AAAA-MM-DD]

`transcript` soma o campo usage das respostas de uma sessão do Claude Code
(arquivos .jsonl em ~/.claude/projects/<projeto>/). Grava em tools/metrics/tokens.csv.
"""
import argparse, csv, datetime, json, sys
from collections import defaultdict
from pathlib import Path

CSV = Path(__file__).with_name("tokens.csv")
FIELDS = ["date", "task", "agent", "input_tokens", "output_tokens", "cache_read_tokens",
          "cache_write_tokens", "total_tokens", "notes"]


def append(row):
    row = {k: ("" if row.get(k) is None else row.get(k, "")) for k in FIELDS}
    row["date"] = row["date"] or datetime.date.today().isoformat()
    with CSV.open("a", newline="", encoding="utf-8") as f:
        csv.DictWriter(f, FIELDS).writerow(row)
    print(f"{row['date']} {row['task']} ({row['agent']}): {row['total_tokens']} tokens")


def from_transcript(path):
    tot = defaultdict(int)
    seen = set()
    for line in Path(path).read_text(encoding="utf-8", errors="replace").splitlines():
        try:
            msg = json.loads(line).get("message") or {}
        except (json.JSONDecodeError, AttributeError):
            continue
        usage = msg.get("usage") if isinstance(msg, dict) else None
        if not usage or msg.get("id") in seen:  # a mesma resposta pode aparecer em várias linhas
            continue
        seen.add(msg.get("id"))
        tot["input_tokens"] += usage.get("input_tokens", 0)
        tot["output_tokens"] += usage.get("output_tokens", 0)
        tot["cache_read_tokens"] += usage.get("cache_read_input_tokens", 0)
        tot["cache_write_tokens"] += usage.get("cache_creation_input_tokens", 0)
    tot["total_tokens"] = sum(tot.values())
    return tot


def summary(since):
    rows = list(csv.DictReader(CSV.open(encoding="utf-8")))
    groups = {"antes": [], "depois": []} if since else {"todas": rows}
    if since:
        for r in rows:
            groups["depois" if r["date"] >= since else "antes"].append(r)
    for name, rs in groups.items():
        totals = [int(r["total_tokens"] or 0) for r in rs]
        avg = sum(totals) / len(totals) if totals else 0
        print(f"{name}: {len(rs)} tarefas, {sum(totals):,} tokens, média {avg:,.0f} por tarefa")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    a = sub.add_parser("add")
    a.add_argument("task"); a.add_argument("agent"); a.add_argument("total", type=int)
    a.add_argument("--in", dest="inp", type=int, default=None); a.add_argument("--out", type=int, default=None)
    a.add_argument("--notes", default="")
    t = sub.add_parser("transcript")
    t.add_argument("task"); t.add_argument("jsonl"); t.add_argument("--agent", default="claude")
    t.add_argument("--notes", default="")
    s = sub.add_parser("summary")
    s.add_argument("--since", help="data da mudança (ex.: 2026-12-17) para comparar antes e depois")
    args = p.parse_args()
    if args.cmd == "add":
        append(dict(task=args.task, agent=args.agent, total_tokens=args.total,
                    input_tokens=args.inp, output_tokens=args.out, notes=args.notes))
    elif args.cmd == "transcript":
        append(dict(task=args.task, agent=args.agent, notes=args.notes, **from_transcript(args.jsonl)))
    else:
        summary(args.since)


if __name__ == "__main__":
    sys.exit(main())
