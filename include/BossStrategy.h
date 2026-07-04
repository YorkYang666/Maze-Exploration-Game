#ifndef BOSS_STRATEGY_H
#define BOSS_STRATEGY_H

#include <string>
#include <vector>

struct Skill {
    std::string name;
    int damage = 0;
    int cooldown = 0;
};

// 单次战斗的结果
struct BossFightResult {
    bool canWin = false;
    int minTurns = -1;
    std::vector<std::string> skillSequence;
    std::vector<int> cooldownBefore;
    std::vector<int> cooldownAfter;
    int revivalCount = 0;
};

// 每一个回合的完整战斗快照
struct BossCampaignRound {
    int bossIndex = 0;
    std::string skillName;
    int skillIndex = 0;
    int remainingHealth = 0;
};

// 分支界限整个BOSS连战的结果
struct BossCampaignResult {
    bool canClear = false;
    int minTurns = -1;
    std::vector<std::string> skillSequence;
    std::vector<int> skillIndexes;
    std::vector<BossCampaignRound> rounds;
    int revivalCount = 0;
};

// 贪心策略的BOSS连战结果
struct GreedyCampaignResult {
    bool canClear = false;
    int turns = 0;
    std::vector<std::string> skillSequence;
    std::vector<int> roundBossIndexes;
    std::vector<int> roundRemainingHealths;
};

class BossStrategy {
public:
    // 传入初始冷却状态，返回详细战斗结果
    BossFightResult solveBoss(
        int bossHealth,
        const std::vector<Skill>& skills,
        const std::vector<int>& cooldownBefore,
        int maxTurns
    ) const;

    // 分支界限BOSS连战，传入每个BOSS的血量，返回详细战斗结果
    BossCampaignResult solveCampaign(
        const std::vector<int>& bossHealths,
        const std::vector<Skill>& skills,
        int maxTurns
    ) const;

    // 贪心策略的BOSS连战，传入每个BOSS的血量，返回详细战斗结果
    GreedyCampaignResult solveGreedyCampaign(
        const std::vector<int>& bossHealths,
        const std::vector<Skill>& skills,
        int maxTurns
    ) const;
};

#endif
