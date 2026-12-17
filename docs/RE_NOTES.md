# Notas de engenharia reversa: Koudelka (USA)

Dados levantados com `kdtool` a partir das imagens CHD do usuário.
Nenhum byte do jogo é versionado; só fatos e endereços.

## Discos

| Disco | Volume / serial | Executável de boot |
|---|---|---|
| 1 | SLUS_01051 | `SLUS_010.51` |
| 2 | SLUS_01100 | `SLUS_011.00` |
| 3 | SLUS_01101 | `SLUS_011.01` |
| 4 | SLUS_01102 | `SLUS_011.02` |

`SYSTEM.CNF` (igual nos 4, exceto o nome do BOOT): `TCB=4`, `EVENT=10`,
`STACK=0x80180000`.

**Os 4 executáveis são idênticos byte a byte** (SHA-1 `7DB0F45F…103A`,
677 888 bytes). Só é preciso recompilar um. O nome muda por disco, então o
runtime deve aceitar qualquer um dos quatro.

## Executável principal

| Campo | Valor |
|---|---|
| Entrada (`pc0`) | `0x800A0A20` |
| `gp0` | 0 (o próprio código configura `$gp`) |
| `.text` | `0x80010000`–`0x800B5000` (675 840 bytes) |
| Pilha inicial | `0x801FFFF0` |

Varredura estática (`kdtool exe`):

- 168 960 instruções, 6 650 `JAL` para **1 640 alvos únicos** (candidatos a
  função; o número real será maior por causa de funções só chamadas via ponteiro).
- 3 741 `JR $ra`; **184 `JR reg`** (jump tables de `switch` e stubs de BIOS) e
  **977 `JALR`** (ponteiros de função; uso intenso, típico de máquinas de
  estado/tabelas de callbacks). Esses são os pontos que o recompilador precisa
  resolver via tabela de dispatch.
- Stubs de BIOS: 9 (A0), 29 (B0), 3 (C0). Conjunto pequeno, bom para HLE.
- GTE: 109 comandos, 363 movs, 254 `LWC2`, 88 `SWC2`. O 3D fica em boa parte
  nos overlays.
- 216 `BREAK`: provavelmente checagens de divisão por zero geradas pelo
  compilador (padrão do GCC da PsyQ), não código de depuração.

## Overlays (`/BIN`)

| Arquivo | Tamanho | Id no cabeçalho |
|---|---|---|
| `FIELD.BIN` | 211 632 | 4 |
| `BATTLE.BIN` | 126 908 | 5 |
| `MOVIE.BIN` | 89 272 | 6 |
| `EFFECT.BIN` | 64 160 | ? |
| `CAPTURE.BIN` | 50 220 | ? |
| `GAMEEND.BIN` | 3 248 | ? |
| `DISKNOn.BIN` | ~2 900 | único por disco |
| `SECT.DAT` | 4 096 | tabela de setores? |

- Todos os overlays, exceto `DISKNOn.BIN`, são **idênticos nos 4 discos**.
- **Endereços de carga (confirmados):** `MOVIE`, `FIELD`, `BATTLE`, `CAPTURE`
  (e provavelmente `GAMEEND`) carregam inteiros, sem relocação, em
  **`0x800B6DF0`**; `EFFECT.BIN` carrega logo após o `BATTLE`, em
  **`0x800D5DAC`** (os dois ficam residentes juntos na batalha).
  Evidências: (1) dump de RAM pelo servidor de debug com `MOVIE.BIN` byte a
  byte em `0x800B6DF0` (só 8 bytes de dados diferentes); (2) ~99% dos `JAL`
  internos de cada arquivo caem em início de função com essa base; (3) o
  extrator genérico do psxrecomp chega às mesmas bases sozinho.
- Cabeçalho: palavra 0 é o id do módulo (4 FIELD, 5 BATTLE, 6 MOVIE, 7 CAPTURE,
  8 GAMEEND, 9 EFFECT); palavras em `+0x10` e `+0x18` são ponteiros (entradas).
