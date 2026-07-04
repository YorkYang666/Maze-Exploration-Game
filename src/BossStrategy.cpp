#include "BossStrategy.h"

#include <algorithm>
#include <queue>
#include <stdexcept>
#include <string>
#include <unordered_map>

namespace {
    // 搜索状态节点
    struct SearchState {
        int remainingHealth = 0;
        int turn = 0;
        std::vector<int> cooldowns;
        std::vector<int> sequence;
    };

    // BOSS连战搜索状态节点
    struct CampaignSearchState {
        int bossIndex = 0;
        int remainingHealth = 0;
        int turn = 0;
        std::vector<int> cooldowns;
        std::vector<int> sequence;
        std::vector<int> roundBossIndexes;  // 每回合对应的BOSS下标
        std::vector<int> roundRemainingHealths;     // 每回合打完后的BOSS剩余血量
    };

    // 搜索结果
    struct SearchResult {
        bool canWin = false;
        int minTurns = -1;
        std::vector<int> sequence;
        std::vector<int> cooldownAfter;
    };

    // 单BOSS去重剪枝
    std::string makeKey(const SearchState& state) {
        std::string key = std::to_string(state.remainingHealth) + ":";
        for (int cooldown : state.cooldowns) {
            key += std::to_string(cooldown) + ",";
        }
        return key;
    }

    // 连战专用状态去重
    std::string makeCampaignKey(const CampaignSearchState& state) {
        std::string key = std::to_string(state.bossIndex) + ":" + std::to_string(state.remainingHealth) + ":";
        for (int cooldown : state.cooldowns) {
            key += std::to_string(cooldown) + ",";
        }
        return key;
    }

    // 输入合法性校验
    void validateInput(const std::vector<Skill>& skills, const std::vector<int>& cooldownBefore, int maxTurns) {
        if (skills.empty()) {
            throw std::invalid_argument("至少需要一个玩家技能");
        }
        if (cooldownBefore.size() != skills.size()) {
            throw std::invalid_argument("技能冷却状态数量必须与技能数量一致");
        }
        if (maxTurns < 0) {
            throw std::invalid_argument("最大回合数不能为负数");
        }

        bool hasPositiveDamage = false;
        for (std::size_t i = 0; i < skills.size(); ++i) {
            if (skills[i].cooldown < 0 || cooldownBefore[i] < 0) {
                throw std::invalid_argument("技能冷却不能为负数");
            }
            if (skills[i].damage > 0) {
                hasPositiveDamage = true;
            }
        }
        if (!hasPositiveDamage) {
            throw std::invalid_argument("至少需要一个正伤害技能");
        }
    }

    // 计算在剩余回合数内，当前技能冷却状态下的最大可能伤害（贪心启发式剪枝）
    int maxPossibleDamage(const std::vector<Skill>& skills, const std::vector<int>& cooldowns, int remainingTurns) {
        std::vector<int> simulatedCooldowns = cooldowns;
        int totalDamage = 0;

        for (int turn = 0; turn < remainingTurns; ++turn) {
            int bestIndex = -1;
            // 模拟每回合：优先释放冷却就绪的、伤害最高的技能
            for (std::size_t i = 0; i < skills.size(); ++i) {
                if (simulatedCooldowns[i] == 0 && skills[i].damage > 0) {
                    if (bestIndex == -1 || skills[i].damage > skills[static_cast<std::size_t>(bestIndex)].damage) {
                        bestIndex = static_cast<int>(i);
                    }
                }
            }
            if (bestIndex == -1) {
                for (int& cooldown : simulatedCooldowns) {
                    cooldown = std::max(0, cooldown - 1);
                }
                continue;
            }

            totalDamage += skills[static_cast<std::size_t>(bestIndex)].damage;
            for (int& cooldown : simulatedCooldowns) {
                cooldown = std::max(0, cooldown - 1);
            }
            simulatedCooldowns[static_cast<std::size_t>(bestIndex)] = skills[static_cast<std::size_t>(bestIndex)].cooldown;
        }

        return totalDamage;
    }

