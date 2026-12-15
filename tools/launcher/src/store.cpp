#include "store.hpp"
#include <fstream>
#include <sstream>
#include <cstring>
#include <algorithm>

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

std::string unquote(const std::string& v) {
    std::string s = trim(v);
    // Remove comentário depois do valor (fora de aspas).
    if (!s.empty() && s[0] == '"') {
        size_t e = s.find('"', 1);
        return e == std::string::npos ? s.substr(1) : s.substr(1, e - 1);
    }
    size_t c = s.find_first_of("#;");
    if (c != std::string::npos) s = trim(s.substr(0, c));
    return s;
}

std::string quote(const std::string& s) {
    std::string o = "\"";
    for (char c : s) {
        if (c == '\\' || c == '"') o += '\\';
        o += c;
    }
    return o + "\"";
}

static bool is_header(const std::string& line) {
    std::string t = trim(line);
    return !t.empty() && t[0] == '[';
}

static bool key_of(const std::string& line, std::string& key, std::string& value) {
    std::string t = trim(line);
    if (t.empty() || t[0] == '#' || t[0] == ';' || t[0] == '[') return false;
    size_t eq = t.find('=');
    if (eq == std::string::npos) return false;
    key = trim(t.substr(0, eq));
    value = trim(t.substr(eq + 1));
    return true;
}

bool TextDoc::load(const fs::path& p) {
    lines.clear();
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    std::string l;
    while (std::getline(f, l)) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        lines.push_back(l);
    }
    return true;
}

bool TextDoc::save(const fs::path& p) const {
    std::error_code ec;
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    fs::path tmp = p;
    tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        for (const auto& l : lines) f << l << "\n";
        if (!f) return false;
    }
    fs::rename(tmp, p, ec);
    if (ec) {
        fs::copy_file(tmp, p, fs::copy_options::overwrite_existing, ec);
        fs::remove(tmp);
    }
    return !ec;
}

void TextDoc::range(const std::string& section, int& begin, int& end, int& header) const {
    header = -1;
    begin = 0;
    end = (int)lines.size();
    if (section.empty()) {
        for (int i = 0; i < (int)lines.size(); ++i)
            if (is_header(lines[i])) { end = i; break; }
        return;
    }
    std::string want = "[" + section + "]";
    for (int i = 0; i < (int)lines.size(); ++i) {
        if (trim(lines[i]) == want) {
            header = i;
            begin = i + 1;
            end = (int)lines.size();
            for (int j = i + 1; j < (int)lines.size(); ++j)
                if (is_header(lines[j])) { end = j; break; }
            return;
        }
    }
    begin = end = -1;
}

std::string TextDoc::get(const std::string& section, const std::string& key, bool* found) const {
    int b, e, h;
    range(section, b, e, h);
    if (found) *found = false;
    if (b < 0) return "";
    for (int i = b; i < e; ++i) {
        std::string k, v;
        if (key_of(lines[i], k, v) && k == key) {
            if (found) *found = true;
            return unquote(v);
        }
    }
    return "";
}

void TextDoc::set(const std::string& section, const std::string& key, const std::string& literal) {
    int b, e, h;
    range(section, b, e, h);
    std::string line = key + " = " + literal;
    if (b < 0) {
        if (!lines.empty() && !trim(lines.back()).empty()) lines.push_back("");
        lines.push_back("[" + section + "]");
        lines.push_back(line);
        return;
    }
    int last = b - 1;
    for (int i = b; i < e; ++i) {
        std::string k, v;
        if (key_of(lines[i], k, v)) {
            last = i;
            if (k == key) { lines[i] = line; return; }
        }
    }
    int at = last + 1;
    if (last < b) at = b;  // seção vazia (ou topo sem chaves)
    lines.insert(lines.begin() + at, line);
}

void TextDoc::erase(const std::string& section, const std::string& key) {
    int b, e, h;
    range(section, b, e, h);
    if (b < 0) return;
    for (int i = b; i < e; ++i) {
        std::string k, v;
        if (key_of(lines[i], k, v) && k == key) { lines.erase(lines.begin() + i); return; }
    }
}

