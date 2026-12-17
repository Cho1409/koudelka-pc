---
name: release
description: Lança uma versão do Koudelka PC (bump de VERSION, testes, package.py, notas, tag vX.Y.Z, zip no GitHub, recomplauncher.json). Use também para qualquer dúvida sobre o SDK do RecompLauncher.
---

# Release do Koudelka PC

Uma release é: PR com VERSION + notas → merge → tag no PC do Adso → o
`release.yml` gera o zip e um **rascunho** → o Adso testa e publica.
Sem perguntas intermediárias: siga os passos e informe só o resultado de cada
marco (PR aberto, tag enviada, rascunho pronto).

## Passos

1. Branch nova a partir da `main` atualizada (`git fetch origin main`).
2. `VERSION`: novo `X.Y.Z` (sem `v`). O CI recusa tag diferente de `v<VERSION>`.
3. `docs/release-notes/vX.Y.Z.md`, em inglês, no formato da versão anterior:
   parágrafo de abertura, "No game data is included", "New in vX.Y.Z",
   "Updating from vA.B.C", "What you need", "Installing", "Known issues".
   Tire as novidades de `git log vA.B.C..origin/main --oneline` e dos PRs.
4. README: link da última versão. `ROADMAP.md`: linha na tabela de versões e
   pendências atualizadas.
5. `recomplauncher.json`: só mude se entrou disco, versão do jogo, opção ou ação
   nova; valide contra o schema (abaixo).
6. Testes: `tools\test.ps1` (e `-Game` se o jogo mudou), log em arquivo, ler o fim.
   Opcional no Atena: `tools\test-copy.ps1` e instalar a cópia como jogador.
7. `git status` + diff (regras de segurança do CLAUDE.md), commit, push, e **pergunte
   antes de abrir o PR** (título e descrição em inglês, `Closes/Refs #N` se houver issue).
8. Depois do merge, no Atena (a nuvem não consegue enviar tags):
   `git switch main; git pull; git tag vX.Y.Z; git push origin vX.Y.Z`.
9. O `release.yml` confere a tag, compila kdtool e launcher, roda
   `package.py dist/KoudelkaPC --zip`, faz o smoke test do `--prepare` e cria o
   rascunho "Koudelka PC vX.Y.Z" com as notas. Acompanhe por
   `gh api repos/Cho1409/koudelka-pc/actions/runs?per_page=3`.
10. O Adso testa o zip e publica (ou pede: `gh release edit vX.Y.Z --draft=false`
    no Atena). Já listado no RecompLauncher, basta o release: o site pega o JSON.

Pacote à mão (sem CI): `cmake --build build/kdtool; cmake --build build/launcher;
python tools\launcher\package.py [destino] --zip` (~500 MB, zip ~137 MB).

## SDK do RecompLauncher

Resumo do que o projeto usa. As regras mudam: antes de mexer, leia as fontes
(o `curl` para recomplauncher.com é bloqueado na nuvem; use WebFetch, ou o
raw.githubusercontent.com para os docs do repo).

- **Fontes:** [SDK](https://recomplauncher.com/sdk) →
  [guia](https://recomplauncher.com/sdk-files/guide.md) (= `docs/DEVELOPERS.md`);
  [ADD-SUPPORT.md](https://github.com/elripalda/RecompLauncher/blob/main/docs/ADD-SUPPORT.md)
  (passo a passo e regras);
  [schema](https://recomplauncher.com/schema/recomplauncher.json);
  [Recomp Achievements](https://github.com/elripalda/RecompAchievements)
  (`docs/adding-it.md`, `docs/SPEC.md`).
- **`recomplauncher.json`** (raiz do repo; o `package.py` e o `release.yml` o põem
  no topo do zip). Partes usadas: `inputs` (4 discos, `role: disc`, `check.ids` com
  os seriais USA, CUE/CHD/BIN), `prepare` (`Koudelka Launcher.exe --prepare
  --discN={input:discN}`, cada disco num argumento só; `done` = `{install}/KoudelkaPC.build`;
  `keeps_copy`), `start` (`--play`), `config` (`settings.toml` em TOML, com `new`),
  `settings` (grupos Video/Sound), `saves` (`{install}/saves/*.mcd`), `folders` e
  `actions` (botões de mods e memory cards).
- **Contrato do `prepare`:** sem janela e sem perguntas; imprime `progress <0-1> <texto>`
  em UTF-8 (pelo menos uma linha por hora); `wrong-input <id> <motivo>` para disco
  errado; sai com 0. Roda de novo a cada release: se o build está em dia, imprime
  `progress 1 Already built` e sai com 0. Limpa restos de uma execução cancelada.
  A última linha impressa é o que o jogador lê no erro.
- **Ambiente:** o launcher define `RECOMPLAUNCHER=1` (nada de auto-update então),
  `RECOMPLAUNCHER_DATA` (`{data}` = `{install}/recompdata`), `RECOMPLAUNCHER_MODE`,
  `RECOMPLAUNCHER_VERSION`. Escreva só em `{install}` e `{data}` (caches em
  `{data}/cache`); nada de `%APPDATA%`, admin ou instalador.
- **Releases:** tag `vX.Y.Z` com o zip anexado; um arquivo por sistema com SO e CPU
  no nome (`...-Windows-x64.zip`); zip portátil (uma pasta no topo é desembrulhada);
  arquivos com `debug`, `symbols`, `pdb`, `source` no nome são ignorados; a
  atualização descompacta por cima (não inclua o `settings.toml` do jogador no zip);
  pre-release = beta. Crash report leva o `.log` mais novo de `folders.logs`.
  Linux (marco futuro): tarball + AppImage da mesma pasta.
- **Conquistas:** separadas do `recomplauncher.json`. A biblioteca C
  (`third_party/RecompAchievements`, `rl_achievements.h`) fala com o launcher por
  um pipe local e não faz nada fora dele. Nosso plugin `src/achievements.c` usa o
  modo **events**: `rl_ach_init("psx", ...)`, `rl_ach_frame()` por VBlank,
  `rl_ach_event`/`rl_ach_event_earlier`, `rl_ach_save_loaded()` e `rl_ach_casual()`
  (cheats, save state, rewind). A lista oficial (títulos, pontos 5/10/25/50, ícones,
  Beaten/Mastered) fica no site, feita no
  [List Builder](https://recomplauncher.com/achievements/make); o nosso rascunho é
  `docs/achievements/koudelka.json` (eventos em `docs/RE_NOTES.md`, seção
  Conquistas). Teste local: `RL_ACH_TEST=docs\achievements\koudelka.json`.
  `"retroachievements": true`: o jogo loga no RA em modo casual (só versão USA; login na página Saves do launcher, ver `docs/RE_NOTES.md`, seção Conquistas).
- **Listagem:** o Adso envia à mão em https://recomplauncher.com/submit?platform=pc;
  nunca envie por ele. Já listado, basta o JSON no próximo release. Para conferir o
  arquivo: no launcher, Settings → Developers → Developer tools → "Add a build".

