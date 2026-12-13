/* Substituto de git.exe para a compilação no PC do jogador.
 *
 * O pacote do jogador não traz Git nem um repositório. As ferramentas do
 * psxrecomp só pedem a revisão (git rev-parse) e aceitam a falha ("nogit"),
 * mas esperam encontrar o programa. Este stub responde como um git fora de
 * um repositório. */
#include <stdio.h>
int main(void) {
    fputs("fatal: not a git repository (Koudelka PC player package)\n", stderr);
    return 128;
}