// ---- mods/state.toml ----------------------------------------------------

int ModState::feature_end(int header) const {
    for (int j = header + 1; j < (int)doc.lines.size(); ++j) {
        std::string t = trim(doc.lines[j]);
        if (t.rfind("[[", 0) == 0) return j;
        if (!t.empty() && t[0] == '[' && t.rfind("[feature.", 0) != 0) return j;
    }
    return (int)doc.lines.size();
}

int ModState::find(const std::string& pkg, const std::string& id) const {
    for (int i = 0; i < (int)doc.lines.size(); ++i) {
        if (trim(doc.lines[i]) != "[[feature]]") continue;
        std::string p, f;
        for (int j = i + 1; j < (int)doc.lines.size() && !is_header(doc.lines[j]); ++j) {
            std::string k, v;
            if (!key_of(doc.lines[j], k, v)) continue;
            if (k == "package_id") p = unquote(v);
            else if (k == "id") f = unquote(v);
        }
        if (p == pkg && f == id) return i;
    }
    return -1;
}

int ModState::ensure(const std::string& pkg, const std::string& id) {
    int i = find(pkg, id);
    if (i >= 0) return i;
    if (doc.lines.empty()) doc.lines.push_back("format_version = 2");
    if (!trim(doc.lines.back()).empty()) doc.lines.push_back("");
    i = (int)doc.lines.size();
    doc.lines.push_back("[[feature]]");
    doc.lines.push_back("package_id = " + quote(pkg));
    doc.lines.push_back("id = " + quote(id));
    return i;
}

bool ModState::get_enabled(const std::string& pkg, const std::string& id, bool* found) const {
    *found = false;
    int i = find(pkg, id);
    if (i < 0) return false;
    for (int j = i + 1; j < (int)doc.lines.size() && !is_header(doc.lines[j]); ++j) {
        std::string k, v;
        if (key_of(doc.lines[j], k, v) && k == "enabled") {
            *found = true;
            return unquote(v) == "true";
        }
    }
    return false;
}

std::string ModState::get_value(const std::string& pkg, const std::string& id, const std::string& key) const {
    int i = find(pkg, id);
    if (i < 0) return "";
    int end = feature_end(i);
    bool in_values = false;
    for (int j = i + 1; j < end; ++j) {
        if (is_header(doc.lines[j])) { in_values = trim(doc.lines[j]) == "[feature.values]"; continue; }
        std::string k, v;
        if (in_values && key_of(doc.lines[j], k, v) && k == key) return unquote(v);
    }
    return "";
}

void ModState::set_enabled(const std::string& pkg, const std::string& id, bool on) {
    int i = ensure(pkg, id);
    int last = i;
    for (int j = i + 1; j < (int)doc.lines.size() && !is_header(doc.lines[j]); ++j) {
        std::string k, v;
        if (!key_of(doc.lines[j], k, v)) continue;
        last = j;
        if (k == "enabled") { doc.lines[j] = std::string("enabled = ") + (on ? "true" : "false"); return; }
    }
    doc.lines.insert(doc.lines.begin() + last + 1, std::string("enabled = ") + (on ? "true" : "false"));
}

void ModState::set_value(const std::string& pkg, const std::string& id, const std::string& key, const std::string& value,
                         const std::string& table) {
    int i = ensure(pkg, id);
    int end = feature_end(i);
    int values = -1;
    for (int j = i + 1; j < end; ++j)
        if (trim(doc.lines[j]) == table) { values = j; break; }
    std::string line = key + " = " + quote(value);
    if (values < 0) {
        int at = end;
        while (at > i + 1 && trim(doc.lines[at - 1]).empty()) --at;
        doc.lines.insert(doc.lines.begin() + at, table);
        doc.lines.insert(doc.lines.begin() + at + 1, line);
        return;
    }
    int last = values;
    for (int j = values + 1; j < end && !is_header(doc.lines[j]); ++j) {
        std::string k, v;
        if (!key_of(doc.lines[j], k, v)) continue;
        last = j;
        if (k == key) { doc.lines[j] = line; return; }
    }
    doc.lines.insert(doc.lines.begin() + last + 1, line);
}