- O jogo não referencia os arquivos por nome: lê por LBA (tabela em `SECT.DAT`?).
- Perfil AOT em `aot/overlays.json` compila tudo isso junto com o executável.

## Sistema de arquivos

~2 650 entradas no disco 1. Diretórios principais: `BDT`, `BGM`, `BTLBGM`,
`DATA` (texturas `.TEX` da tela de título, `TITLE.SND`), `DISK`, `EFFECT`,
`EVTSOUND`, `MDT`, `MENU`, `MGS`, `MODEL`, `MONSTER`, `MOTION`, `MOVIE`,
`RURI`. Há um arquivo de preenchimento `_ZYXWVUT.ZYX` (~27 MB) no fim do disco.

## Primeiro boot (psxrecomp + OpenBIOS)

Execução sem janela por 5.400 frames (90 s), capturando a cada 300:

- Entrada no jogo no frame 194; logo da Infogrames e FMV de abertura tocam.
- Instruções: 39,7% nativas, **60,3% interpretadas**. O interpretador está
  rodando o código que entra em RAM em tempo de execução, provavelmente
  `MOVIE.BIN` e os demais overlays de `/BIN`. Próximo foco: compilar esses
  overlays (AOT).
- A imagem aparece deslocada na horizontal: o logo é cortado à esquerda e há
  uma faixa preta à direita. Hipótese: faixa de exibição horizontal (GP1
  0x06) ou largura do modo de vídeo. Investigar.
- `bios_hle` não está disponível com a OpenBIOS; as chamadas de kernel ficam LLE.

## Com overlays compilados (AOT estático)

- Instruções interpretadas caíram de **60,3% para 0,01%**. O que sobra é um
  stub da OpenBIOS em RAM (`0x281C`) e 6 palavras que o jogo reescreve no
  próprio `.text` (`0x80095698`…).
- Com START para pular a abertura, a **tela de título** aparece completa e
  centralizada (o deslocamento horizontal só acontece nas FMVs).
- Com NEW GAME + START/X repetidos, o jogo chega à **primeira batalha**
  (grade, personagem e inimigo renderizados), rodando o `BATTLE.BIN` nativo.

## FMVs e áudio

- FMVs em 24 bits (MDEC), 320x240, `display_x=128`: o vídeo ocupa a VRAM em
  x=128..607 (480 halfwords = 320 px), ou seja, a largura inteira.
- A faixa preta à direita vinha do runtime, que por padrão apaga 8 colunas à
  direita de todo quadro de 24 bits (`[video] depth24_trailing_margin`). O
  Koudelka cobre a largura toda, então usamos `depth24_trailing_margin = 0`.
- Áudio gravado com `--capture-wav` (44,1 kHz estéreo, 2 min): som na abertura,
  no menu e na batalha, sem clipping. A qualidade ainda não foi comparada com o
  original.

## Troca de discos

- Os 4 discos estão em `[game] discs` com `disc_serials` (SLUS-01051,
  SLUS-01100, SLUS-01101, SLUS-01102). Converter cada CHD com
  `kdtool tocue` para `Disc/`.
- Boot direto pelo disco 2 chega à tela de título.
- Troca em execução (menu Ctrl+L / F10, ou `disc_select n=2` no servidor de
  debug) com o jogo na abertura: a bandeja abre e fecha, e o jogo continua até
  o título lendo o disco novo.
- Trocar antes do jogo iniciar (ainda na BIOS) travava o boot com a tela
  desligada. Causa: a tampa abre enquanto a OpenBIOS lê o disco (quadros
  ~0-193: Init, SetLoc 00:02:16, SYSTEM.CNF, EXE). O `initCDRom`/a leitura
  falham e a BIOS chama `fatal()` e para. A BIOS da Sony faz o mesmo: não é
  bug de emulação, e o `game.toml` não muda isso.
- Correção no fork `Cho1409/psxrecomp` (branch `koudelka/preboot-disc-change`,
  submódulo aponta para ele): `psx_disc_tray` ganhou um gancho de boot. Antes da
  entrada do jogo, a troca não abre a tampa: o runtime grava o disco escolhido e
  reinicia com ele (o mesmo caminho do "Restart game"). Depois que o jogo
  começa, a troca segue igual. Testado: `disc_select n=2` no quadro 0 reinicia e
  roda a abertura do disco 2; `disc_select n=3` durante o jogo abre e fecha a
  tampa no mesmo processo.
