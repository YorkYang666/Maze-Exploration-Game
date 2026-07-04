#ifndef RESOURCE_PLANNER_H
#define RESOURCE_PLANNER_H

#include "Maze.h"
#include <vector>

struct ResourceDpStep {
    Position position;
    int cellValue = 0;
    int bestValue = 0;
};

struct ResourcePlanResult {
    int maxResource = 0;
    int coinsCollected = 0;
    int trapsTriggered = 0;
    std::vector<Position> fullPath;
    std::vector<Position> resourcePath;
    std::vector<ResourceDpStep> dpSteps;
};

struct AnyStartPlanResult {
    int optimalSteps = 0;
    int maxResource = 0;
    int coinsCollected = 0;
    int trapsTriggered = 0;
    int subtreeEdges = 0;
    int diameter = 0;
    Position startPoint;
    Position endPoint;
    std::vector<Position> walkPath;
    std::vector<Position> collectedCoins;
};

class ResourcePlanner {
public:
    ResourcePlanResult plan(const Maze& maze) const;
    ResourcePlanResult planBeforeBoss(const Maze& maze) const;
    AnyStartPlanResult planAnyStart(const Maze& maze) const;

private:
    ResourcePlanResult planWithBossAccess(const Maze& maze, bool allowBossCell) const;
    // 岔路结果
    struct SubtreePlan {
        int value = 0;
        int coins = 0;
        int traps = 0;
        std::vector<Position> path;
    };

    // 递归遍历非主路分支
    SubtreePlan solveSubtree(
        const Maze& maze,
        Position current,
        const std::vector<std::vector<std::vector<Position>>>& children,
        const std::vector<std::vector<bool>>& onMainPath,
        std::vector<ResourceDpStep>& dpSteps
    ) const;

    // 单个格子的资源分值
    int resourceValue(CellType cell) const;
};

#endif
