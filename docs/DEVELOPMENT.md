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
| Discos | Disco de início (1 a 4); "Escolher pasta dos discos" acha os 4 discos pelo serial (SYSTEM.CNF, qualquer nome, .cue/.chd/.bin, até 2 níveis de subpasta) e grava os caminhos no `discs` do game.toml | `launcher.ini` (`disc_folder`), `KoudelkaPC.game.toml` |
| Saves | Lista os saves dos memory cards, backup, restauração e importação (.mcr/.mcd/.gme/.vmp...); lista e apaga save states; liga o rewind | `saves/*.mcd`, `saves/backups/`, `saves/<bios>/state_*.pst`, `settings.toml` `[video] rewind*` |
| Gráficos | Renderizador, janela, VSync, resolução interna, PGXP, filtros, CRT e chaves dos pacotes HD | `settings.toml` `[video]` |
| Som | Volume e áudio aprimorado (SPU HQ) | `settings.toml` `[audio]` |
| Controles | Teclado e controle, com captura de tecla/botão; zona morta; botão de esperar na batalha; atalhos do jogo; velocidade e modo do avanço rápido | `keybinds.ini`, `input.ini`, `mods/state.toml` (`slus-01051.battle-wait`), `config.ini` `[KeyMap]`, `settings.toml` `[hotkeys]` |
| Cheats | Códigos GameShark da versão americana, aplicados pelo jogo | `cheats.txt` |
| Mods | Liga e desliga os pacotes de `mods/bundled` e `mods/installed` | `mods/state.toml` |
| Pacotes HD | Extrai e amplia os cenários e vídeos dos discos selecionados em Discos | `mods/texture-packs/SLUS-01051/`, `fmv_hd/` |
| Sobre | Projeto livre feito no tempo livre, links do GitHub, versões, pastas, relatório de problema (.zip em `reports/`) e créditos | — |

Opções em "Padrão do jogo" não são gravadas.

Funções que vêm do runtime do psxrecomp (só expostas pelo launcher): save states
(F5 salva, Shift+F5 carrega, F7 abre os slots; arquivos em `saves/<bios>/`),
rewind (F8, desligado por padrão: `[video] rewind = true`), avanço rápido (Tab
segurando, F9 alterna; `[hotkeys] fast_forward_speed` 1 a 5 e `fast_forward_mode`
`hold`/`toggle`) e FPS na tela (F). As teclas vêm de `config.ini` `[KeyMap]`
(`QuickSave`, `QuickLoad`, `SaveStateMenu`, `Rewind`, `Turbo`, `TurboToggle`,
`OpenLauncher`, `Fullscreen`, `DisplayPerf`, `Scanlines`, `VolumeUp`, `VolumeDown`;
valor `None` desliga). O launcher redireciona stdout/stderr do jogo para
`KoudelkaPC_log.txt` e guarda só as 10 sessões mais novas de `saves/diagnostics`.

