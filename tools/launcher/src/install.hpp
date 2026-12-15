// Instalação no PC do jogador: lê o disco dele e recompila o jogo localmente,
// com o compilador que vem no pacote (setup/toolchain). Nada do jogo é distribuído.
#pragma once
#include <array>
#include <string>
#include <vector>
#include <filesystem>

struct InstallStatus {
    bool running = false, finished = false, ok = false;
    int step = 0;           // 0 discos, 1 recompilar, 2 montar a pasta
    float progress = 0;     // 0..1 do passo atual
    std::string detail;     // linha curta para a tela
    std::string error;
    std::vector<std::string> tail;  // últimas linhas do log
    double started = 0;     // segundos (GetTickCount64 / 1000)
    int bad_disc = 0;       // 1..4: o disco que não pôde ser preparado
};

bool install_available(const std::filesystem::path& dir);
void install_start(const std::filesystem::path& dir, const std::array<std::string, 4>& discs, bool cleanup);
InstallStatus install_status();
void install_cancel();
// Procura os outros discos ao lado do disco 1 (mesmo nome com "(Disc N)").
std::array<std::string, 4> install_guess_discs(const std::string& disc1);
// Modo sem janela: instala e devolve 0 (ok) ou 1 (falha). Log em setup/install.log.
int install_headless(const std::filesystem::path& dir, const std::array<std::string, 4>& discs);
// Passo de preparação do RecompLauncher (recomplauncher.json, "prepare"): sem
// janela, imprime linhas "progress <0..1> <texto>" no stdout. Discos vazios
// reaproveitam a cópia já guardada em disc/. Devolve 0 (ok) ou 1 (falha).
int install_prepare(const std::filesystem::path& dir, std::array<std::string, 4> discs);
void install_shutdown();
