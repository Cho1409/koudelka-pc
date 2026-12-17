# Koudelka PC — roadmap

Estado do projeto (conferido no git log, nas tags e em `docs/RE_NOTES.md`).
Atualize este arquivo a cada release ou marco; o CLAUDE.md só aponta para cá.

## Versões lançadas

| Versão | Data | Destaques |
|---|---|---|
| v0.1.0 | 2026-12-14 | Primeiro release: USA (4 discos), launcher próprio que recompila do disco do jogador, save states, rewind, cheats, FXAA/mipmaps/anisotrópico, manifesto do RecompLauncher |
| v0.2.0 | 2026-12-15 | 24 conquistas do Recomp Achievements |
| v0.3.0 | 2026-12-16 | As 7 versões (USA, Europe, France, Germany, Italy, Spain, Japan), animação a 60 fps opcional, página HD Packs, zip de 137 MB, ~1,1 GB instalado |

Notas de cada versão em `docs/release-notes/`. As releases saem pelo
`.github/workflows/release.yml` (rascunho na tag `vX.Y.Z`); passo a passo na
skill `release`.

## O que funciona

- Boot pela OpenBIOS, abertura, FMVs, som, título, NEW GAME, batalhas,
  exploração, menu de campo, memory card (salvar e carregar testados na USA),
  troca de disco durante o jogo e na BIOS. Nativo: 99,99%.
- As 7 versões compilam, dão boot e vencem a primeira batalha, com e sem a
  animação a 60 fps.
- Launcher (SDL3 + ImGui, 5 idiomas): instalação a partir do disco, Discos,
  Saves, Gráficos, Som, Controles, Cheats, Mods e HD Packs; modos `--prepare`
  e `--play` para o RecompLauncher.
- Pacotes HD feitos pelo jogador: cenários 2x/4x e FMVs a 15/30/60 fps (só NTSC).

## Em andamento

- PR #22: RetroAchievements em modo casual (issue #20).
- Branch `claude/auto-run`: corrida automática no campo (issue #19), aguardando
  o OK para o PR.
- Pesquisa de widescreen/ultrawide só nas batalhas (issues #19 e #23); prova de
  conceito proposta.

## Pendências conhecidas

- Fora da USA: som de ouvido, salvar e carregar e troca de discos sem teste;
  só 2 cheats valem.
- PAL: FMVs em HD não suportadas (320x256 a 12,5 fps); correção dos 60 fps no
  PAL sem teste em jogo.
- HP dos chefes nas conquistas: a maioria vem de guia, sem conferir.
- Jogo ainda não zerado do começo ao fim.

## Próximos marcos

1. Acompanhamentos do PAL (FMVs HD, testes de jogo).
2. Linux (tarball + AppImage) e depois macOS.
3. Depois: 60 fps interpolado de verdade (adaptador de cena), mais otimização
   de tamanho e de código.

Descartado: widescreen no campo (cenários pré-renderizados em 4:3).
