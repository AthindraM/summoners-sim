#include "skills.h"
#include <algorithm>

int max_rank_of(int slot) {
    if (slot == Slot::R) return MAX_ULT_RANK;
    if (slot == Slot::Q || slot == Slot::W || slot == Slot::E) return MAX_BASIC_RANK;
    return 0;
}

int max_rank_at_level(int slot, int level) {
    if (slot == Slot::R) return level >= 16 ? 3 : level >= 11 ? 2 : level >= 6 ? 1 : 0;
    if (slot == Slot::Q || slot == Slot::W || slot == Slot::E) return std::min(MAX_BASIC_RANK, (level + 1) / 2);
    return 0;
}

int ranks_spent(const SkillRanks& r) { return r[Slot::Q] + r[Slot::W] + r[Slot::E] + r[Slot::R]; }

int skill_points_left(const SkillRanks& r, int level) { return level - ranks_spent(r); }

bool can_rank_up(const SkillRanks& r, int slot, int level) {
    if (max_rank_of(slot) == 0) return false;
    return r[slot] < max_rank_at_level(slot, level) && ranks_spent(r) < level;
}

bool can_rank_down(const SkillRanks& r, int slot) { return max_rank_of(slot) > 0 && r[slot] > 0; }

SkillPriority make_priority(const std::array<int, 3>& basic_order) {
    return {Slot::R, basic_order[0], basic_order[1], basic_order[2]};
}

void fit_ranks(SkillRanks& r, int level, const SkillPriority& priority) {
    r[Slot::P] = 0;
    for (int slot : {Slot::Q, Slot::W, Slot::E, Slot::R}) r[slot] = std::clamp(r[slot], 0, max_rank_at_level(slot, level));
    // still more ranks than points: take them back from the lowest priority first
    while (ranks_spent(r) > level) {
        bool removed = false;
        for (int i = (int)priority.size() - 1; i >= 0 && !removed; i--) {
            if (r[priority[i]] > 0) { r[priority[i]]--; removed = true; }
        }
        if (!removed) break;
    }
}

void auto_fill(SkillRanks& r, int level, const SkillPriority& priority) {
    while (ranks_spent(r) < level) {
        bool spent = false;
        for (int slot : priority) {
            if (can_rank_up(r, slot, level)) { r[slot]++; spent = true; break; }
        }
        if (!spent) break;   // nothing left that the rules allow
    }
}

SkillRanks auto_ranks(int level, const SkillPriority& priority) {
    SkillRanks r{};
    auto_fill(r, level, priority);
    return r;
}