Build e montagem:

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
python tools\launcher\package.py [--zip]   # gera dist\KoudelkaPC_Setup (~500 MB; zip ~137 MB, ver PRUNE_* no package.py)
```

| Pasta do pacote | Conteúdo |
|---|---|
| `Koudelka Launcher.exe` | launcher com o assistente de instalação |
| `setup/toolchain/` | llvm-mingw, CMake, Ninja e Python (toolchain `cmake-clang-v1`, sem os alvos ARM/x86) |
| `setup/source/` | este repositório e os submódulos no commit atual (`git archive HEAD`) |
| `setup/deps/libwebp/` | código do libwebp, para compilar sem internet (`FETCHCONTENT_SOURCE_DIR_PSX_LIBWEBP`) |
| `setup/kdtool.exe` | converte CHD em BIN/CUE e extrai e empacota cenários e vídeos |
| `setup/bin/git.exe` | stub: o build só pede a revisão do git e aceita "nogit" |

Sem `KoudelkaPC.exe` na pasta, o launcher abre na página **Instalação**: o
jogador escolhe o disco 1 (.cue, .chd ou .bin; os outros discos são achados na
mesma pasta), o launcher leva os discos para `disc/`, roda `title.py build` com
o compilador do pacote e monta a pasta do jogo. O log fica em `setup/install.log`.

Tamanho em disco: um `.chd` fica em `disc/` como está (o runtime lê CHD; os 4
discos USA dão ~1 GB, contra 2,45 GB em BIN). Para o `title.py`, o disco 1 em CHD
vira um BIN temporário em `setup/tmp-disc`. BIN/CUE vão por hardlink quando estão
no mesmo volume (senão, cópia). Depois de uma build boa, `--prepare` (e a opção
de limpeza da página Instalação) apaga `setup/source`, `setup/toolchain` e
`setup/deps`: cada atualização traz o pacote inteiro de novo. Sem eles, um
`--prepare` com o jogo já compilado nesta versão só responde `Already built`.
Sem janela: `"Koudelka Launcher.exe" --install <disco1> [disco2 disco3 disco4]`.

Os fundos são originais, em `packaging/launcher_bg/` (catedral, foyer e pátio góticos enviados pelo Adso, sem arte do jogo; vão no pacote). O ícone do K
gótico (`packaging/icon/koudelka.ico`, também usado no `KoudelkaPC.exe` via
`title.toml`) é gerado por `tools/launcher/make_icon.py`.
`"Koudelka Launcher.exe" --scan-discs <pasta>` imprime no stdout os discos que a página Discos acharia (sai com 0 se achar os 4).
`"Koudelka Launcher.exe" --shots <pasta>` salva uma captura de cada página sem
abrir janela.

## RecompLauncher e releases

- `recomplauncher.json` (raiz) é o manifesto do [RecompLauncher](https://recomplauncher.com)
  (guia: `docs/DEVELOPERS.md` do repo elripalda/RecompLauncher). O `package.py` o copia para
  o topo do zip. Valide contra https://recomplauncher.com/schema/recomplauncher.json.
- Modos sem janela do launcher para ele:
  - `--prepare [--disc1=<arquivo> ... --disc4=<arquivo>]`: copia os discos para `disc/`,
    recompila e grava `KoudelkaPC.build` (versão) só no fim. Imprime `progress <0..1> <texto>`.
    Sem discos e com a build da mesma versão: `progress 1 Already built`. Sem discos e
    versão nova: recompila a partir de `disc/` (`keeps_copy`). Disco ruim: `wrong-input discN`.
  - `--play`: abre `KoudelkaPC.exe --no-launcher` com o disco de boot e espera o jogo fechar.
- `.github/workflows/release.yml`: numa tag `v<VERSION>` gera
  `KoudelkaPC-v<VERSION>-Windows-x64.zip` e cria um **rascunho** de release com
  `docs/release-notes/v<VERSION>.md`. Publicar o rascunho é manual. Sem tag (Run workflow),
  só gera o zip como artefato. No CI o libwebp vem do tarball fixado em
  `psxrecomp/third_party/deps.manifest` (conferido por SHA-256).
- Depois do primeiro release publicado, enviar em https://recomplauncher.com/submit?platform=pc.

## Requisitos

- Windows x64, CMake 3.20+, Ninja e clang (toolchain `cmake-clang-v1`)
- Python 3.11+ e Git
- Imagens dos discos de Koudelka (USA) em `Disc/` (`.chd` ou `.bin/.cue`)

## Build

```powershell
git clone --recurse-submodules https://github.com/Cho1409/koudelka-pc.git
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

### Pacotes HD no launcher

**Pacotes HD** usa a mesma lista da página Discos. O launcher procura `kdtool.exe`
em `setup/`, junto do launcher e em `../kdtool/`, nessa ordem. Os modos sem janela
usam o mesmo processamento da interface, imprimem `progress <0-1> <texto>` em UTF-8
e saem com 0 ou 1. Em caso de falha a última linha contém o erro.

