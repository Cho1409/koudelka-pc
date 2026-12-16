# Koudelka PC — contexto para o Claude

Recompilação estática do Koudelka (PS1, USA, 4 discos) para PC em C, usando o
framework [psxrecomp](https://github.com/RetroPortingToolKit/psxrecomp), no estilo
do Dino Crisis Modern Edition. Leia isto antes de qualquer trabalho.

## Pessoa e regras de trabalho

- O dono é Adso (GitHub `Cho1409`). Ele escreve em português: **responda em português**.
- Repositório: https://github.com/Cho1409/koudelka-pc. Trabalho na branch
  `scaffold/initial`, já publicada. Pode fazer commit e push nessa branch.
  **Pergunte antes de abrir PR** ou de mexer na `master`.
- **Nunca faça commit** de discos, BIOS, o EXE do jogo (`SLUS_*`), arquivos
  extraídos, C gerado, `build/`, `saves/`, `*.mcd`/`*.mcr` nem `overlay_captures.json`.
  O `.gitignore` já cobre isso: confira com `git status` antes de cada commit.
- Não publique quadros do jogo em lugares públicos.
- **O repositório é público: segurança em primeiro lugar.** Antes de cada commit,
  confira `git status` e o diff: nada de dados do jogo, segredos, tokens, senhas,
  e-mails, caminhos com o nome de usuário do Windows (use `$env:USERPROFILE`) nem
  arquivos pessoais. Capturas do launcher podem ir para o repo; quadros do jogo não.
- **Idiomas:** o launcher é em inglês por padrão, com PT-BR, japonês, russo e
  chinês simplificado. Todo texto novo da interface vai em inglês dentro de `T()`
  e ganha uma linha em `tools/launcher/src/lang.cpp` com as quatro traduções.
  O `README.md` do GitHub é em inglês; as notas de desenvolvimento ficam em
  `docs/DEVELOPMENT.md` (português).
- **PRs só em inglês:** título e descrição de pull requests sempre em inglês.
- Para economizar tokens, delegue tarefas grandes e independentes a sessões
  novas, cada uma com um briefing que aponte para este arquivo.
- `psxrecomp/CLAUDE.md` são as regras do **framework** (submódulo de terceiros).
  Prefira ajustar o jogo pelo `game.toml`, pelo `title.toml` e pelos perfis em
  `aot/`. O submódulo aponta para o fork `Cho1409/psxrecomp` (branch
  `koudelka/preboot-disc-change`, com a correção da troca de disco na BIOS);
  mudanças nele só com o OK do Adso, e cada uma vira PR também no
  `RetroPortingToolKit/psxrecomp`. Commits no fork usam o e-mail noreply do GitHub.

## Layout

| Caminho | O quê |
|---|---|
| `game.toml` | Configuração do título: EXE, discos (`discs`, `disc_serials`), vídeo, runtime |
| `title.toml` | `[build] static_overlays = true` (compila os overlays no exe) |
| `aot/overlays.json` | Perfil AOT dos overlays de `/BIN` |
| `regions/<id>/` | Config de cada versão (usa, europe, france, germany, italy, spain, japan); `python tools/region.py <id>` copia para a raiz. Commite a raiz sempre como USA |
| `CMakeLists.txt`, `VERSION`, `packaging/`, `mods/`, `seeds/` | Gerados por `psxrecomp/tools/title.py add` |
| `tools/kdtool/` | Nosso utilitário em C: leitura de BIN/ISO/CHD, ISO9660, análise do PS-X EXE, CHD→BIN/CUE |
| `tools/debug/` | Scripts Python para o servidor de debug e análise (ver abaixo) |
| `docs/ARCHITECTURE.md` | Abordagem e decisões |
| `docs/RE_NOTES.md` | Engenharia reversa e resultados de testes: **fonte de verdade do estado** |
| `Disc/` (ignorado) | CHDs originais + `Koudelka (USA) (Disc N).bin/.cue` (N = 1..4) |
| Submódulos | `psxrecomp/`, `recomp-ui/`, `third_party/libchdr` |

## Ambiente (Windows)

Rode isto em toda shell PowerShell nova antes de compilar:

```powershell
$env:PSXRECOMP_TOOLCHAIN_DIR = "$env:USERPROFILE\.local\share\retcomm\toolchains\cmake-clang-v1\latest"
$env:Path = "$env:LOCALAPPDATA\Programs\Python\Python314;$env:PSXRECOMP_TOOLCHAIN_DIR\bin;$env:Path"
```

- Python 3.14 em `%LOCALAPPDATA%\Programs\Python\Python314`, com Pillow instalado.
  Rode os scripts do framework **sem** `-I`, porque `-I` quebra os imports do title.py.
- Não há chdman. Use `build\kdtool\kdtool.exe tocue <disco.chd> <saida.cue>`.
  `kdtool info` precisa receber o `.bin`, não o `.cue`.
- Não há BIOS da Sony. Use a OpenBIOS do próprio framework.

## Build

```powershell
python psxrecomp\tools\title.py build --project-root . --mode release --disc "Disc\Koudelka (USA) (Disc 1).cue" "--cmake-arg=-DPSXRECOMP_BIOS_STEMS=OpenBIOS"
```

- Gera `build\release\Koudelka.exe`. Para a versão de debug, use `--mode debug`
  (saída em `build\debug\`). Cada rebuild leva de 1 a 10 minutos. Mande o log
  para um arquivo e leia só o fim.
- kdtool: `cmake -S tools/kdtool -B build/kdtool -G Ninja -DCMAKE_C_COMPILER=clang`
  e depois `cmake --build build/kdtool`.

## Testes

- **Fluxo completo:** `tools\test.ps1` (o mesmo do CI, sem o jogo) e `tools\test.ps1 -Game` (mais o teste até a primeira batalha com o disco). Detalhes em `docs/DEVELOPMENT.md`, seção Testes. Rode antes de cada commit.
- **Sem janela, com captura:** `Koudelka.exe --no-launcher --game game.toml --disc <cue> --capture-out <dir> --capture-every 300 --exit-at-frame 5400`.
  Opções úteis: `--input-script <arquivo>`, com linhas `<quadro> START` ou `<quadro> -`
  (para soltar); `--capture-wav <arquivo.wav>`; `--memcard-dir <dir>`.
  O resumo de nativo/interpretado sai no stderr (`guest instructions native=...`)
  e em `psx_last_run_report.json`.
- **Atalho pela abertura:** START no quadro 600 pula a abertura; a tela de título
  aparece por volta do quadro 1000. START e Cross alternados a cada 120 quadros (segurando 20) levam à
  primeira batalha por volta do quadro 2400 (só START não passa do título).
- **Servidor de debug** (só na versão de debug): defina a variável
  `PSX_DEBUG_SERVER=1` e passe `--debug-port 4370`. O boot leva de 30 a 60 s.
  - `python -I tools\debug\one.py 4370 <cmd> [k=v ...]`: um comando, por exemplo
    `frame`, `gpu`, `vram_peek x= y= w= h=`, `screenshot path=`,
    `disc_select n=N`, `disc_tray_log`.
  - `python -I tools\debug\act.py <saida.png> START CROSS:20 wait:3 ...`: aperta
    botões via `set_input` e salva uma captura no fim. **No campo, o jogo precisa
    de ~20 quadros** de botão apertado (`TRI:20` fecha o menu; Círculo abre o menu
    de campo). Na batalha, 6 quadros bastam.
  - `python -I tools\debug\sheet.py <saida.png> <colunas> <imgs...>`: monta um
    mosaico de capturas, para ver muitas de uma vez com poucos tokens.
  - `python -I tools\debug\wav_stats.py <arquivo.wav>`: níveis do áudio a cada 5 s.
- Leia as capturas em mosaico ou em 320x240, não cada PNG de 1600x1200.

## Fatos técnicos

- EXE `SLUS_010.51` (idêntico nos 4 discos): carga em 0x80010000, entrada em
  0x800A0A20, text_size 0xA5000. Os arquivos são carregados por LBA, sem nomes no EXE.
- Overlays: MOVIE, FIELD, BATTLE, CAPTURE e GAMEEND carregam em **0x800B6DF0**;
  EFFECT carrega em **0x800D5DAC**, junto com BATTLE. O AOT espera 7 registros.
- O que ainda é interpretado (0,01%): o stub da OpenBIOS em RAM (0x281C) e 6
  palavras que o jogo reescreve no próprio código (0x80095698…).
- FMVs: MDEC em 24 bits, 320x240, `display_x=128`, ocupando a largura inteira
  da VRAM. Por isso usamos `[video] depth24_trailing_margin = 0`.
- Discos: os 4 estão em `[game] discs`, com seriais SLUS-01051, 01100, 01101 e
  01102. A troca durante o jogo é pelo menu Ctrl+L / F10 ou por `disc_select`.
  Trocar ainda na BIOS reinicia o jogo com o disco escolhido (correção no fork
  `Cho1409/psxrecomp`, ver `docs/RE_NOTES.md`).
- Memory card: `card1.mcd`/`card2.mcd` (128 KB, formato padrão) ficam na pasta do
  executável. O jogo só salva em salas com **[S]** antes do nome (Círculo →
  Temporary Save).

## RecompLauncher (SDK)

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
  `"retroachievements": true` porque o jogo loga no RA em modo casual (versão USA; login na página Saves do launcher, ver `docs/RE_NOTES.md`, seção Conquistas).
- **Listagem:** o Adso envia à mão em https://recomplauncher.com/submit?platform=pc;
  nunca envie por ele. Já listado, basta o JSON no próximo release. Para conferir o
  arquivo: no launcher, Settings → Developers → Developer tools → "Add a build".

## Estado (2026-12-13)

Funciona: boot pela OpenBIOS, abertura, FMVs, som (níveis medidos, sem conferir
de ouvido), tela de título, NEW GAME, primeira batalha vencida, exploração, menu
de campo, leitura do memory card, boot direto pelo disco 2 e troca de disco
durante o jogo. Nativo: 99,99%.

Launcher próprio: `tools/launcher/` gera `Koudelka Launcher.exe` (SDL3 + ImGui,
páginas Início, Discos, Saves, Gráficos, Som, Controles, Cheats e Mods; ver o
README). Gráficos e som vão para `settings.toml` (`[video]`/`[audio]`: os mods
`psx.enhancement.*` de resolução, PGXP e CRT estão aposentados no runtime).
Fundos originais (três imagens góticas que o Adso mandou: catedral, foyer e pátio; sem arte do jogo) em `packaging/launcher_bg/`; vão no pacote. A arte em `Koudelka_Art/` não é mais usada.
Teste sem janela: `"Koudelka Launcher.exe" --shots <pasta> [--lang ja]` (en, pt-BR, ja, ru, zh-CN).
Pacote do jogador (nada do jogo é distribuído): `tools/launcher/package.py` gera
`dist/KoudelkaPC_Setup` (~500 MB, zip ~137 MB; o `package.py` poda o que o build não usa: launcher, toolchain, código via git archive
HEAD, libwebp, kdtool e um `git.exe` falso). Sem `KoudelkaPC.exe`, o launcher
abre na página Instalação e recompila a partir do disco do jogador
(`--install <disco1> [...]` sem janela; log em `setup/install.log`). Testado do
zero: ~10 min, 99,985% nativo. Não use `PSX_DEPS_OFFLINE=1`: o psxrecomp o
recusa mesmo com o libwebp pré-baixado. Cheats: `src/cheats.c` (plugin do pacote
`mods/preloaded/packages/slus-01051.cheats`, ligado por padrão) lê o `cheats.txt`
ao iniciar e aplica os códigos a cada VBlank. Escritas em código só funcionam
com equivalente nativo (stores listados em `[recompiler] mod_instruction_sites`);
ver `docs/RE_NOTES.md`, seção Cheats.

Pendente:
1. **Versão jogável:** existe a pasta local `dist/KoudelkaPC/` (ignorada pelo git;
   montagem descrita em `docs/DEVELOPMENT.md`). O exe roda dela sem argumentos. O launcher abre,
   mas não foi inspecionado visualmente: capturar a tela pega o que o Adso está
   usando, então **não capture a tela nem roube o foco**. O empacotador oficial
   (`package_title_release.ps1`) falha por falta do MSYS2/ZLIB (`C:\msys64`).
   `packaging/release.toml` já usa AOT `static`.
2. **Melhorias de vídeo:** a página Gráficos já expõe resolução interna, PGXP,
   filtros, FXAA (`antialiasing_mode`), mipmaps e anisotrópico (`texture_lod`,
   `anisotropic_filtering`) e suavização de cor das FMVs (`fmv_chroma_smoothing`);
   os quatro últimos só valem no OpenGL. Depois da v0.1.0: 60 fps interpolado
   (exige adaptador de cena por jogo) e pacotes HD feitos pelo jogador. Widescreen
   descartado (cenários pré-renderizados em 4:3).
3. **O Adso vai testar jogando:** salvar e carregar (sala com [S]), troca de
   disco pedida pela história e qualidade do som.
4. **PR para a `master`:** só quando o Adso pedir.
