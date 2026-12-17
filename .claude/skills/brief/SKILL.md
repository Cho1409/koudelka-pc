---
name: brief
description: Modelo de brief para delegar uma tarefa ao Codex, ao agy ou a uma sessão nova do Claude, e regra de qual agente escolher. Use sempre antes de delegar.
---

# Brief para delegar

Escolha o executor por `docs/regras/executores.md`:

- **Codex**: tarefa fechada e mecânica (código repetitivo, refactor, script, teste, traduções).
- **agy**: revisão visual de capturas/mosaicos; reserva se a cota do Claude ou do Codex acabou.
- **Sessão nova do Claude** (nível superior, nunca aninhada): tarefa grande que exige
  engenharia reversa ou decisões.

O brief vai **em inglês**, em até ~40 linhas, e não repete o CLAUDE.md: aponta para ele.

## Modelo

```markdown
# Task: <one line goal>

Repo: Cho1409/koudelka-pc, branch <new-branch> from main. Read CLAUDE.md
(or AGENTS.md / GEMINI.md) first: security rules apply (no game data, no
secrets, no personal paths; check git status and the diff before committing).

## Read only (do not edit)
- <file> — section "<heading>" (why it matters)

## Edit
- <file>: <what changes>

## Do not touch
- psxrecomp/ (framework fork), main branch, <other files>

## Tasks
1. ...
2. ...

## Verify
- <command>, log to a file, read the tail; expected: <result>

## Report
Write at most 12 lines to docs/reports/YYYY-MM-DD-<topic>.md: what changed
(files), verification result, open questions. Commit and push the branch.
Do not open a PR. Do not paste full logs anywhere.
```

## Depois

1. Leia só o relatório e o diff (`git diff main...<branch> --stat`, depois os arquivos que importam).
2. Brief ambíguo ou 2 falhas seguidas do executor: o Claude assume a tarefa.
3. Antes do PR: `git status`, diff e regras de segurança do CLAUDE.md.
