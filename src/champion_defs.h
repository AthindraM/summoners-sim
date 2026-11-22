#pragma once
#include "champion.h"
#include <string>
#include <vector>

void load_champion_defs();                       // call once, after InitWindow()
const ChampionDef& get_def(const std::string& name);
std::vector<std::string> champion_names();       // every registered champion, in alphabetical order
void unload_champion_defs();                     // call before CloseWindow()
