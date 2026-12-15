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

// 1..4 para os seriais do Koudelka (USA), 0 para qualquer outro.
int koudelka_disc_number(const std::string& serial);

struct DiscScan {
    std::array<std::filesystem::path, 4> found;  // vazio = disco não encontrado
    int count = 0;    // discos do Koudelka (USA) encontrados
    int ignored = 0;  // imagens de PS1 de outro jogo ou de outra região
};

// Procura na pasta (e em subpastas, até dois níveis). Para cada disco prefere
// .cue, depois .chd, depois .bin/.iso.
DiscScan scan_disc_folder(const std::filesystem::path& dir);
