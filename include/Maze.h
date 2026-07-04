#ifndef MAZE_H
#define MAZE_H

#include <string>
#include <vector>

struct Position {
    int row = 0;    // 行
    int col = 0;    // 列

    bool operator==(const Position& other) const;
};

// 种类
enum class CellType {
    Start,
    End,
    Wall,
    Path,
    Coin,
    Trap,
    Boss
};

struct Maze {
    int size = 0;
    std::vector<std::vector<CellType>> grid;
    Position start;
    Position end;
    std::vector<Position> coins;
    std::vector<Position> traps;
    std::vector<Position> bosses;
};

bool isWalkable(CellType cell);     // 判断是否可行走
char toChar(CellType cell);         // 将 CellType 转换为字符表示
std::string toString(CellType cell);// 将 CellType 转换为字符串表示

#endif