// ---- pacotes de mods ----------------------------------------------------

static void read_manifest(const fs::path& file, ModPackage& pkg) {
    TextDoc d;
    if (!d.load(file)) return;
    ModFeature* cur = nullptr;
    bool top = true, hidden = false;
    auto close = [&]() {
        if (cur && hidden) pkg.features.pop_back();
        cur = nullptr;
        hidden = false;
    };
    for (const auto& l : d.lines) {
        std::string t = trim(l);
        if (!t.empty() && t[0] == '[') {
            close();
            top = false;
            if (t == "[[feature]]") {
                pkg.features.push_back({});
                cur = &pkg.features.back();
            }
            continue;
        }
        std::string k, v;
        if (!key_of(l, k, v)) continue;
        if (top) {
            if (k == "id") pkg.id = unquote(v);
            else if (k == "name") pkg.name = unquote(v);
            else if (k == "version") pkg.version = unquote(v);
            else if (k == "author") pkg.author = unquote(v);
            else if (k == "description") pkg.description = unquote(v);
        } else if (cur) {
            if (k == "id") cur->id = unquote(v);
            else if (k == "name") cur->name = unquote(v);
            else if (k == "description") cur->description = unquote(v);
            else if (k == "default_enabled") cur->default_enabled = unquote(v) == "true";
            else if (k == "hidden") hidden = unquote(v) == "true";
        }
    }
    close();
}

std::vector<ModPackage> scan_mods(const fs::path& mods_dir) {
    std::vector<ModPackage> out;
    std::error_code ec;
    for (const char* sub : {"installed", "bundled"}) {
        fs::path root = mods_dir / sub;
        if (!fs::is_directory(root, ec)) continue;
        for (const auto& pkgdir : fs::directory_iterator(root, ec)) {
            if (!pkgdir.is_directory()) continue;
            // Usa a versão mais nova (ordem alfabética basta para x.y.z simples).
            fs::path best;
            for (const auto& ver : fs::directory_iterator(pkgdir.path(), ec))
                if (fs::exists(ver.path() / "manifest.toml") && (best.empty() || ver.path() > best)) best = ver.path();
            if (best.empty() && fs::exists(pkgdir.path() / "manifest.toml")) best = pkgdir.path();
            if (best.empty()) continue;
            ModPackage p;
            p.dir = best;
            p.installed = std::string(sub) == "installed";
            read_manifest(best / "manifest.toml", p);
            if (p.id.empty()) p.id = pkgdir.path().filename().string();
            if (p.name.empty()) p.name = p.id;
            // Pacotes internos de diagnóstico e integração não interessam ao jogador.
            if (p.id.find(".diagnostics") != std::string::npos || p.id.rfind("psx.integration.", 0) == 0) continue;
            if (p.features.empty()) continue;
            bool dup = false;
            for (auto& o : out) dup |= o.id == p.id;
            if (!dup) out.push_back(p);
        }
    }
    return out;
}

// ---- memory card (formato padrão de 128 KB) ------------------------------

static std::string sjis_to_ascii(const unsigned char* s, size_t n) {
    std::string o;
    for (size_t i = 0; i < n && s[i];) {
        unsigned c = s[i];
        if (c < 0x80) { o += (char)c; ++i; continue; }
        if (i + 1 >= n) break;
        unsigned w = (c << 8) | s[i + 1];
        i += 2;
        if (w == 0x8140) o += ' ';
        else if (w >= 0x824F && w <= 0x8258) o += (char)('0' + (w - 0x824F));
        else if (w >= 0x8260 && w <= 0x8279) o += (char)('A' + (w - 0x8260));
        else if (w >= 0x8281 && w <= 0x829A) o += (char)('a' + (w - 0x8281));
        else if (w == 0x8146) o += ':';
        else if (w == 0x815E) o += '/';
        else if (w == 0x8144) o += '.';
        else if (w == 0x8143) o += ',';
        else if (w == 0x815B || w == 0x817C) o += '-';
        else if (w == 0x8169) o += '(';
        else if (w == 0x816A) o += ')';
        else if (w == 0x8149) o += '!';
        else if (w == 0x8148) o += '?';
        else if (w == 0x8194) o += '#';
        else if (w == 0x8195) o += '&';
        else if (w == 0x8193) o += '%';
        else o += ' ';
    }
    return trim(o);
}

