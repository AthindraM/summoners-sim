#pragma once
#include <array>
#include "ability.h"

// Skill point rules (from the League wiki's Champion ability page): one skill point per champion
// level; basic abilities (Q/W/E) go up to rank 5 and ultimates (R) up to rank 3; a basic ability can
// only be ranked once per two levels (rank 1 at level 1, rank 2 at 3, ... rank 5 at 9); the
// ultimate can only be ranked at levels 6, 11 and 16.
inline constexpr int MAX_BASIC_RANK = 5;
inline constexpr int MAX_ULT_RANK = 3;

int max_rank_of(int slot);                       // 5 for Q/W/E, 3 for R, 0 for the innate
int max_rank_at_level(int slot, int level);      // the most a slot can be ranked at this champion level
int ranks_spent(const SkillRanks& ranks);
int skill_points_left(const SkillRanks& ranks, int level);
bool can_rank_up(const SkillRanks& ranks, int slot, int level);
bool can_rank_down(const SkillRanks& ranks, int slot);

// The order skill points are handed out in: the ultimate first (whenever it can be ranked), then
// the three basic abilities in the champion's usual max order.
using SkillPriority = std::array<int, 4>;
SkillPriority make_priority(const std::array<int, 3>& basic_order);

void fit_ranks(SkillRanks& ranks, int level, const SkillPriority& priority);    // make ranks legal for this level
void auto_fill(SkillRanks& ranks, int level, const SkillPriority& priority);    // spend every point that can be spent
SkillRanks auto_ranks(int level, const SkillPriority& priority);                // a full default build
