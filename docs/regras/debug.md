# Servidor de debug e roteiros de jogo

Uso ocasional: só ao depurar o jogo rodando. Tudo aqui vale para a versão de debug
(`--mode debug`, saída em `build\debug\`).

## Servidor

- Ligue com `PSX_DEBUG_SERVER=1` e `--debug-port 4370`. O boot leva de 30 a 60 s.
- `python -I tools\debug\one.py 4370 <cmd> [k=v ...]`: um comando, por exemplo
  `frame`, `gpu`, `vram_peek x= y= w= h=`, `screenshot path=`, `disc_select n=N`,
  `disc_tray_log`.
- `python -I tools\debug\act.py <saida.png> START CROSS:20 wait:3 ...`: aperta
  botões via `set_input` e salva uma captura no fim.
- `python -I tools\debug\sheet.py <saida.png> <colunas> <imgs...>`: mosaico de
  capturas (leia o mosaico, não cada PNG de 1600x1200).
- `python -I tools\debug\wav_stats.py <arquivo.wav>`: níveis do áudio a cada 5 s.
- `ram.py`, `xref.py`, `drive.py`: leitura de RAM, referências cruzadas no EXE e
  roteiros mais longos (veja o cabeçalho de cada um).

## Tempo dos botões

- No campo, o jogo precisa de ~20 quadros de botão apertado (`TRI:20` fecha o
  menu; Círculo abre o menu de campo). Na batalha, 6 quadros bastam.
- `--input-script <arquivo>`: linhas `<quadro> START` ou `<quadro> -` (soltar).

## Atalhos pela abertura

- START no quadro 600 pula a abertura; o título aparece por volta do quadro 1000.
- START e Cross alternados a cada 120 quadros (segurando 20) levam à primeira
  batalha por volta do quadro 2400. Só START não passa do título.
