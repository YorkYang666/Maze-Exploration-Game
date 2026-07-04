#include "Visualization.h"

#include <iostream>

void Visualization::printMaze(const Maze& maze) const {
    for (const auto& row : maze.grid) {
        for (CellType cell : row) {
            std::cout << toChar(cell) << ' ';
        }
        std::cout << '\n';
    }
}

void Visualization::printMazeFrame(const Maze& maze, const std::string& message) const {
    std::cout << "\x1B[2J\x1B[H";
    std::cout << "迷宫生成过程\n";
    std::cout << "当前步骤: " << message << "\n\n";
    for (const auto& row : maze.grid) {
        for (CellType cell : row) {
            std::cout << toChar(cell) << ' ';
        }
        std::cout << '\n';
    }
    std::cout << "\n图例: S 起点  E 终点  # 墙  空格 通路  G 金币  T 陷阱  B BOSS\n";
    std::cout.flush();
}

void Visualization::printValidation(const ValidationResult& result) const {
    std::cout << "\n验证结果\n";
    std::cout << "连通性: " << (result.connected ? "是" : "否") << '\n';
    std::cout << "可达性: " << (result.reachable ? "是" : "否") << '\n';
    std::cout << "可行走单元格: " << result.walkableCells << '\n';
    std::cout << "可达单元格: " << result.reachableCells << '\n';
    std::cout << "最短距离: " << result.shortestDistance << '\n';
}

void Visualization::printResourcePlan(const ResourcePlanResult& result) const {
    std::cout << "\n动态规划资源收集路径规划\n";
    std::cout << "最多资源价值: " << result.maxResource << '\n';
    std::cout << "收集金币数量: " << result.coinsCollected << '\n';
    std::cout << "触发陷阱数量: " << result.trapsTriggered << '\n';
    std::cout << "完整移动路径长度: " << result.fullPath.size() << '\n';
    std::cout << "动态规划状态转移过程:\n";
    for (const ResourceDpStep& step : result.dpSteps) {
        std::cout << "DP[" << step.position.row << "][" << step.position.col << "] = ";
        std::cout << "当前格价值 " << step.cellValue << ", 最优累计价值 " << step.bestValue << '\n';
    }
    std::cout << "最优资源收集路径(不含起点和终点): ";
    for (std::size_t i = 0; i < result.resourcePath.size(); ++i) {
        std::cout << '(' << result.resourcePath[i].row << ',' << result.resourcePath[i].col << ')';
        if (i + 1 < result.resourcePath.size()) {
            std::cout << " -> ";
        }
    }
    std::cout << '\n';
}

void Visualization::printAnyStartPlan(const AnyStartPlanResult& result) const {
    std::cout << "\n任意起点最优资源收集路径/步数\n";
    std::cout << "最多资源价值: " << result.maxResource << '\n';
    std::cout << "收集金币数量: " << result.coinsCollected << '\n';
    std::cout << "触发陷阱数量: " << result.trapsTriggered << '\n';
    std::cout << "最小子树边数: " << result.subtreeEdges << '\n';
    std::cout << "子树直径: " << result.diameter << '\n';
    std::cout << "最短步数: " << result.optimalSteps << '\n';
    std::cout << "最优起点: (" << result.startPoint.row << ',' << result.startPoint.col << ")\n";
    std::cout << "最优终点(最后一个金币): (" << result.endPoint.row << ',' << result.endPoint.col << ")\n";

    std::cout << "金币收集顺序: ";
    for (std::size_t i = 0; i < result.collectedCoins.size(); ++i) {
        std::cout << '(' << result.collectedCoins[i].row << ',' << result.collectedCoins[i].col << ')';
        if (i + 1 < result.collectedCoins.size()) {
            std::cout << " -> ";
        }
    }
    std::cout << '\n';

    std::cout << "行走路径(共 " << result.walkPath.size() << " 个节点, "
              << result.optimalSteps << " 步): ";
    for (std::size_t i = 0; i < result.walkPath.size(); ++i) {
        std::cout << '(' << result.walkPath[i].row << ',' << result.walkPath[i].col << ')';
        if (i + 1 < result.walkPath.size()) {
            std::cout << " -> ";
        }
    }
    std::cout << '\n';
}
