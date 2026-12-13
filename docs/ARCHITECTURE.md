# Arquitetura: recompilação estática de Koudelka (PS1 → PC)

## Referências estudadas

| Projeto | Abordagem | O que aproveitamos |
|---|---|---|
| [Dino Crisis Modern Edition](https://github.com/Rotmill/Dino-Crisis-Modern-Edition) | **Recompilação estática** MIPS → C feita na máquina do usuário com o framework [psxrecomp](https://github.com/RetroPortingToolKit/psxrecomp). Repositório só tem o mod (renderer, câmera, controles, menus, BIOS substituta, hooks por versão do disco). Nada do jogo é distribuído. | Modelo geral do projeto: o usuário fornece o disco, o instalador extrai o EXE, gera C e compila localmente. Hooks por versão de disco em `generated/` e `versions/`. |
| [Parasite Eve PC](https://github.com/khasinski/parasite-eve-pc) | **Port nativo a partir de uma decompilação** existente, com a camada de compatibilidade PsyZ (fork) e SDL. Overlays linkados estaticamente com registro explícito. | Disciplina de runtime: leitura de assets direto da imagem (CHD ou CUE/BIN, multi-disco como um conjunto lógico), `-fno-strict-aliasing`, preservar tempo de vida dos dados e não endereços do PS1. |

## Decisão

Koudelka não tem decompilação pública, então a rota do Parasite Eve (portar
código-fonte decompilado) exigiria anos de decompilação manual antes de rodar
qualquer coisa. Seguimos a rota do **Dino Crisis ME**:

1. **Recompilação estática com psxrecomp.** O executável principal
   (`SLUS_xxx.xx`) vira C gerado automaticamente; overlays carregados do disco
   são capturados e compilados (AOT), com fallback para interpretador só em
   código realocado a cada carga.
2. **Runtime de hardware do psxrecomp** (GPU OpenGL, GTE, SPU, CD-ROM com
   leitura de CHD, MDEC, pads, BIOS HLE/LLE) com SDL3.
3. **Camada própria do projeto** (este repositório): configuração do jogo,
   ferramentas de análise, hooks e, depois, melhorias (resolução interna,
   widescreen, controles modernos).
4. Ao mesmo tempo, **decompilação incremental**: funções identificadas (render,
   batalha, scripts de evento) podem ser reescritas à mão em C e substituir a
   versão recompilada, como hooks. Isso abre caminho para um port nativo no
   longo prazo, sem bloquear o jogo rodando cedo.

### Licença

O framework psxrecomp é **PolyForm Noncommercial 1.0.0**. Este repositório é
MIT e só conterá código nosso; o psxrecomp entra como dependência externa
(submódulo ou download no setup), como faz o Dino Crisis ME. O projeto fica,
portanto, não comercial na prática.

## Regras de ouro

- **Nunca versionar** imagens de disco, BIOS, o executável do jogo, arquivos
  extraídos ou C gerado a partir deles (`.gitignore` cobre isso).
- O C gerado é derivado do disco do usuário e é recriado localmente a cada build.
- Koudelka tem **4 discos**. Cada disco traz sua cópia do executável; a
  primeira tarefa de análise é confirmar se são idênticos (só o disco 1 seria
  recompilado) ou se diferem (hooks por disco).

## Pipeline

```
Disc/*.chd ──kdtool──► extracted/ (SYSTEM.CNF, SLUS_xxx.xx, arquivos de dados)
                           │
                           ├─ kdtool exe/funcs ► mapa inicial (funções, jump tables, BIOS, GTE)
                           │
                           ▼
                 psxrecomp-game (game.toml) ► generated/*.c
                           │
                           ▼
            runtime psxrecomp + src/ (hooks Koudelka) ► koudelka.exe
```

## Estrutura do repositório

Segue o layout de "título" do psxrecomp (`tools/title.py add`):

```
CMakeLists.txt        psxrecomp_add_title() (gerado pelo title.py)
game.toml             identidade do disco, endereços do EXE, opções do runtime
title.toml            manifesto do título
seeds/                sementes de funções para o recompilador (só endereços)
packaging/            receita de release do psxrecomp
mods/                 pacotes de mod pré-carregados
psxrecomp/            framework (submódulo, PolyForm Noncommercial)
recomp-ui/            UI/launcher do framework (submódulo)
tools/kdtool/         C: leitor de BIN/ISO/CHD, CHD->BIN/CUE, ISO9660, PS-X EXE
third_party/libchdr/  leitura de CHD (submódulo, BSD)
docs/                 esta documentação e notas de engenharia reversa
```

O psxrecomp sonda o disco a partir de um `.cue` estilo Redump, por isso o
`kdtool tocue` converte os CHD para `Disc/cue/` (fora do git). O build release
usa só a OpenBIOS (`-DPSXRECOMP_BIOS_STEMS=OpenBIOS`), já que não há BIOS da
Sony na máquina.

## Próximos passos

1. Extrair o executável dos 4 discos e comparar.
2. Rodar `kdtool exe` e `kdtool funcs` para o mapa inicial.
3. Integrar o psxrecomp e gerar o primeiro C a partir do EXE.
4. Fazer o boot até a tela de título; capturar overlays.
5. Mapear formatos de dados (pacotes, texturas TIM, áudio XA, FMV STR).