```powershell
& ".\Koudelka Launcher.exe" --build-hd-backgrounds --scale 4 --upscaler simple
& ".\Koudelka Launcher.exe" --build-hd-movies --scale 2 --fps 30 --upscaler realesr-animevideov3 --disc 1 --movie SC00
& ".\Koudelka Launcher.exe" --install-hd-tool realesrgan
& ".\Koudelka Launcher.exe" --install-hd-tool rife
```

Opções comuns são `--disc 1` a `4` (sem filtro usa os discos presentes), `--scale 2`
ou `4` (padrão) e `--upscaler x4plus` ou `x4plus-anime`. Para cenários também há
`simple`. Para vídeos há `realesr-animevideov3` (padrão), `--movie SCxx` e
`--fps 15` (padrão), `30` ou `60`. O log fica em `setup/hdpacks.log`. O launcher
executa uma tarefa por vez. Cancelar ou fechar encerra os processos do Job Object
e limpa a área temporária criada para cada disco. Se o launcher for encerrado à
força, a tarefa seguinte apaga as sobras `setup/hd-XXXXXXXX-XXXX`.

O pacote do jogador não inclui ferramentas de IA nem conteúdo do jogo. Os ZIPs
opcionais do Real-ESRGAN e do RIFE só são pedidos pelo botão ou por
`--install-hd-tool`. URL, tamanho e SHA-256 ficam fixados em
`tools/launcher/src/hdpacks.hpp` (com o hash vazio, o download é recusado). O
WinHTTP aceita apenas HTTPS. O launcher confere tamanho e hash antes de
extrair com o `tar.exe` do Windows. Usa `RECOMPLAUNCHER_DATA` ou, na ausência
dessa variável, `recompdata/` ao lado do launcher. O arquivo parcial fica em
`cache/` e a pasta instalada em `tools/realesrgan/` ou `tools/rife/` dentro
desse diretório. A busca pelo executável aceita uma subpasta do ZIP.

### Cenários em HD feitos pelo jogador

Nenhuma imagem do jogo é distribuída: cada pessoa extrai do próprio disco, amplia
com a ferramenta que preferir e monta o pacote.

1. `kdtool bg-extract <disco.cue|bin|chd> <extraido>`: uma pasta por vista (`/MDT`),
   com `layer_bg.png` (fundo, 320x240), um PNG por grupo da frente (luzes, chamas,
   objetos que cobrem o personagem), `view.json` e `native.bin`.
2. Amplie os PNGs N vezes para outra pasta, com os mesmos nomes (`<ampliado>/<VISTA>/layer_*.png`,
   320N x 240N). O que faltar é ampliado sem filtro.
3. `kdtool bg-pack <extraido> <ampliado> <pacote>/replacements --scale N` (1 a 16).
4. Ligue o mod `psx.enhancement.hd-textures` com `replacements = "true"` e a pasta
   `<pacote>`, em OpenGL, com resolução interna de pelo menos N vezes.

O launcher agrupa até 24 vistas por lote e dá um número único a cada camada.
Antes de ampliar, preenche as partes vazias das camadas (menos as luzes, `blend` 2) com a cena montada,
para a IA não criar emendas no recorte (a máscara final vem dos texels do PS1).
Depois da ampliação em lote, restaura os nomes e executa o `bg-pack`. Os dois
modelos x4plus sempre rodam a 4x. Para obter 2x, o launcher calcula a média de
cada bloco 2×2 com alfa pré-multiplicado. Em modo simples, a pasta de camadas
ampliadas fica vazia e o kdtool usa o vizinho mais próximo.

Os nomes por hash permitem mesclar os lotes e os discos em `replacements/`.
As marcas em `setup/hd-backgrounds/` permitem pular lotes completos. Ao terminar,
o launcher liga `hd-textures`, grava `replacements = "true"` e `dump = "false"`
em `[feature.values]` e o caminho UTF-8 da pasta acima de `replacements/` em
`[feature.resources]`, chave `pack`. Seleciona OpenGL e eleva a resolução interna
se necessário, respeitando o padrão de 4x do runtime.

