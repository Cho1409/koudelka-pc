# Koudelka PC — notas de desenvolvimento

Recompilação estática de **Koudelka** (PlayStation, 1999) para PC, em C.

> Este repositório **não contém nenhum dado do jogo**. Você precisa da sua
> própria cópia dos discos. O código do jogo é recompilado localmente a partir
> do seu disco.

Inspirado em [Dino Crisis Modern Edition](https://github.com/Rotmill/Dino-Crisis-Modern-Edition)
e [Parasite Eve PC](https://github.com/khasinski/parasite-eve-pc), usando o
framework [psxrecomp](https://github.com/RetroPortingToolKit/psxrecomp).
Detalhes da abordagem em [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) e notas
de engenharia reversa em [docs/RE_NOTES.md](docs/RE_NOTES.md).

## Estado

O executável recompilado faz o boot pela OpenBIOS (open source, sem BIOS da
Sony), toca a abertura, mostra a tela de título e chega à primeira batalha.
Os overlays de `/BIN` são compilados junto com o executável (perfil AOT em
`aot/overlays.json`): 99,99% das instruções rodam nativas. As FMVs aparecem
na largura inteira e há som. Os 4 discos estão
configurados; troque com Ctrl+L ou F10. Ainda falta: testar a troca pedida pela
história, conferir a qualidade do áudio e jogar além do início.

## Pasta para jogar (local)

Depois do build de release, monte a pasta `dist/KoudelkaPC` (ignorada pelo git, porque contém código do jogo recompilado; uso pessoal, não distribua):

```powershell
$d = "dist\KoudelkaPC"; New-Item -ItemType Directory -Force $d
Copy-Item build\release\Koudelka.exe "$d\KoudelkaPC.exe"
Copy-Item build\release\game.toml "$d\KoudelkaPC.game.toml"
Copy-Item build\release\input.ini, build\release\keybinds.ini $d
Copy-Item -Recurse -Force build\release\bios, build\release\assets, build\release\mods $d
cmd /c mklink /J "$d\disc" "$PWD\Disc"
```

Durante o jogo, Ctrl+L ou F10 troca de disco. O jogo salva em salas com [S] (Círculo > Temporary Save).

### Launcher próprio (`Koudelka Launcher.exe`)

Um launcher com a cara do jogo (SDL3 + OpenGL + Dear ImGui), em `tools/launcher/`.
Ele fica ao lado de `KoudelkaPC.exe`, edita só os arquivos que o jogo já lê e
inicia o jogo com `--no-launcher --disc <disco>`. Páginas:

| Página | O que faz | Arquivo |
|---|---|---|
| Início | Jogar, resumo do disco, saves e resolução | — |
| Discos | Disco de início (1 a 4), arquivos encontrados | `launcher.ini` |
| Saves | Lista os saves dos memory cards, backup e restauração (backup automático ao jogar) | `saves/*.mcd`, `saves/backups/` |
| Gráficos | Renderizador, janela, VSync, resolução interna, PGXP, filtros, CRT | `settings.toml` `[video]` |
| Som | Volume e áudio aprimorado (SPU HQ) | `settings.toml` `[audio]` |
| Controles | Teclado e controle, com captura de tecla/botão; zona morta | `keybinds.ini`, `input.ini` |
| Cheats | Guarda códigos GameShark (ainda não aplicados pelo jogo) | `cheats.txt` |
| Mods | Liga e desliga os pacotes de `mods/bundled` e `mods/installed` | `mods/state.toml` |
| Sobre | Projeto livre feito no tempo livre, links do GitHub, versões, pastas e créditos | — |

Opções em "Padrão do jogo" não são gravadas. Build e montagem:

```powershell
cmake -S tools/launcher -B build/launcher -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$env:PSXRECOMP_TOOLCHAIN_DIR\deps"
cmake --build build/launcher
python tools\launcher\stage.py   # copia o exe e os fundos para dist\KoudelkaPC
```

### Pacote do jogador (recompilação no PC dele)

Como no Dino Crisis Modern Edition, o jogo **não é distribuído**: o pacote leva
o launcher, o compilador e o código-fonte, e o jogo é recompilado no PC do
jogador a partir do disco dele.

```powershell
cmake --build build/kdtool; cmake --build build/launcher
python tools\launcher\package.py [--zip]   # gera dist\KoudelkaPC_Setup (~700 MB)
```

| Pasta do pacote | Conteúdo |
|---|---|
| `Koudelka Launcher.exe` | launcher com o assistente de instalação |
| `setup/toolchain/` | llvm-mingw, CMake, Ninja e Python (toolchain `cmake-clang-v1`, sem os alvos ARM/x86) |
| `setup/source/` | este repositório e os submódulos no commit atual (`git archive HEAD`) |
| `setup/deps/libwebp/` | código do libwebp, para compilar sem internet (`FETCHCONTENT_SOURCE_DIR_PSX_LIBWEBP`) |
| `setup/kdtool.exe` | converte CHD em BIN/CUE |
| `setup/bin/git.exe` | stub: o build só pede a revisão do git e aceita "nogit" |

Sem `KoudelkaPC.exe` na pasta, o launcher abre na página **Instalação**: o
jogador escolhe o disco 1 (.cue, .chd ou .bin; os outros discos são achados na
mesma pasta), o launcher copia os discos para `disc/`, roda `title.py build` com
o compilador do pacote e monta a pasta do jogo. O log fica em `setup/install.log`.
Sem janela: `"Koudelka Launcher.exe" --install <disco1> [disco2 disco3 disco4]`.

Os fundos são originais, em `packaging/launcher_bg/` (catedral, foyer e pátio góticos enviados pelo Adso, sem arte do jogo; vão no pacote). O ícone do K
gótico (`packaging/icon/koudelka.ico`, também usado no `KoudelkaPC.exe` via
`title.toml`) é gerado por `tools/launcher/make_icon.py`.
`"Koudelka Launcher.exe" --shots <pasta>` salva uma captura de cada página sem
abrir janela.

## Requisitos

- Windows x64, CMake 3.20+, Ninja e clang (toolchain `cmake-clang-v1`)
- Python 3.11+ e Git
- Imagens dos discos de Koudelka (USA) em `Disc/` (`.chd` ou `.bin/.cue`)

## Build

```powershell
git clone --recurse-submodules https://github.com/Cho1409/Koudelka.git
cd Koudelka

# 1. Ferramenta de disco (lê CHD) e conversão do disco 1 para BIN/CUE
cmake -S tools/kdtool -B build/kdtool -G Ninja -DCMAKE_C_COMPILER=clang
cmake --build build/kdtool
build/kdtool/kdtool.exe tocue "Disc/Koudelka (USA) (Disc 1).chd" "Disc/cue/disc1/Koudelka (USA) (Disc 1).cue"

# 2. Gera o C a partir do executável do disco e compila o jogo
python psxrecomp/tools/title.py build --project-root . --mode release `
  --disc "Disc/cue/disc1/Koudelka (USA) (Disc 1).cue" "--cmake-arg=-DPSXRECOMP_BIOS_STEMS=OpenBIOS"

# 3. Roda
build/release/Koudelka.exe --no-launcher --disc "Disc/cue/disc1/Koudelka (USA) (Disc 1).cue"
```

O C gerado (~7 milhões de linhas, 4.352 funções) fica em `build/generated/` e
nunca é versionado.

## kdtool

```powershell
build/kdtool/kdtool.exe info    "Disc/Koudelka (USA) (Disc 1).chd"
build/kdtool/kdtool.exe ls      "Disc/Koudelka (USA) (Disc 1).chd" -r
build/kdtool/kdtool.exe extract "Disc/Koudelka (USA) (Disc 1).chd" SLUS_010.51 extracted/SLUS_010.51
build/kdtool/kdtool.exe exe     extracted/SLUS_010.51
build/kdtool/kdtool.exe funcs   extracted/SLUS_010.51 > extracted/functions.csv
build/kdtool/kdtool.exe tocue   "Disc/Koudelka (USA) (Disc 2).chd" "Disc/cue/disc2/Koudelka (USA) (Disc 2).cue"
```

Tudo em `extracted/`, `Disc/` e `build/` fica fora do git.

## Licença

Código deste repositório: MIT. O psxrecomp (submódulo) mantém a própria
licença, PolyForm Noncommercial 1.0.0, o que torna builds do jogo não
comerciais. Koudelka é marca de seus respectivos donos.
