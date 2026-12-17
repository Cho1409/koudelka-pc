# Launcher e pacote: fatos ocasionais

Detalhes completos em `docs/DEVELOPMENT.md`; aqui só o que já custou tempo.

- `tools/launcher/` gera `Koudelka Launcher.exe` (SDL3 + ImGui). Gráficos e som
  vão para `settings.toml` (`[video]`/`[audio]`); os mods `psx.enhancement.*`
  (resolução, PGXP, CRT) estão aposentados no runtime.
- FXAA, mipmaps, anisotrópico e suavização das FMVs só valem no OpenGL.
- Fundos do launcher: `packaging/launcher_bg/` (originais, sem arte do jogo).
  A arte em `Koudelka_Art/` não é usada nem versionada.
- Sem `KoudelkaPC.exe`, o launcher abre na página Instalação e recompila do
  disco do jogador (`--install <disco1> [...]` sem janela; log em `setup/install.log`).
- Não use `PSX_DEPS_OFFLINE=1`: o psxrecomp o recusa mesmo com o libwebp pré-baixado.
- O empacotador do framework (`package_title_release.ps1`) falha sem MSYS2/ZLIB
  (`C:\msys64`); use `tools/launcher/package.py`.
- Cheats: `src/cheats.c` lê `cheats.txt` ao iniciar e aplica a cada VBlank;
  escrita em código só com store em `[recompiler] mod_instruction_sites`
  (`docs/RE_NOTES.md`, seção Cheats).
- Pasta local para jogar: `dist/KoudelkaPC/` (ignorada; montagem em `docs/DEVELOPMENT.md`).