- Sem o menu do jogo (modo sem janela), não há reinício e a troca na BIOS
  continua travando.
- O pedido de troca da própria história (fim do disco 1) ainda não foi testado:
  precisa de um save perto do fim do disco.

## Cheats

- Motor em `src/cheats.c`, plugin `slus-01051.cheats` (pacote em
  `mods/preloaded/packages/`, ligado por padrão). Lê o `cheats.txt` ao lado do
  exe quando o plano de mods ativa (início do jogo) e aplica a cada VBlank, só
  depois de `psx_mod_game_started()`. Tipos: 80 (16 bits), 30 (8 bits),
  D0-D3 / E0-E3 (condição na linha seguinte). Outros tipos são ignorados e
  contados na linha `koudelka cheats:` do stdout.
- Escrever em código não adianta: o jogo roda C recompilado, não as palavras da
  RAM (`psx_mod_write_code_word` marca a página, mas funções chamadas por `jal`
  direto continuam nativas). Os cheats de código desta versão são "store vira
  NOP" (`2400` na metade alta). Equivalente: o endereço efetivo do store é
  desviado para uma área privada (`psx_mod_register_memory_address_plugin`), com
  os stores em `[recompiler] mod_instruction_sites`:
  - `0x8008AFB4` `sb v1, 0x8C(a0)` (Infinite Items and Ammo, `8008AFB6 2400`).
    Testado: com o cheat, o tiro da SA Pistol na primeira batalha não desconta
    (`0x801D9610` fica 5; sem o cheat vai a 4).
  - `0x800621CC` `sw v0, 0x1C4(a1)` (Stop Timer, `800621CE 2400`). Não executou
    até a primeira batalha, então o efeito ainda não foi visto.
- Infinite Bonus Points (`D00B6D4A` + `800DCEEA`/`800DCF0A`) troca desvios no
  overlay FIELD: sem equivalente, fica fora da lista padrão.
- Endereços de RAM conferidos na primeira batalha: HP da primeira personagem em `0x801D13C8`
  (169/169 sem cheat, 9999 com), nível em `0x801D142F` (99 com cheat).
  `0x800A4540` (Reset Timer) é um contador de quadros escrito em `0x80019210`.
  Os outros endereços vêm da lista consolidada (GameHacking / CodeTwink) sem
  teste individual.
- O launcher grava a lista consolidada (todos desligados) quando não existe
  `cheats.txt`, e ligar um cheat desliga os que escrevem o mesmo endereço (ex.:
  No Random Battles x Constant Random Battles).

## Conquistas (Recomp Achievements)

- Biblioteca: submódulo `third_party/RecompAchievements` (C, licença livre para jogos),
  ligada pelo `CMakeLists.txt` e por `link_libraries` no `title.toml`. Plugin em
  `src/achievements.c` (pacote `slus-01051.achievements`, ligado por padrão). Fora do
  RecompLauncher (sem `RL_SESSION`) as chamadas não fazem nada.
- A lista (títulos, pontos, ícones) fica no site do RecompLauncher; o rascunho que
  mandamos é `docs/achievements/koudelka.json` (fonte `events`). Teste sem launcher:
  `RL_ACH_TEST=docs\achievements\koudelka.json` (+ `RL_ACH_TEST_LOG=<arquivo>`); o
  `tools\test.ps1 -Game` confere que `new_game` desbloqueia.
- Eventos: `new_game`, `first_battle_won`, `reach_disc_2..4`, `level_20`, `level_40`,
  `battles_won_100`, `battles_won_300` e `movie_<nome>` para cada vídeo de `MOVIE/`
  (ex.: `movie_SC01`, `movie_ENDING`). A lista decide quais vídeos valem conquista,
  então dá para corrigir sem recompilar.
