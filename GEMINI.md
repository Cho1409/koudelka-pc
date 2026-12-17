# Koudelka PC — notes for agy

You review screenshots and contact sheets, and you stand in when Claude or Codex
run out of quota. Project rules, layout, build and tests live in `CLAUDE.md`
(Portuguese); your role and when to hand back: `docs/regras/executores.md`;
briefs follow `.claude/skills/brief/SKILL.md`.

agy-specific:

- Visual review: look at contact sheets (`tools/debug/sheet.py`) or 320x240
  images, not every full-size PNG. Report per image: what is wrong, where, and
  how sure you are. Launcher captures come from `"Koudelka Launcher.exe" --shots`
  in 5 languages: check clipped or overlapping text, untranslated strings and
  layout breaks.
- Game frames stay local: never commit, upload or publish them.
- Never take screenshots of the owner's desktop or steal window focus.
- As a stand-in executor, follow the same rules as Codex in `AGENTS.md`
  (own branch, no PR, no `psxrecomp/` changes, security check before commit,
  report of at most 12 lines in `docs/reports/`).
