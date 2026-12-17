# Koudelka PC — notes for Codex

You execute closed briefs written by Claude (see `.claude/skills/brief/SKILL.md`).
Project rules, layout, build and tests live in `CLAUDE.md` (Portuguese): read
its "Regras", "Build" and "Testes" sections first. Your role and when to hand a
task back: `docs/regras/executores.md`.

Codex-specific:

- Work only on the branch named in the brief, created from `main`. Never push to
  `main`, never open a PR, never touch `psxrecomp/` (framework fork).
- Public repo: before each commit run `git status` and `git diff --stat`; never
  commit game data (discs, BIOS, `SLUS_*`, extracted files, generated C,
  `build/`, saves), secrets, e-mail addresses or paths with a Windows user name
  (use `$env:USERPROFILE`). `python tools/ci/check_repo.py --untracked` checks this.
- New launcher UI text goes in English inside `T()` with a line in
  `tools/launcher/src/lang.cpp` (PT-BR, ja, ru, zh-CN); `tools/ci/check_i18n.py` checks it.
- Send build and test output to a log file; report only the result.
- Finish with a report of at most 12 lines in `docs/reports/YYYY-MM-DD-<topic>.md`.
- Same failure twice in a row, or a brief that forces a choice it does not cover:
  stop and say so in the report instead of guessing.
- Issue triage: follow `.claude/skills/triagem-issue/SKILL.md`.