- Cada conquista é um predicado na RAM: verdadeiro depois de visto falso desde o
  último load vira `rl_ach_event`; verdadeiro já no primeiro olhar vira
  `rl_ach_event_earlier` (o save já tinha). Cheats ligados, save state e rewind
  deixam a sessão Casual.
- Endereços conferidos (disco 1, jogo novo até a primeira batalha):
  - Módulo ativo: palavra em `0x800B6DF0` (4 FIELD, 5 BATTLE, 6 MOVIE, 8 GAMEEND).
    Derrota leva ao módulo 8 (tela GAME OVER).
  - Vitória: o módulo sai de 5 e a XP do grupo subiu. XP em `0x801CE114`
    (James), `0x801CFB0C` (Edward), `0x801D1504` (Koudelka); nível em
    `0x801CE03F`, `0x801CFA37`, `0x801D142F`. As batalhas vencidas são contadas por
    nós em `achievements_stats.txt` ao lado do exe (o jogo não guarda).
  - Estrutura de unidade: o bloco de status começa com o ponteiro `0x80017ADC`; HP
    atual/máximo em +0x14/+0x16. O inimigo da primeira batalha ficou em
    `0x80171C8C` (alocado no heap; procure pelo ponteiro).
  - Tempo de jogo em quadros: `0x800A4540` (conta desde a entrada do jogo, inclusive
    no título). Um salto indica load do memory card (ainda não testado com save).
  - Flags de história: bloco a partir de `0x801D93F0`, todo zero no jogo novo; a
    primeira batalha liga o bit 5 de `0x801D9400`. O jogo novo é detectado por esse
    bloco zerado no FIELD.
  - Último seek do CD (CdlLOC em BCD): `0x800B2E18`. Durante um vídeo ele fica no
    início do arquivo, e o plugin compara com a extensão do arquivo no disco montado
    (`psx_mod_disc_file_extent`). Testado: `movie_SC01` depois do NEW GAME.
  - Tabela de arquivos do disco carregada (`DISKNOn.BIN`): string
    `KoudelkaDiscNoN` em `0x801CB3A0` (heap; ainda não usada).