    // 计算当前BOSS及后续BOSS的总剩余血量
    int totalRemainingHealth(
        const std::vector<int>& bossHealths,
        int bossIndex,
        int currentRemainingHealth
    ) {
        if (bossIndex >= static_cast<int>(bossHealths.size())) {
            return 0;
        }

        int total = currentRemainingHealth;
        for (std::size_t i = static_cast<std::size_t>(bossIndex + 1); i < bossHealths.size(); ++i) {
            total += bossHealths[i];
        }
        return total;
    }

    // 广度优先搜索求解最少回合击败 Boss
    SearchResult searchBoss(
        int bossHealth,
        const std::vector<Skill>& skills,
        const std::vector<int>& cooldownBefore,
        int maxTurns
    ) {
        validateInput(skills, cooldownBefore, maxTurns);

        SearchResult result;
        result.cooldownAfter = cooldownBefore;
        if (bossHealth <= 0) {
            result.canWin = true;
            result.minTurns = 0;
            return result;
        }

        int maxSkillDamage = 0;
        std::vector<int> skillOrder(skills.size());
        for (std::size_t i = 0; i < skills.size(); ++i) {
            maxSkillDamage = std::max(maxSkillDamage, skills[i].damage);
            skillOrder[i] = static_cast<int>(i);
        }
        std::sort(skillOrder.begin(), skillOrder.end(), [&](int left, int right) {
            return skills[static_cast<std::size_t>(left)].damage > skills[static_cast<std::size_t>(right)].damage;
        });

        std::queue<SearchState> queue;
        queue.push({bossHealth, 0, cooldownBefore, {}});

        std::unordered_map<std::string, int> bestTurns;
        bestTurns[makeKey(queue.front())] = 0;

        // BFS 主循环
        while (!queue.empty()) {
            SearchState current = queue.front();
            queue.pop();

            int remainingTurns = maxTurns - current.turn;
            if (remainingTurns <= 0) {
                continue;
            }

            // 全部都是最高伤害技能，剩余回合能否击败
            int lowerBoundTurns = (current.remainingHealth + maxSkillDamage - 1) / maxSkillDamage;
            if (current.turn + lowerBoundTurns > maxTurns) {
                continue;
            }

            // 剩余回合最多能打的伤害是否大于剩余血量
            if (maxPossibleDamage(skills, current.cooldowns, remainingTurns) < current.remainingHealth) {
                continue;
            }

            for (int skillIndex : skillOrder) {
                const Skill& skill = skills[static_cast<std::size_t>(skillIndex)];
                if (skill.damage <= 0 || current.cooldowns[static_cast<std::size_t>(skillIndex)] > 0) {
                    continue;
                }

                SearchState next = current;
                ++next.turn;
                next.remainingHealth = std::max(0, current.remainingHealth - skill.damage);
                for (int& cooldown : next.cooldowns) {
                    cooldown = std::max(0, cooldown - 1);
                }
                next.cooldowns[static_cast<std::size_t>(skillIndex)] = skill.cooldown;
                next.sequence.push_back(skillIndex);

                if (next.remainingHealth == 0) {
                    result.canWin = true;
                    result.minTurns = next.turn;
                    result.sequence = next.sequence;
                    result.cooldownAfter = next.cooldowns;
                    return result;
                }

                std::string key = makeKey(next);
                auto existing = bestTurns.find(key);
                if (existing == bestTurns.end() || next.turn < existing->second) {
                    bestTurns[key] = next.turn;
                    queue.push(next);
                }
            }
        }

        return result;
    }

