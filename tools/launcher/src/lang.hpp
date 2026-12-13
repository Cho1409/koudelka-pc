// Idiomas do launcher. O texto-fonte é o inglês: T("Play") devolve a tradução
// do idioma atual, ou o próprio inglês se não houver tradução.
#pragma once
#include <string>
#include <vector>

enum Lang { LANG_EN, LANG_PT, LANG_JA, LANG_RU, LANG_ZH, LANG_COUNT };

void lang_set(int lang);
int lang_get();
const char* lang_code(int lang);      // "en", "pt-BR", "ja", "ru", "zh-CN"
const char* lang_name(int lang);      // nome no próprio idioma
int lang_from_code(const std::string& code);  // desconhecido -> LANG_EN
std::vector<std::string> lang_all_text(int lang);  // todo o texto do idioma (para montar a fonte)

const char* T(const char* en);
std::string TF(const char* en, ...);  // T() + printf
