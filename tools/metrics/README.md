# Métricas de tokens

`tokens.csv` guarda uma linha por tarefa (data, tarefa, agente, tokens), para
comparar o gasto antes e depois das regras de economia de 2026-12-17.

- Fim de cada tarefa do Claude: `python tools/metrics/tokens.py transcript <tarefa> <sessão.jsonl>`
  (as sessões ficam em `~/.claude/projects/<projeto>/`), ou `add <tarefa> claude <total>`
  com o número do `/cost`.
- Codex e agy: `add <tarefa> codex <total>` com o número que a ferramenta mostrar.
- Comparar: `python tools/metrics/tokens.py summary --since 2026-12-17`.

Só números e nomes de tarefa: nada de conteúdo das sessões, caminhos pessoais ou dados do jogo.
