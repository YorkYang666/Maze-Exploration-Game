#include "MazeValidator.h"

#include <queue>

ValidationResult MazeValidator::validate(const Maze& maze) const {
    ValidationResult result;
    if (maze.size == 0 || maze.grid.empty()) {
        return result;
    }

    std::vector<std::vector<bool>> visited(maze.size, std::vector<bool>(maze.size, false));
    std::vector<std::vector<Position>> parent(maze.size, std::vector<Position>(maze.size, {-1, -1}));
    std::queue<Position> queue;

    for (int row = 0; row < maze.size; ++row) {
        for (int col = 0; col < maze.size; ++col) {
            if (isWalkable(maze.grid[row][col])) {
                ++result.walkableCells;
            }
        }
    }

    queue.push(maze.start);
    visited[maze.start.row][maze.start.col] = true;

    const std::vector<Position> directions = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    while (!queue.empty()) {
        Position current = queue.front();
        queue.pop();
        ++result.reachableCells;

        for (const Position& direction : directions) {
            Position next{current.row + direction.row, current.col + direction.col};
            if (next.row < 0 || next.row >= maze.size || next.col < 0 || next.col >= maze.size) {
                continue;
            }
            if (visited[next.row][next.col] || !isWalkable(maze.grid[next.row][next.col])) {
                continue;
            }
            visited[next.row][next.col] = true;
            parent[next.row][next.col] = current;
            queue.push(next);
        }
    }

    result.connected = result.walkableCells == result.reachableCells;
    result.reachable = visited[maze.end.row][maze.end.col];

    if (result.reachable) {
        Position current = maze.end;
        while (!(current == maze.start)) {
            result.shortestPath.push_back(current);
            current = parent[current.row][current.col];
        }
        result.shortestPath.push_back(maze.start);

        for (int left = 0, right = static_cast<int>(result.shortestPath.size()) - 1; left < right; ++left, --right) {
            std::swap(result.shortestPath[left], result.shortestPath[right]);
        }
        result.shortestDistance = static_cast<int>(result.shortestPath.size()) - 1;
    }

    return result;
}