MemoryCard read_card(const fs::path& p) {
    MemoryCard card;
    card.path = p;
    std::ifstream f(p, std::ios::binary);
    std::vector<unsigned char> d((std::istreambuf_iterator<char>(f)), {});
    // .gme/.mcd com cabeçalho: procura o "MC" do frame 0.
    size_t base = 0;
    if (d.size() > 131072) base = d.size() - 131072;
    if (d.size() < 131072 || d[base] != 'M' || d[base + 1] != 'C') return card;
    card.valid = true;
    card.free_blocks = 0;
    for (int b = 1; b <= 15; ++b) {
        const unsigned char* e = &d[base + b * 128];
        if (e[0] == 0x51) {
            CardSave s;
            s.first_block = b;
            unsigned size = e[4] | (e[5] << 8) | (e[6] << 16) | ((unsigned)e[7] << 24);
            s.blocks = std::max(1u, size / 8192u);
            char code[21] = {0};
            memcpy(code, e + 0x0A, 20);
            s.code = code;
            const unsigned char* title = &d[base + b * 8192 + 4];
            s.title = sjis_to_ascii(title, 64);
            if (s.title.empty()) s.title = s.code;
            card.saves.push_back(s);
        } else if ((e[0] & 0xF0) == 0xA0) {
            card.free_blocks++;
        }
    }
    return card;
}

// "]" fora de aspas fecha a lista (um nome de arquivo pode ter colchetes).
static bool closes_list(const std::string& t) {
    bool q = false;
    for (char c : t) {
        if (c == '"') q = !q;
        else if (c == ']' && !q) return true;
    }
    return false;
}

std::vector<std::string> read_disc_list(const fs::path& game_toml) {
    std::vector<std::string> out;
    TextDoc d;
    if (!d.load(game_toml)) return out;
    bool in_game = false, in_list = false;
    for (const auto& l : d.lines) {
        std::string t = trim(l);
        if (!in_list && !t.empty() && t[0] == '[') { in_game = t == "[game]"; continue; }
        if (!in_game) continue;
        if (!in_list) {
            if (t.rfind("discs", 0) == 0 && t.find('[') != std::string::npos) {
                in_list = true;
                t = t.substr(t.find('[') + 1);
            } else continue;
        }
        size_t q = 0;
        while ((q = t.find('"', q)) != std::string::npos) {
            size_t e = t.find('"', q + 1);
            if (e == std::string::npos) break;
            out.push_back(t.substr(q + 1, e - q - 1));
            q = e + 1;
        }
        if (closes_list(t)) break;
    }
    return out;
}

bool write_disc_list(const fs::path& game_toml, const std::vector<std::string>& discs) {
    TextDoc d;
    if (!d.load(game_toml)) return false;
    std::vector<std::string> list = {"discs = ["};
    for (const auto& p : discs) list.push_back("  " + quote(p) + ",");
    list.push_back("]");
    bool in_game = false;
    int game_header = -1;
    for (int i = 0; i < (int)d.lines.size(); ++i) {
        std::string t = trim(d.lines[i]);
        if (!t.empty() && t[0] == '[') { in_game = t == "[game]"; if (in_game) game_header = i; continue; }
        if (!in_game || t.rfind("discs", 0) != 0 || t.find('[') == std::string::npos) continue;
        // A lista termina no primeiro "]" fora de aspas, depois do "[" de abertura.
        int end = i;
        std::string rest = t.substr(t.find('[') + 1);
        while (!closes_list(rest)) {
            if (++end >= (int)d.lines.size()) return false;
            rest = d.lines[end];
        }
        d.lines.erase(d.lines.begin() + i, d.lines.begin() + end + 1);
        d.lines.insert(d.lines.begin() + i, list.begin(), list.end());
        return d.save(game_toml);
    }
    if (game_header < 0) return false;
    d.lines.insert(d.lines.begin() + game_header + 1, list.begin(), list.end());
    return d.save(game_toml);
}