#include "Maze.h"

bool Position::operator==(const Position& other) const {
    return row == other.row && col == other.col;
}

bool isWalkable(CellType cell) {
    return cell != CellType::Wall;
}

char toChar(CellType cell) {
    switch (cell) {
        case CellType::Start:
            return 'S';
        case CellType::End:
            return 'E';
        case CellType::Wall:
            return '#';
        case CellType::Path:
            return ' ';
        case CellType::Coin:
            return 'G';
        case CellType::Trap:
            return 'T';
        case CellType::Boss:
            return 'B';
    }
    return '?';
}

std::string toString(CellType cell) {
    return std::string(1, toChar(cell));
}