- Chefes e finais: as lutas não têm flag nem vídeo próprio. No fim de cada
  batalha sai `win_d<disco>_hp_<HP>` ou `lose_d<disco>_hp_<HP>`, com o HP máximo do
  inimigo mais forte. As unidades de batalha começam com o ponteiro `0x80017ADC`
  (HP atual/máximo em +0x14/+0x16); as dos inimigos ficam no heap abaixo de
  `0x801CD000` e são lidas duas vezes por segundo durante a luta. Vitória: a EXP do
  grupo subiu ou nenhum inimigo tinha HP na última leitura (lutas com chefe não dão
  EXP). Medido no jogo (USA): Elaine casulo 11664, forma final 22201, uma batalha
  aleatória do disco 4 6889. Os outros chefes usam o HP do LP do lparchive (Giant
  Plant 1500, Seekers 1200, Mummy Bride 1225, Doppelgangers 961, Mad Fly 3025, Dark
  Young 2916, Thief 2116, Chimera 4225, Gug 5329, Scapegoat 9216, Apostle 8281,
  Patrick's Vine 10201), ainda sem conferir: os da Elaine no LP (11811/22801) não
  batem com a versão USA.
- Finais: vídeo `SC19` depois de vencer a forma final da Elaine (final bom) e
  `SC20` depois de perder (final canônico); `SC18` toca antes, nos dois. Conferido
  pelo Adso jogando as duas partidas a partir do save público.
- Save público (GameFAQs, DexDrive `.gme`: cartão bruto depois de 3904 bytes de
  cabeçalho), disco 4: ao carregar, saem na hora (como earlier) primeira vitória,
  discos 2 a 4 e níveis 20 e 40. Detecção do load e endereços do grupo conferidos.
- Título no disco 4: START abre NEW GAME/CONTINUE; X sozinho começa um jogo novo.
  No campo, o nome da sala bloqueia o andar até apertar X.
- Ferramentas: `tools/debug/ram.py` (dump/peek/diff da RAM), `drive.py` (botões e
  módulo pelo servidor de debug), `xref.py` (disassembly e referências num dump).
  O exe de debug roda sem janela com `--hidden-window`.

## 60 fps e pacotes HD (marco 1, 2026-12-15)

- **Taxa de quadros:** o jogo redesenha a cena a cada VBlank (60 Hz) no campo e na
  batalha; a câmera da batalha já anda a 60. Os personagens andavam a 30 porque o
  relógio das poses, `func_80041C18`, arredonda o contador de VBlank (`0x800A4540`,
  escrito em `0x80019210`) para par: `addiu v0, zero, -2` em `0x80041C44` e
  `and v0, v1, v0`. O modo manual da mesma função (`running == 0`) soma 2 por chamada.
  A pose vem do tempo decorrido (`func_8003E658`: relógio em `char+0x1C0`, início em
  `+0xF8`, chave em `+0x11E`; interpolação de rotação `0x800410F4`, de posição
  `func_8003ED10`), então tirar a máscara dá 60 fps sem mudar a velocidade.
  `src/smooth_animation.c` substitui a função nativamente (pacote
  `slus-01051.smooth-animation`, desligado por padrão; launcher, Gráficos).
  Testado no disco 1: campo, ataques, magia, dano e som do golpe nos mesmos quadros,
  portas, menu, salvar/carregar; `test.ps1 -Game` 99,989% nativo. Heal começa ~4
  quadros depois. Cenas em tempo real (MCF, módulo 7) ficam a 30 e FMVs a 15: o
  movimento vem gravado no disco.
- **Cenários (`/MDT`, 288 no disco 1):** cada arquivo é uma vista 320x240 montada com
  ladrilhos 16x16 de páginas 8bpp (64x256 palavras, enviadas por GP0(A0) em
  `(base + 64p, 256)`, base 384 no campo) e CLUTs em linhas alocadas em tempo de
  execução. Os ladrilhos são desenhados a cada quadro como sprites 16x16
  (GP0 7Ch/7Eh); nunca há imagem montada fora da tela, por isso o dump do mod de
  texturas sai embaralhado. Layout do MDT em `tools/kdtool/bg_*.c`. Pacote:
  `kdtool bg-extract` / `bg-pack` (nomes `texupload-P8`/`STP8` iguais aos do dump).
  O chão da batalha é 3D (192 PolyFT4, `/BDT`), formato não decodificado.
- **FMVs:** 21 filmes STR v2 (`SC00`..`SC20`, `SC00` em todos os discos com os mesmos
  LBAs), 320x240, 15 fps, áudio XA. Pacote `fmv_hd` com `kdtool fmv-extract` /
  `fmv-pack` (`--lba-offset 24`). O limite do runtime era 16 filmes: subiu para 64
  no fork (PR 1140 no upstream).

## Outras versões (Europe, France, Germany, Italy, Spain, Japan)

Análise dos 24 discos (2026-12-15). Cada versão tem um EXE só, igual nos seus
4 discos; seriais em `tools/region.py`. A configuração de cada uma fica em
`regions/<id>/` (`game.toml`, `aot/overlays.json`, seeds) e `python
tools/region.py <id>` a copia por cima da raiz (a raiz commitada é a USA; o
`check_repo.py` confere). O launcher faz o mesmo na instalação, pelo serial do
disco 1.

| Versão | Entrada | text_size | Overlays | EFFECT |
|---|---|---|---|---|
| USA SLUS-01051 | 0x800A0A20 | 0xA5000 | 0x800B6DF0 | 0x800D5DAC |
| Europe SLES-02897 | 0x800A0DFC | 0xA5800 | 0x800B71D0 | 0x800D6218 |
| France SLES-02898 | 0x800A0D7C | 0xA5800 | 0x800B7140 | 0x800D6220 |
| Germany SLES-02899 | 0x800A0E5C | 0xA5800 | 0x800B7228 | 0x800D62EC |
| Italy SLES-02900 | 0x800A0E44 | 0xA5800 | 0x800B7208 | 0x800D62CC |
| Spain SLES-02901 | 0x800A0E98 | 0xA5800 | 0x800B7278 | 0x800D6358 |
| Japan SLPS-02460 | 0x8009F4E4 | 0xA4000 | 0x800B59F0 | 0x800D4B24 |

- Endereços de código (stores dos cheats, relógio de pose, contador de VBlank,
  último seek) achados casando o código da USA por padrão de instrução (opcode
  e registradores, sem imediatos): `src/koudelka_region.h`. Os plugins
  descobrem a versão pelas duas instruções de store na RAM.
- Heap (`ram_checked`): conferido nas 7 versões na primeira batalha vencida
  (EXP da Koudelka 0 → 62; a vitória liga o bit 5 de `story_flags+0x10`).
  Valores em `src/koudelka_region.h`. Europe e Italy: personagens 0x14/0x0C/0x04
  bytes antes da USA, flags iguais. France, Germany e Spain: mais 4 bytes antes,
  flags em 0x801D93EC. Japão: a estrutura do personagem tem 12 bytes a menos
  entre +0x50 e +0x78 (nível +0x6F, EXP +0x144), timer em +0x174; Círculo
  confirma e Cross cancela (um teste automático precisa de Círculo).
- Dados: BDT, BGM, EFFECT, EVTSOUND, MODEL, MOTION, MGS iguais em todas. Nos
  MDT a imagem do cenário (seções 0 e 1) é idêntica; mudam só script e texto.
  FMVs PAL: 320x256 a 12,5 fps, SC00 dividida em SC00/SC00A/SC00B. Japão: SC01
  e SC02 iguais às da USA.
- Todas testadas até a primeira batalha vencida, 99,986% a 99,99% nativo.
  Europe: título no quadro 900, instalação pelo launcher testada. As faixas azuis do quadro 300 são da animação da
  Infogrames.
- 60 fps: o relógio de pose é o mesmo na USA e no Japão (testado no Japão). Nas
  versões PAL ele devolve `(contador & ~1) * 6 / 5` (máscara em v1, palavra
  `0x2403FFFE` em +0x2C) para seguir a linha do tempo de 60 Hz; o plugin devolve
  `contador * 6 / 5` (50 poses por segundo). Ainda não testado em jogo.
- Pacotes HD: cenários PAL funcionam (288 vistas, mesmos nomes da USA). Vídeos
  PAL (320x256, 12,5 fps) ainda não: `fmv.c` exige altura 240, `fmv_pack.c` e o
  `hdpacks.cpp` fixam 320x240 a 15 fps; o launcher recusa vídeos HD nas versões
  europeias com uma mensagem.
- O primeiro inimigo pode subir os próprios atributos na luta (HP máximo 256
  para 289, nas duas versões): o evento de chefe usa o HP máximo de quando a
  unidade foi vista pela primeira vez.

## Wait num botão só (menu de comandos da batalha)

- O menu Action / Move / Wait / Status é um widget do `BATTLE.BIN`, alocado no heap
  (USA: `0x801590C0` na primeira batalha). Para achá-lo num dump, procure a vtable
  dele (USA `0x800B7924`), que fica em `menu+0x18`.
- **Botões:** o tratador de tecla apertada é `func_800D19F0` (USA; `a0` = menu, `a1` =
  evento do controle, botões em `+0x18` na ordem do PS1, ativo em 1). Ele só é chamado
  quando o menu tem o foco: submenu de Action, escolha de casa ou alvo, Status e campo
  têm outros tratadores. Usa Triângulo (Cross no Japão) para voltar, L1/R1 e L2/R2 para
  a câmera e passa o resto para a lista genérica `func_80063340` (direcional, L1/R1,
  confirmar). **Nenhum testa Quadrado (`0x8000`)**, por isso ele foi o botão escolhido.
  Nas versões PAL o botão de voltar vem de um mapa de botões na RAM (`mapa+0x1EE`).
- **Comandos:** quatro widgets filhos, a cada 0x78 bytes: `menu+0x54FC` Action,
  `+0x5574` Move, `+0x55EC` Wait, `+0x5664` Status (Japão: `0x52DC`, `0x5354`,
  `0x53CC`, `0x5444`). Em cada um, `+0x00` é "desligado", `+0x18` a vtable e `+0x68` o
  id (4, 5, 6, 7). Confirmar chama o método "ativar" (vtable `+0x14`, USA
  `0x80062988`), que manda o id para `func_800D1B68`; este grava o resultado em
  `menu+0x5754` (Japão `+0x5538`; 3 = nada escolhido, 6 = Wait) e fecha o menu.
- **Plugin:** `src/battle_wait.c` (pacote `slus-01051.battle-wait`, ligado por padrão;
  launcher, Controls) intercepta a entrada do tratador. Com Quadrado, faz as mesmas
  verificações do jogo (entrada liberada, lista parada, comando ligado) e chama o
  "ativar" do Wait. O resto segue para o código original. Um contador
  `battle_wait.used` aparece em `mod_counters` no servidor de debug.

| Versão | Tratador (`battle_menu_pad`) | Wait (`battle_wait_item`) | Ativar | Entrada travada |
|---|---|---|---|---|
| USA | 0x800D19F0 | 0x55EC | 0x80062988 | 0x8005618C |
| Europe | 0x800D1DD8 | 0x55EC | 0x80062CB8 | 0x80056334 |
| France | 0x800D1DE0 | 0x55EC | 0x80062C40 | 0x800563E0 |
| Germany | 0x800D1EAC | 0x55EC | 0x80062D20 | 0x8005637C |
| Italy | 0x800D1E8C | 0x55EC | 0x80062D08 | 0x80056388 |
| Spain | 0x800D1F18 | 0x55EC | 0x80062D5C | 0x800563E4 |
| Japan | 0x800D044C | 0x53CC | 0x80061260 | 0x800549C8 |

**Testes (2026-12-16, primeira batalha, builds de debug sem janela, nas 7 versões):**
Quadrado no menu de comandos dá resultado 6 (Wait); no submenu de Action, na escolha de
casa, em Status e no campo, o plugin não age; a batalha foi vencida usando o botão. Na USA, a
sequência de resultados do menu (3, 6, 3) é a mesma do Wait escolhido com o cursor, e com
a opção desligada Quadrado não faz nada. Nessa batalha o menu costuma reabrir logo
depois do Wait, dos dois jeitos: é do jogo.

## Memory card e jogo além da abertura

- Cartões em `card1.mcd`/`card2.mcd` (128 KB, formato padrão) na pasta do
  executável, ou em `--memcard-dir`. O cartão novo já sai formatado.
- CONTINUE → Load → "Memory Card slot 1": o jogo verifica o cartão ("Checking...")
  e volta sem erro (cartão vazio). Leitura OK.
- Jogado pelo servidor de debug (`set_input`): primeira batalha vencida (menu
  Action/Move/Wait, ataque, itens e magia recebidos), exploração do primeiro
  cenário e menu de campo (Heal/Status/Equip/Items/Map/Formation/Read/Config).
- **Gravar ainda não testado**: o jogo só salva em salas com [S] antes do nome
  (Temporary Save, botão Círculo). Não cheguei a uma por automação.
- Automação: no campo, o jogo precisa de ~20 quadros de botão pressionado.

## Pacote local

- `dist/KoudelkaPC`: o exe importa só DLLs do sistema. Ele lê `KoudelkaPC.game.toml`,
  e os discos ficam na junção `disc` → `Disc/`. Testado sem argumentos: boot até o título, 99,99% nativo.
- O empacotador do framework precisa do MSYS2 com ZLIB (`C:\msys64\mingw64`). O toolchain
  `cmake-clang-v1` não tem zlib, e o configure falha em `recomp-persistence-core`.

## Próximos passos

1. Localizar no EXE o carregador de overlays (referências às strings
   `\BIN\FIELD.BIN` etc.) e confirmar endereço de carga e formato do cabeçalho.
2. Integrar o psxrecomp: gerar C do EXE e configurar os overlays (AOT por
   endereço fixo, método `fixed_address_files`).
3. Boot até a tela de título.
