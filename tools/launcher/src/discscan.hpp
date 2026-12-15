// Identifica os discos do Koudelka pelo serial do SYSTEM.CNF, com qualquer
// nome de arquivo (.cue, .chd, .bin ou .iso). Usa o leitor de disco do kdtool.
// Cada versão (USA, Europe, France, Germany, Italy, Spain, Japan) é uma build
// à parte: a mesma tabela está em tools/region.py e em regions/<id>/.
#pragma once
#include <array>
#include <filesystem>
#include <string>

// "SLUS-01051" etc. do disco (BOOT do SYSTEM.CNF), ou "" se não for um disco de PS1 legível.
std::string disc_serial(const std::filesystem::path& image);

struct KoudelkaRegion {
    const char* id;          // "usa", "europe"... (pasta regions/<id>/)
    const char* name;        // "USA", "Europe"... (como nos nomes dos discos)
    const char* serials[4];  // discos 1 a 4; o do disco 1 é o [game] id do game.toml
};
constexpr int kRegionCount = 7;
extern const KoudelkaRegion kRegions[kRegionCount];

// Índice em kRegions pelo id ("europe") ou pelo serial de qualquer disco; -1 se nenhum.
int region_by_id(const std::string& id);
int region_by_serial(const std::string& serial);

// 1..4 para os seriais do Koudelka (qualquer versão; a versão vai em *region),
// 0 para qualquer outro.
int koudelka_disc_number(const std::string& serial, int* region = nullptr);

struct DiscScan {
    std::array<std::filesystem::path, 4> found;  // vazio = disco não encontrado
    int count = 0;    // discos achados da versão escolhida
    int ignored = 0;  // imagens de PS1 de outro jogo ou de outra versão
    int region = -1;  // versão dos discos achados (índice em kRegions)
};

// Procura na pasta (e em subpastas, até dois níveis). Para cada disco prefere
// .cue, depois .chd, depois .bin/.iso. Com want_region < 0 fica com a versão
// de que achou mais discos (empate: a primeira da tabela).
DiscScan scan_disc_folder(const std::filesystem::path& dir, int want_region = -1);
std::filesystem::path cue_data_track(const std::filesystem::path& cue);
