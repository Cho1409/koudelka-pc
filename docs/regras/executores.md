# Executores: Claude, Codex e agy

Codex e agy rodam no PC do Adso (Atena) e estão ligados ao Claude. Toda
delegação usa a skill `brief` (`.claude/skills/brief/SKILL.md`).

## Papéis

| Agente | Faz | Não faz |
|---|---|---|
| **Claude** (coordena) | Planeja, faz engenharia reversa, toma decisões técnicas, escreve briefs curtos, revisa diffs e relatórios, abre PRs | Edição mecânica grande (muitos arquivos iguais, renomeações em massa, código repetitivo) |
| **Codex** (executa) | Briefs fechados: código repetitivo, refactors, scripts, testes, traduções em `lang.cpp`, triagem de issues | Decisões de arquitetura, mudanças no fork do psxrecomp, PRs sem revisão do Claude |
| **agy** (revisa e reserva) | Revisão visual de capturas e mosaicos (launcher, quadros de teste); reserva quando a cota do Claude ou do Codex acaba | Commits sem revisão; publicar quadros do jogo |

## Fluxo

1. Claude escreve o brief (skill `brief`) e escolhe o executor pela tabela.
2. O executor trabalha numa branch própria e grava o relatório de até 12 linhas
   em `docs/reports/AAAA-MM-DD-<assunto>.md`.
3. Claude lê só o relatório e o diff (`git diff main...<branch> --stat` e depois
   os arquivos que importam), confere `git status` e as regras de segurança do
   CLAUDE.md e só então faz commit ou PR.

## Quando voltar para o Claude

- O brief ficou ambíguo (o executor teve de escolher algo que muda o resultado).
- O executor falhou 2 vezes seguidas no mesmo ponto.
- Apareceu algo de engenharia reversa, de segurança ou uma decisão do Adso.
