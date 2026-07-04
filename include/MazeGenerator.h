#ifndef MAZE_GENERATOR_H
#define MAZE_GENERATOR_H

#include "Maze.h"

#include <functional>
#include <random>
#include <string>

class MazeGenerator {
public:
    using GenerationCallback = std::function<void(const Maze&, const std::string&)>;

    Maze generate(int size, const std::string& algorithm = "dfs", unsigned int seed = 0, GenerationCallback callback = nullptr);// 生成迷宫

private:
    void generateByDfs(Maze& maze, std::mt19937& rng, const GenerationCallback& callback);                  // 使用深度优先搜索算法生成迷宫
    void generateByDivision(Maze& maze, std::mt19937& rng, const GenerationCallback& callback);             // 使用递归分治算法生成迷宫
    void generateByBfs(Maze& maze, std::mt19937& rng, const GenerationCallback& callback);                  // 使用广度优先搜索算法生成迷宫
    void generateByGreedy(Maze& maze, std::mt19937& rng, const GenerationCallback& callback);               // 使用贪心算法生成迷宫
    void generateByMst(Maze& maze, std::mt19937& rng, const GenerationCallback& callback);                  // 使用最小生成树(Prim贪心)算法生成迷宫
    void carveFrom(Maze& maze, Position current, std::mt19937& rng, const GenerationCallback& callback);    // 递归挖掘迷宫路径
    void divideArea(Maze& maze, int top, int bottom, int left, int right, std::mt19937& rng, const GenerationCallback& callback); // 递归分割迷宫区域
    void placeResources(Maze& maze, std::mt19937& rng, const GenerationCallback& callback);                 // 放置金币、陷阱和Boss
    bool inBounds(const Maze& maze, Position position) const;
    void notify(const Maze& maze, const GenerationCallback& callback, const std::string& message) const;     // 通知可视化层刷新
};

#endif
