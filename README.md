# Koudelka PC

RecompilaÃ§Ã£o estÃ¡tica de **Koudelka** (PlayStation, 1999) para PC, em C.

> Este repositÃ³rio **nÃ£o contÃ©m nenhum dado do jogo**. VocÃª precisa da sua
> prÃ³pria cÃ³pia dos discos. O cÃ³digo do jogo Ã© recompilado localmente a partir
> do seu disco.

Inspirado em [Dino Crisis Modern Edition](https://github.com/Rotmill/Dino-Crisis-Modern-Edition)
e [Parasite Eve PC](https://github.com/khasinski/parasite-eve-pc).
Detalhes da abordagem em [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Estado

Fase inicial: ferramentas de extraÃ§Ã£o e anÃ¡lise do executÃ¡vel.

## Requisitos

- CMake 3.20+, Ninja e um compilador C (clang ou gcc)
- Imagens dos discos de Koudelka (USA) em `.chd`, `.bin/.cue` ou `.iso`, em `Disc/`

## Build das ferramentas

```sh
git clone --recurse-submodules https://github.com/Cho1409/Koudelka.git
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=clang
cmake --build build
```

## Uso do kdtool

```sh
build/kdtool info    "Disc/Koudelka (USA) (Disc 1).chd"
build/kdtool ls      "Disc/Koudelka (USA) (Disc 1).chd" -r
build/kdtool extract "Disc/Koudelka (USA) (Disc 1).chd" SLUS_xxx.xx extracted/SLUS_xxx.xx
build/kdtool exe     extracted/SLUS_xxx.xx
build/kdtool funcs   extracted/SLUS_xxx.xx > extracted/functions.csv
```

Tudo em `extracted/` fica fora do git.

## LicenÃ§a

CÃ³digo deste repositÃ³rio: MIT. O framework de recompilaÃ§Ã£o psxrecomp, quando
integrado, mantÃ©m a prÃ³pria licenÃ§a (PolyForm Noncommercial 1.0.0).
Koudelka Ã© marca de seus respectivos donos.