    // 广度优先搜索求解最少回合击败连战 Boss
    BossCampaignResult searchCampaign(
        const std::vector<int>& bossHealths,
        const std::vector<Skill>& skills,
        int maxTurns
    ) {
        std::vector<int> initialCooldowns(skills.size(), 0);
        validateInput(skills, initialCooldowns, maxTurns);

        BossCampaignResult result;
        result.revivalCount = 1;
        if (bossHealths.empty()) {
            result.canClear = true;
            result.minTurns = 0;
            result.revivalCount = 0;
            return result;
        }

        for (int health : bossHealths) {
            if (health < 0) {
                throw std::invalid_argument("BOSS 血量不能为负数");
            }
        }

        int firstLivingBoss = 0;
        while (firstLivingBoss < static_cast<int>(bossHealths.size()) && bossHealths[static_cast<std::size_t>(firstLivingBoss)] == 0) {
            ++firstLivingBoss;
        }
        if (firstLivingBoss == static_cast<int>(bossHealths.size())) {
            result.canClear = true;
            result.minTurns = 0;
            result.revivalCount = 0;
            return result;
        }

        int maxSkillDamage = 0;
        std::vector<int> skillOrder(skills.size());
        for (std::size_t i = 0; i < skills.size(); ++i) {
            maxSkillDamage = std::max(maxSkillDamage, skills[i].damage);
            skillOrder[i] = static_cast<int>(i);
        }
        std::sort(skillOrder.begin(), skillOrder.end(), [&](int left, int right) {
            return skills[static_cast<std::size_t>(left)].damage > skills[static_cast<std::size_t>(right)].damage;
        });

        std::queue<CampaignSearchState> queue;
        queue.push({
            firstLivingBoss,
            bossHealths[static_cast<std::size_t>(firstLivingBoss)],
            0,
            initialCooldowns,
            {},
            {},
            {}
        });

        std::unordered_map<std::string, int> bestTurns;
        bestTurns[makeCampaignKey(queue.front())] = 0;

        while (!queue.empty()) {
            CampaignSearchState current = queue.front();
            queue.pop();

            int remainingTurns = maxTurns - current.turn;
            if (remainingTurns <= 0) {
                continue;
            }

            // 全部都是最高伤害技能，剩余回合能否击败
            int remainingHealth = totalRemainingHealth(bossHealths, current.bossIndex, current.remainingHealth);
            int lowerBoundTurns = (remainingHealth + maxSkillDamage - 1) / maxSkillDamage;
            if (current.turn + lowerBoundTurns > maxTurns) {
                continue;
            }

            // 剩余回合最多能打的伤害是否大于剩余血量
            if (maxSkillDamage * remainingTurns < remainingHealth) {
                continue;
            }

            for (int skillIndex : skillOrder) {
                const Skill& skill = skills[static_cast<std::size_t>(skillIndex)];
                if (skill.damage <= 0 || current.cooldowns[static_cast<std::size_t>(skillIndex)] > 0) {
                    continue;
                }

                CampaignSearchState next = current;
                ++next.turn;
                next.remainingHealth = std::max(0, current.remainingHealth - skill.damage);
                for (int& cooldown : next.cooldowns) {
                    cooldown = std::max(0, cooldown - 1);
                }
                next.cooldowns[static_cast<std::size_t>(skillIndex)] = skill.cooldown;
                next.sequence.push_back(skillIndex);
                next.roundBossIndexes.push_back(current.bossIndex);
                next.roundRemainingHealths.push_back(next.remainingHealth);

                // 如果当前BOSS被击败，继续推进到下一个BOSS
                while (next.remainingHealth == 0) {
                    ++next.bossIndex;
                    // 全部BOSS打完，找到全局最优解，直接组装结果返回
                    if (next.bossIndex == static_cast<int>(bossHealths.size())) {
                        result.canClear = true;
                        result.minTurns = next.turn;
                        result.skillIndexes = next.sequence;
                        result.revivalCount = 0;
                        for (int index : next.sequence) {
                            result.skillSequence.push_back(skills[static_cast<std::size_t>(index)].name);
                        }
                        for (std::size_t i = 0; i < next.sequence.size(); ++i) {
                            int index = next.sequence[i];
                            result.rounds.push_back({
                                next.roundBossIndexes[i],
                                skills[static_cast<std::size_t>(index)].name,
                                index,
                                next.roundRemainingHealths[i]
                            });
                        }
                        return result;
                    }
                    // 继续推进到下一个BOSS
                    next.remainingHealth = bossHealths[static_cast<std::size_t>(next.bossIndex)];
                }

                std::string key = makeCampaignKey(next);
                auto existing = bestTurns.find(key);
                if (existing == bestTurns.end() || next.turn < existing->second) {
                    bestTurns[key] = next.turn;
                    queue.push(next);
                }
            }
        }
        return result;
    }

