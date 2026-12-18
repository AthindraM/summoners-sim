#include "champion_defs.h"
#include "champions/camille.h"
#include "champions/darius.h"
#include "champions/garen.h"
#include "champions/mordekaiser.h"
#include "champions/nasus.h"
#include <map>

static std::map<std::string, ChampionDef> defs;

// Load an image, resize it to a square, and cut it into a circle (transparent corners).
static Texture2D load_circle_texture(const std::string& path, int diameter) {
    Image img = LoadImage(path.c_str());
    if (img.data == nullptr) return Texture2D{};   // draw() falls back to a placeholder

    ImageResize(&img, diameter, diameter);
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);

    Color* px = (Color*)img.data;
    float r = diameter / 2.0f;
    for (int y = 0; y < diameter; y++) {
        for (int x = 0; x < diameter; x++) {
            float dx = x + 0.5f - r, dy = y + 0.5f - r;
            if (dx * dx + dy * dy > r * r) px[y * diameter + x].a = 0;
        }
    }

    Texture2D tex = LoadTextureFromImage(img);
    UnloadImage(img);
    return tex;
}

static void add(ChampionDef def) {
    def.sprite = load_circle_texture(def.sprite_path, (int)(def.radius * 2));
    std::string name = def.name;
    defs[name] = std::move(def);
}

// ---- ADD NEW CHAMPIONS HERE: one block + one image in assets/champions/ ----
// (stats below are approximate placeholders, tune them however you like)
// Abilities go in slots P, Q, W, E, R. Empty slots are skipped, e.g.:
//     darius.abilities[Slot::Q] = make_ability<DariusQ>();
void load_champion_defs() {
    ChampionDef darius{.name = "Darius", .sprite_path = "assets/champions/darius.png", .radius = 45,
                       .health = 652, .health_regen = 10, .movement_speed = 340, .armor = 37,
                       .magic_resist = 32, .attack_damage = 64, .ability_power = 0,
                       .health_growth = 114, .health_regen_growth = 0.95f, .armor_growth = 5.2f,
                       .magic_resist_growth = 2.05f, .attack_damage_growth = 5,
                       .mana = 263, .mana_growth = 58, .mana_regen = 6.6f, .mana_regen_growth = 0.35f};
    darius.abilities[Slot::P] = make_ability<DariusPassive>();
    darius.abilities[Slot::Q] = make_ability<DariusQ>();
    darius.abilities[Slot::W] = make_ability<DariusW>();
    darius.abilities[Slot::E] = make_ability<DariusE>();
    darius.abilities[Slot::R] = make_ability<DariusR>();
    add(std::move(darius));

    ChampionDef garen{.name = "Garen", .sprite_path = "assets/champions/garen.png", .radius = 45,
                      .health = 690, .health_regen = 8, .movement_speed = 340, .armor = 38,
                      .magic_resist = 32, .attack_damage = 69, .ability_power = 0,
                      .health_growth = 98, .health_regen_growth = 0.5f, .armor_growth = 4.2f,
                      .magic_resist_growth = 1.55f, .attack_damage_growth = 4.5f};
    garen.abilities[Slot::P] = make_ability<GarenPassive>();
    garen.abilities[Slot::Q] = make_ability<GarenQ>();
    garen.abilities[Slot::W] = make_ability<GarenW>();
    garen.abilities[Slot::E] = make_ability<GarenE>();
    garen.abilities[Slot::R] = make_ability<GarenR>();
    add(std::move(garen));

    ChampionDef nasus{.name = "Nasus", .sprite_path = "assets/champions/nasus.png", .radius = 45,
                      .health = 650, .health_regen = 9, .movement_speed = 350, .armor = 34,
                      .magic_resist = 32, .attack_damage = 67, .ability_power = 0,
                      .health_growth = 104, .health_regen_growth = 0.9f, .armor_growth = 4.7f,
                      .magic_resist_growth = 2.05f, .attack_damage_growth = 4,
                      .mana = 326, .mana_growth = 62, .mana_regen = 7.45f, .mana_regen_growth = 0.5f};
    nasus.abilities[Slot::P] = make_ability<NasusPassive>();
    nasus.abilities[Slot::Q] = make_ability<NasusQ>();
    nasus.abilities[Slot::W] = make_ability<NasusW>();
    nasus.abilities[Slot::E] = make_ability<NasusE>();
    nasus.abilities[Slot::R] = make_ability<NasusR>();
    add(std::move(nasus));

    ChampionDef mordekaiser{.name = "Mordekaiser", .sprite_path = "assets/champions/mordekaiser.png", .radius = 45,
                            .health = 645, .health_regen = 5, .movement_speed = 335, .armor = 37,
                            .magic_resist = 32, .attack_damage = 61, .ability_power = 0,
                            .health_growth = 104, .health_regen_growth = 0.75f, .armor_growth = 4.2f,
                            .magic_resist_growth = 2.05f, .attack_damage_growth = 4};
    mordekaiser.abilities[Slot::P] = make_ability<MordekaiserPassive>();
    mordekaiser.abilities[Slot::Q] = make_ability<MordekaiserQ>();
    mordekaiser.abilities[Slot::W] = make_ability<MordekaiserW>();
    mordekaiser.abilities[Slot::E] = make_ability<MordekaiserE>();
    mordekaiser.abilities[Slot::R] = make_ability<MordekaiserR>();
    add(std::move(mordekaiser));

    ChampionDef camille{.name = "Camille", .sprite_path = "assets/champions/camille.png", .radius = 45,
                        .health = 650, .health_regen = 8.5f, .movement_speed = 340, .armor = 35,
                        .magic_resist = 32, .attack_damage = 68, .ability_power = 0,
                        .health_growth = 99, .health_regen_growth = 0.8f, .armor_growth = 4.5f,
                        .magic_resist_growth = 2.05f, .attack_damage_growth = 3.8f,
                        .mana = 375, .mana_growth = 52, .mana_regen = 8.15f, .mana_regen_growth = 0.75f};
    camille.abilities[Slot::P] = make_ability<CamillePassive>();
    camille.abilities[Slot::Q] = make_ability<CamilleQ>();
    camille.abilities[Slot::W] = make_ability<CamilleW>();
    camille.abilities[Slot::E] = make_ability<CamilleE>();
    camille.abilities[Slot::R] = make_ability<CamilleR>();
    add(std::move(camille));
}

const ChampionDef& get_def(const std::string& name) {
    return defs.at(name);   // throws if the name isn't registered
}

std::vector<std::string> champion_names() {
    std::vector<std::string> names;
    for (const auto& entry : defs) names.push_back(entry.first);
    return names;
}

void unload_champion_defs() {
    for (auto& [name, def] : defs) {
        if (def.sprite.id != 0) UnloadTexture(def.sprite);
    }
    defs.clear();
}
