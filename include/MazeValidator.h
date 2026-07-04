#ifndef MAZE_VALIDATOR_H
#define MAZE_VALIDATOR_H

#include "Maze.h"

struct ValidationResult {
    bool connected = false;
    bool reachable = false;
    int shortestDistance = -1;
    int walkableCells = 0;
    int reachableCells = 0;
    std::vector<Position> shortestPath;
};

class MazeValidator {
public:
    ValidationResult validate(const Maze& maze) const;  // 验证迷宫的连通性、可达性和最短路径
};

#endif