    // 模拟贪心策略的BOSS连战
    GreedyCampaignResult simulateGreedyCampaign(
        const std::vector<int>& bossHealths,
        const std::vector<Skill>& skills,
        int maxTurns
    ) {
        std::vector<int> initialCooldowns(skills.size(), 0);
        validateInput(skills, initialCooldowns, maxTurns);

        GreedyCampaignResult result;
        if (bossHealths.empty()) {
            result.canClear = true;
            return result;
        }

        for (int health : bossHealths) {
            if (health < 0) {
                throw std::invalid_argument("BOSS 血量不能为负数");
            }
        }

        std::vector<int> cooldowns(skills.size(), 0);
        std::size_t bossIndex = 0;
        while (bossIndex < bossHealths.size() && bossHealths[bossIndex] == 0) {
            ++bossIndex;
        }
        if (bossIndex == bossHealths.size()) {
            result.canClear = true;
            return result;
        }
        int remainingHealth = bossHealths[bossIndex];

        while (bossIndex < bossHealths.size() && result.turns < maxTurns) {
            int selectedSkill = -1;
            for (std::size_t i = 0; i < skills.size(); ++i) {
                if (cooldowns[i] == 0 && skills[i].damage > 0) {
                    if (selectedSkill == -1 || skills[i].damage > skills[static_cast<std::size_t>(selectedSkill)].damage) {
                        selectedSkill = static_cast<int>(i);
                    }
                }
            }

            ++result.turns;
            for (int& cooldown : cooldowns) {
                cooldown = std::max(0, cooldown - 1);
            }

            if (selectedSkill == -1) {
                continue;
            }

            const Skill& skill = skills[static_cast<std::size_t>(selectedSkill)];
            remainingHealth = std::max(0, remainingHealth - skill.damage);
            cooldowns[static_cast<std::size_t>(selectedSkill)] = skill.cooldown;
            result.skillSequence.push_back(skill.name);
            result.roundBossIndexes.push_back(static_cast<int>(bossIndex));
            result.roundRemainingHealths.push_back(remainingHealth);

            while (remainingHealth == 0) {
                ++bossIndex;
                if (bossIndex == bossHealths.size()) {
                    result.canClear = true;
                    return result;
                }
                remainingHealth = bossHealths[bossIndex];
            }
        }

        return result;
    }

    std::vector<std::string> toSkillNames(const std::vector<int>& sequence, const std::vector<Skill>& skills) {
        std::vector<std::string> names;
        for (int skillIndex : sequence) {
            names.push_back(skills[static_cast<std::size_t>(skillIndex)].name);
        }
        return names;
    }
}

BossFightResult BossStrategy::solveBoss(
    int bossHealth,
    const std::vector<Skill>& skills,
    const std::vector<int>& cooldownBefore,
    int maxTurns
) const {
    SearchResult searchResult = searchBoss(bossHealth, skills, cooldownBefore, maxTurns);

    BossFightResult result;
    result.canWin = searchResult.canWin;
    result.minTurns = searchResult.minTurns;
    result.skillSequence = toSkillNames(searchResult.sequence, skills);
    result.cooldownBefore = cooldownBefore;
    result.cooldownAfter = searchResult.canWin ? searchResult.cooldownAfter : cooldownBefore;
    result.revivalCount = searchResult.canWin ? 0 : 1;
    return result;
}

BossCampaignResult BossStrategy::solveCampaign(
    const std::vector<int>& bossHealths,
    const std::vector<Skill>& skills,
    int maxTurns
) const {
    return searchCampaign(bossHealths, skills, maxTurns);
}

GreedyCampaignResult BossStrategy::solveGreedyCampaign(
    const std::vector<int>& bossHealths,
    const std::vector<Skill>& skills,
    int maxTurns
) const {
    return simulateGreedyCampaign(bossHealths, skills, maxTurns);
}
