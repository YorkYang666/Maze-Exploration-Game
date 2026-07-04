#ifndef VISUALIZATION_H
#define VISUALIZATION_H

#include "Maze.h"
#include "MazeValidator.h"
#include "ResourcePlanner.h"

#include <string>

class Visualization {
public:
    void printMaze(const Maze& maze) const;                         // 打印迷宫的可视化表示
    void printMazeFrame(const Maze& maze, const std::string& message) const; // 打印迷宫生成过程帧
    void printValidation(const ValidationResult& result) const;     // 打印迷宫验证结果的可视化表示
    void printResourcePlan(const ResourcePlanResult& result) const; // 打印动态规划资源路径结果
    void printAnyStartPlan(const AnyStartPlanResult& result) const; // 打印任意起点最优资源收集路径
};

#endif
