# Comandos de rotina para liberar sem pedir permissão (PROPOSTA)

Proposta, **não aplicada**: a decisão é do Adso. Se aprovar, o bloco abaixo vai
para `.claude/settings.json` (versionado) em `permissions.allow`. Nada que apague,
reescreva histórico, mexa na `main` ou publique release entra na lista.

```json
{
  "permissions": {
    "allow": [
      "Bash(git status:*)",
      "Bash(git diff:*)",
      "Bash(git log:*)",
      "Bash(git show:*)",
      "Bash(git branch:*)",
      "Bash(git fetch:*)",
      "Bash(git switch:*)",
      "Bash(git checkout -b:*)",
      "Bash(git add:*)",
      "Bash(git commit:*)",
      "Bash(git push -u origin claude/*)",
      "Bash(git push -u origin chore/*)",
      "Bash(git push -u origin fix/*)",
      "Bash(git push -u origin feat/*)",
      "Bash(git push origin v*)",
      "Bash(python psxrecomp/tools/title.py build:*)",
      "Bash(python tools/launcher/package.py:*)",
      "Bash(python tools/region.py:*)",
      "Bash(python -I tools/debug/*)",
      "Bash(python tools/ci/*)",
      "Bash(cmake -S tools/kdtool:*)",
      "Bash(cmake --build build/*)",
      "Bash(powershell -ExecutionPolicy Bypass -File tools/test.ps1:*)",
      "Bash(powershell -ExecutionPolicy Bypass -File tools/test-copy.ps1:*)",
      "Bash(gh api repos/Cho1409/koudelka-pc/*)"
    ]
  }
}
```

Notas:

- `git push origin v*` só faz sentido depois do merge do PR de release; se o
  Adso preferir confirmar cada tag, tire essa linha.
- `gh api` cobre leitura e escrita (labels, PRs). Para só leitura, troque por
  regras com `--method GET` ou deixe de fora.
- No PowerShell os caminhos aparecem com `\`; inclua as duas grafias se o
  Claude Code no Windows não casar as regras.
