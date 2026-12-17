# Koudelka PC — contexto para o Claude

Recompilação estática do Koudelka (PS1, 7 versões, 4 discos) para PC em C, com o
[psxrecomp](https://github.com/RetroPortingToolKit/psxrecomp). Estado e próximos
marcos: **[ROADMAP.md](ROADMAP.md)**.

## Regras

- Dono: Adso (GitHub `Cho1409`). **Responda em português.**
- Trabalhe numa branch nova a partir da `main` (protegida). Commit e push na sua
  branch à vontade. **Pergunte antes de abrir PR** ou de mexer na `main`.
- **PRs só em inglês** (título e descrição). PR vindo de issue cita `Closes #N`
  ou `Refs #N`.
- **Repositório público: segurança em primeiro lugar.** Antes de cada commit,
  confira `git status` e o diff. Nunca versione discos, BIOS, o EXE do jogo
  (`SLUS_*`), arquivos extraídos, C gerado, `build/`, `saves/`, `*.mcd`/`*.mcr`,
  `overlay_captures.json`, segredos, tokens, senhas, e-mails, caminhos com o
  nome de usuário do Windows (use `$env:USERPROFILE`) nem arquivos pessoais.
- Não publique quadros do jogo; capturas do launcher podem ir para o repo.
- **Não capture a tela nem roube o foco no PC do Adso** (ele está usando).
- Idiomas: texto novo da interface em inglês dentro de `T()`, com linha em
  `tools/launcher/src/lang.cpp` (PT-BR, ja, ru, zh-CN). README em inglês; notas
  de desenvolvimento (`docs/DEVELOPMENT.md`) em português.
- `psxrecomp/` é do framework (fork `Cho1409/psxrecomp`, branch
  `koudelka/preboot-disc-change`). Ajuste o jogo por `game.toml`, `title.toml`
  e `aot/`. Mudar o fork só com o OK do Adso; cada mudança vira PR também no
  `RetroPortingToolKit/psxrecomp`, com o e-mail noreply do GitHub.

## Economia de tokens

- Uma sessão por tarefa sem relação; `/clear` entre tarefas; `/compact` em 60-70%
  do contexto. Tarefas grandes vão para sessões novas de nível superior, nunca
  aninhadas. Buscas amplas no repo: subagente Explore, trazendo só a conclusão.
- Delegue com a skill `brief`; papéis em `docs/regras/executores.md`. Leia o
  diff e o relatório do executor, não a saída inteira.
- Relatórios longos (testes, análises, RE) vão para
  `docs/reports/AAAA-MM-DD-<assunto>.md`; no chat, só até 5 linhas e o caminho.
- Logs de build e teste vão para arquivo; leia só o fim.
- Capturas: mosaico (`tools/debug/sheet.py`) ou 320x240, nunca PNG a PNG.
- Depois de 3 tentativas sem passar no mesmo ponto, pare e reveja a abordagem.
- Não pergunte o que já está decidido aqui; aja e informe o resultado.
- Registre tokens por tarefa em `tools/metrics/tokens.csv`.

## Layout

| Caminho | O quê |
|---|---|
| `game.toml`, `title.toml` | Título: EXE, discos, vídeo, runtime; `static_overlays` |
| `aot/overlays.json` | Perfil AOT dos overlays de `/BIN` |
| `regions/<id>/` | Config por versão; `python tools/region.py <id>` copia para a raiz. Commite a raiz como USA |
| `src/` | Plugins: cheats, conquistas, animação, endereços por versão (`koudelka_region.h`) |
| `tools/launcher/` | `Koudelka Launcher.exe` e `package.py` |
| `tools/kdtool/` | Utilitário C: BIN/ISO/CHD, ISO9660, PS-X EXE, FMV e cenários |
| `tools/debug/`, `tools/ci/` | Servidor de debug; checagens do CI |
| `docs/RE_NOTES.md` | Engenharia reversa e testes: **fonte de verdade técnica** |
| `docs/regras/`, `.claude/skills/` | Regras ocasionais e skills (índice abaixo) |
| `Disc/` (ignorado) | Discos do Adso (`Koudelka (USA) (Disc N).cue`, outras versões ao lado) |

## Índice de regras e skills

- `docs/regras/executores.md`: Claude, Codex e agy; quando delegar e quando voltar.
- `docs/regras/debug.md`: servidor de debug, `act.py`, scripts de entrada, atalhos de jogo.
- `docs/regras/launcher-e-pacote.md`: launcher, settings, cheats e armadilhas do pacote.
- `docs/regras/permissoes-propostas.md`: comandos de rotina para liberar (proposta).
- Skill `release`: versão, pacote, tag, notas e SDK do RecompLauncher.
- Skill `triagem-issue`: responder e rotular issues do GitHub.
- Skill `brief`: modelo de brief para Codex, agy ou sessão nova.

## Ambiente (Windows)

Em toda shell PowerShell nova:

```powershell
$env:PSXRECOMP_TOOLCHAIN_DIR = "$env:USERPROFILE\.local\share\retcomm\toolchains\cmake-clang-v1\latest"
$env:Path = "$env:LOCALAPPDATA\Programs\Python\Python314;$env:PSXRECOMP_TOOLCHAIN_DIR\bin;$env:Path"
```

- Python 3.14 com Pillow. Scripts do framework **sem** `-I` (quebra o title.py).
- Sem chdman: `build\kdtool\kdtool.exe tocue <disco.chd> <saida.cue>`; `kdtool info` recebe o `.bin`.
- Sem BIOS da Sony: use a OpenBIOS do framework.

## Build

```powershell
python psxrecomp\tools\title.py build --project-root . --mode release --disc "Disc\Koudelka (USA) (Disc 1).cue" "--cmake-arg=-DPSXRECOMP_BIOS_STEMS=OpenBIOS"
```

- Saída `build\release\Koudelka.exe` (`--mode debug` → `build\debug\`); 1 a 10 min.
- kdtool: `cmake -S tools/kdtool -B build/kdtool -G Ninja -DCMAKE_C_COMPILER=clang` e `cmake --build build/kdtool`.

## Testes

- `tools\test.ps1` (igual ao CI, sem o jogo) e `tools\test.ps1 -Game` (até a
  primeira batalha com o disco). Rode antes de cada commit. Detalhes em
  `docs/DEVELOPMENT.md`, seção Testes.
- `tools\test-copy.ps1`: monta a cópia de teste da `main` em `$env:USERPROFILE\KoudelkaPC-Test`.
- Sem janela: `Koudelka.exe --no-launcher --game game.toml --disc <cue> --capture-out <dir> --capture-every 300 --exit-at-frame 5400`
  (`--input-script`, `--capture-wav`, `--memcard-dir`). Nativo/interpretado no
  stderr e em `psx_last_run_report.json`.
- Launcher sem janela: `"Koudelka Launcher.exe" --shots <pasta> [--lang ja]`.
- Servidor de debug e roteiros de botões: `docs/regras/debug.md`.

## Fatos técnicos

- USA `SLUS_010.51` (igual nos 4 discos): carga 0x80010000, entrada 0x800A0A20,
  text_size 0xA5000. Arquivos lidos por LBA. Outras versões: `src/koudelka_region.h`.
- Overlays MOVIE, FIELD, BATTLE, CAPTURE e GAMEEND em **0x800B6DF0**; EFFECT em
  **0x800D5DAC** (com BATTLE). O AOT espera 7 registros.
- Interpretado (0,01%): stub da OpenBIOS (0x281C) e 6 palavras automodificadas (0x80095698…).
- FMVs: MDEC 24 bits, 320x240, `display_x=128` → `[video] depth24_trailing_margin = 0`.
- Troca de disco: Ctrl+L / F10 ou `disc_select`; na BIOS reinicia com o disco escolhido.
- Memory card `card1.mcd`/`card2.mcd` na pasta do exe; o jogo só salva em salas
  com **[S]** (Círculo → Temporary Save).
- Escritas de cheat em código só com store listado em `[recompiler] mod_instruction_sites`.
