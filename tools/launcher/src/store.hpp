// Leitura e escrita dos arquivos que o jogo usa, preservando o resto do texto:
// settings.toml, mods/state.toml, keybinds.ini, input.ini e memory cards.
#pragma once
#include <string>
#include <vector>
#include <filesystem>

namespace fs = std::filesystem;

std::string trim(const std::string& s);
std::string unquote(const std::string& s);
std::string quote(const std::string& s);

// Editor linha a linha de TOML/INI simples ("chave = valor" em seções [nome]).
// Mantém comentários, ordem e chaves desconhecidas.
struct TextDoc {
    std::vector<std::string> lines;
    bool load(const fs::path& p);
    bool save(const fs::path& p) const;
    // Seção "" = topo do arquivo. Devolve "" se não houver.
    std::string get(const std::string& section, const std::string& key, bool* found = nullptr) const;
    void set(const std::string& section, const std::string& key, const std::string& literal);
    void erase(const std::string& section, const std::string& key);
private:
    void range(const std::string& section, int& begin, int& end, int& header) const;
};

// mods/state.toml (formato 2): blocos [[feature]] com [feature.values].
struct ModState {
    TextDoc doc;
    bool get_enabled(const std::string& pkg, const std::string& id, bool* found) const;
    std::string get_value(const std::string& pkg, const std::string& id, const std::string& key) const;
    void set_enabled(const std::string& pkg, const std::string& id, bool on);
    void set_value(const std::string& pkg, const std::string& id, const std::string& key, const std::string& value,
                   const std::string& table = "[feature.values]");
private:
    int find(const std::string& pkg, const std::string& id) const;  // linha do [[feature]]
    int feature_end(int header) const;
    int ensure(const std::string& pkg, const std::string& id);
};

struct ModFeature { std::string id, name, description; bool default_enabled = false; };
struct ModPackage {
    std::string id, name, version, author, description;
    fs::path dir;
    bool installed = false;  // mods/installed (true) ou bundled (false)
    std::vector<ModFeature> features;
};
std::vector<ModPackage> scan_mods(const fs::path& mods_dir);

struct CardSave { int first_block = 0; int blocks = 0; std::string code, title; };
struct MemoryCard {
    fs::path path;
    bool valid = false;
    int free_blocks = 15;
    std::vector<CardSave> saves;
};
MemoryCard read_card(const fs::path& p);

// Lista "discs = [...]" de um game.toml.
std::vector<std::string> read_disc_list(const fs::path& game_toml);
// Regrava a lista "discs = [...]" do [game] de um game.toml (o resto fica igual).
bool write_disc_list(const fs::path& game_toml, const std::vector<std::string>& discs);