O contorno dos objetos da frente continua o do PS1, porque a transparência vem dos
texels originais. Formato MDT e nomes dos arquivos: comentários em `tools/kdtool/bg_*.c`.

### Vídeos em HD feitos pelo jogador

Nenhum vídeo do jogo é distribuído: cada pessoa extrai do próprio disco, amplia os
quadros e monta o pacote para o `fmv_hd` do psxrecomp.

1. `kdtool fmv-extract <disco.cue|bin> <saida> [--movie SC00]`: uma pasta por filme de
   `/MOVIE`, com `frames/000000.png` (320x240), `frames.csv` (setores de cada quadro) e
   `movie.json`. Por padrão o quadro sai limpo para ampliar: deblocking nas bordas dos
   blocos 8x8 do MDEC (`--deblock 0-3`, padrão 1, mais forte quanto maior o qscale do
   quadro) e cor interpolada em vez de duplicada (`--chroma smooth|nearest`). `--raw`
   desliga os dois e dá a saída exata do PS1. O runtime reconhece o quadro por médias de
   luma em células de 20x20, que a limpeza quase não muda.
   Comparado em 12 quadros de SC00, SC02, SC05 e SC12 (2026-12-15): o nível 1 tira o
   degrau dos blocos (razão borda/interior de 1,21 para 1,00) e perde 4% de detalhe;
   os níveis 2 e 3 já borram painéis escuros. Entre os modelos, o
   `realesr-animevideov3` ficou melhor: o `x4plus` inventa textura e muda tons escuros,
   e o `x4plus-anime` cria contornos e faixas. Na abertura, o `fmv_hd` aceitou o pacote
   limpo com `misses` parado.
2. Amplie os quadros para outra pasta, com os mesmos números (PNG ou JPG, a partir de 0).
   Com quadros intermediários, use `--sub N`: o número é `quadro * N + k`.
3. `kdtool fmv-pack <saida>/SC00 <quadros_hd> <fmv_hd> [--sub N] [--quality 90]`: grava
   `<fmv_hd>/SC00` e acrescenta o nome ao `liste.txt`.
4. Ponha a pasta `fmv_hd` ao lado do executável, ou aponte `PSX_FMV_HD_DIR` para ela. Só
   vale no OpenGL.

Para cada CHD, o launcher roda `tocue` uma vez. Lista os STRs com `kdtool ls`
e processa um filme por vez. A previsão inicial considera 12 mil quadros por
disco e um filme de 4.500 quadros. O cálculo de espaço livre é refinado pelo
tamanho dos STRs pendentes (10 setores por quadro) e pelo número real de quadros
após a extração. O tempo varia conforme a GPU e o modelo.

O RIFE usa `-m rife-v4.6 -n <quadros × sub>` para 30 ou 60 fps. O arquivo
`i+1` passa a ser o quadro `i`. O RIFE não reconhece cortes e misturaria as duas
cenas, então `scene_cuts()` compara os quadros originais (luma em células de 8x8) e,
no corte, os quadros intermediários repetem o último da cena anterior. É corte quando
a diferença média passa de 8 e de 1,45 vez a maior dos dois pares de cada lado (mais
1). Ajustado em 10 filmes (2026-12-15): nos casos duvidosos, revistos a olho, nenhum
movimento ou fade foi marcado, e 4 cortes colados a movimento rápido escaparam. O `fmv-pack` grava em uma pasta isolada. Só
depois do sucesso o launcher troca a pasta do filme e atualiza `liste.txt`
atomicamente. A marca `hdpack.txt` registra modelo, escala, taxa e quantidade
de quadros. Isso evita refazer o SC00 nos demais discos. Em `launcher.ini`,
`[launcher] hd_movies = false` faz Jogar e `--play` passarem `PSX_FMV_HD_DIR=0`
somente ao processo do jogo.

Medido com o disco 1 numa RTX 5070: cenários a 4x com `x4plus`, cerca de 7 min e
769 MB (2.065 imagens); SC00 a 2x e 60 fps com `realesr-animevideov3`, 108 s e
189 MB (5.700 quadros). No jogo, `fmv_hd` manteve `misses` parado durante o filme e
`hd_textures` aplicou mais de 98% dos desenhos que casaram com o pacote.

O runtime reconhece o cenário no envio para a VRAM. Depois de carregar um save state,
ele continua em 320x240 até o jogo trocar de vista. Abrir e fechar o menu não basta.

`--lba-offset` (24 setores por padrão) compensa o tempo entre ler um quadro e mostrá-lo.
Medido na abertura (SC00): com 23 a 25 o runtime aceitou todos os quadros; com 20 ou 30,
perdeu parte. Comando `fmv_hd` do servidor de debug: `misses` deve ficar parado durante o
filme. Os 4 discos têm 21 filmes ao todo (o runtime aceita até 64 por pasta).

## Testes

Um comando roda o mesmo fluxo do CI, sem nada do jogo:

```powershell
powershell -ExecutionPolicy Bypass -File tools\test.ps1
```

1. `tools/ci/check_repo.py --untracked`: nenhum disco, BIOS, EXE do jogo, memory
   card, segredo, e-mail ou caminho com nome de usuário nos arquivos versionados
   (nem nos ainda não adicionados). Com `--range A..B`, confere também cada
   arquivo de cada commit do intervalo, mesmo que apagado depois.
2. `tools/ci/check_i18n.py`: todo `T("...")`/`TF("...")` do launcher tem linha em
   `lang.cpp` com as quatro traduções e os mesmos `%d`/`%s` na mesma ordem.
3. kdtool: compila e roda `tools/ci/test_kdtool.py`, que monta um disco ISO9660
   sintético (.iso e .bin Mode2) com um PS-X EXE falso e confere `info`, `ls`,
   `extract`, `dump`, `exe` e `funcs`.
4. Launcher: compila e roda `tools/ci/test_hdpacks.py` com discos sintéticos e
   ferramentas simuladas, sem rede nem GPU. Confere também o cancelamento de uma
   árvore de processos. Se o Ninja travar no ambiente restrito do Windows, use
   `$env:CMAKE_GENERATOR = "MinGW Makefiles"` para compilar em `build/test/make/`
   com o mesmo Clang.
5. Salva as 10 páginas nos 5 idiomas (`--shots`) em
   `build\test\launcher\`. `-NoLauncherShots` pula esta parte.

Com o disco do jogador, `-Game` acrescenta o teste do jogo (nunca roda no CI):

```powershell
powershell -ExecutionPolicy Bypass -File tools\test.ps1 -Game
```

Compila a versão release (pule com `-SkipGameBuild`, ou teste outro exe com
`-GameExe <exe>`) e roda sem janela até a primeira batalha (6600 quadros, ~1 min):
START no quadro 600, depois START e Cross alternados a cada 120 quadros. Falha se
o exe não sair limpo, se faltarem capturas, se o áudio estiver mudo, se o nativo
ficar abaixo de `-MinNative` (99,9%) ou se o último quadro ainda parecer a tela de
título. Gera `build\test\game\frames_sheet.png` para olhar; **não versione**, são
quadros do jogo. `-Disc <cue>` escolhe o disco (padrão: disco 1 em `Disc\`).

**CI** (`.github/workflows/ci.yml`): no Ubuntu, `check_repo` na árvore e em cada
commit do PR, mais `check_i18n`; no Windows, baixa o toolchain `cmake-clang-v1`
(mesma versão do local, em cache) e roda `tools\test.ps1 -NoLauncherShots`. Só
os submódulos `third_party/libchdr` e `recomp-ui` são baixados. O runner não tem
OpenGL 3, por isso as capturas do launcher só rodam no local.
## Licença

Código deste repositório: MIT. O psxrecomp (submódulo) mantém a própria
licença, PolyForm Noncommercial 1.0.0, o que torna builds do jogo não
comerciais. Koudelka é marca de seus respectivos donos.
