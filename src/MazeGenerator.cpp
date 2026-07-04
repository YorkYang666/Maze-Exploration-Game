#include "MazeGenerator.h"

#include <algorithm>
#include <queue>
#include <stdexcept>

Maze MazeGenerator::generate(int size, const std::string& algorithm, unsigned int seed, GenerationCallback callback) {
    if (size < 5) {
        throw std::invalid_argument("迷宫大小必须至少为5");
    }

    if (size % 2 == 0) {
        ++size;
    }

    if (algorithm != "dfs" && algorithm != "division" && algorithm != "bfs" && algorithm != "greedy" && algorithm != "mst") {
        throw std::invalid_argument("目前只实现了dfs、division、bfs、greedy和mst迷宫生成算法");
    }

    std::mt19937 rng(seed == 0 ? std::random_device{}() : seed);
    Maze maze;
    maze.size = size;
    maze.grid.assign(size, std::vector<CellType>(size, CellType::Wall));
    maze.start = {1, 1};
    maze.end = {size - 2, size - 2};

    if (algorithm == "dfs") {
        generateByDfs(maze, rng, callback);
    } else if (algorithm == "division") {
        generateByDivision(maze, rng, callback);
    } else if (algorithm == "bfs") {
        generateByBfs(maze, rng, callback);
    } else if (algorithm == "greedy") {
        generateByGreedy(maze, rng, callback);
    } else if (algorithm == "mst") {
        generateByMst(maze, rng, callback);
    }
    maze.grid[maze.start.row][maze.start.col] = CellType::Start;
    notify(maze, callback, "标记起点 S");
    maze.grid[maze.end.row][maze.end.col] = CellType::End;
    notify(maze, callback, "标记终点 E");
    placeResources(maze, rng, callback);

    return maze;
}

// DFS生成迷宫（全墙起步，挖通路）
void MazeGenerator::generateByDfs(Maze& maze, std::mt19937& rng, const GenerationCallback& callback) {
    maze.grid[maze.start.row][maze.start.col] = CellType::Path;
    notify(maze, callback, "DFS：从起点开始挖掘通路");
    carveFrom(maze, maze.start, rng, callback);
}

void MazeGenerator::carveFrom(Maze& maze, Position current, std::mt19937& rng, const GenerationCallback& callback) {
    std::vector<Position> directions = {{-2, 0}, {2, 0}, {0, -2}, {0, 2}};
    std::shuffle(directions.begin(), directions.end(), rng);

    for (const Position& direction : directions) {
        Position next{current.row + direction.row, current.col + direction.col};
        if (!inBounds(maze, next) || maze.grid[next.row][next.col] != CellType::Wall) {
            continue;
        }

        Position between{current.row + direction.row / 2, current.col + direction.col / 2};
        maze.grid[between.row][between.col] = CellType::Path;
        notify(maze, callback, "DFS：打通两个格子之间的墙");
        maze.grid[next.row][next.col] = CellType::Path;
        notify(maze, callback, "DFS：进入新的未访问格子");
        carveFrom(maze, next, rng, callback);
    }
}

// 递归分治生成迷宫（全通路起步，不断砌墙分割区域）
void MazeGenerator::generateByDivision(Maze& maze, std::mt19937& rng, const GenerationCallback& callback) {
    for (int row = 1; row < maze.size - 1; ++row) {
        for (int col = 1; col < maze.size - 1; ++col) {
            maze.grid[row][col] = CellType::Path;
        }
    }
    notify(maze, callback, "分治：初始化为全通路区域");

    divideArea(maze, 1, maze.size - 2, 1, maze.size - 2, rng, callback);
}

void MazeGenerator::divideArea(Maze& maze, int top, int bottom, int left, int right, std::mt19937& rng, const GenerationCallback& callback) {
    int height = bottom - top + 1;
    int width = right - left + 1;
    if (height < 3 || width < 3) {
        return;
    }

    bool divideHorizontally = height > width;
    if (height == width) {
        divideHorizontally = std::uniform_int_distribution<int>(0, 1)(rng) == 0;
    }

    if (divideHorizontally) {   // 水平分割
        std::vector<int> wallRows;
        for (int row = top + 1; row <= bottom - 1; row += 2) {
            wallRows.push_back(row);
        }
        if (wallRows.empty()) {
            return;
        }

        int wallRow = wallRows[std::uniform_int_distribution<int>(0, static_cast<int>(wallRows.size()) - 1)(rng)];
        int passageCol = left + 2 * std::uniform_int_distribution<int>(0, (right - left) / 2)(rng);
        for (int col = left; col <= right; ++col) {
            maze.grid[wallRow][col] = CellType::Wall;
            notify(maze, callback, "分治：绘制水平分割墙");
        }
        maze.grid[wallRow][passageCol] = CellType::Path;
        notify(maze, callback, "分治：在分割墙上保留通道");

        divideArea(maze, top, wallRow - 1, left, right, rng, callback);
        divideArea(maze, wallRow + 1, bottom, left, right, rng, callback);
    } else {    // 垂直分割
        std::vector<int> wallCols;
        for (int col = left + 1; col <= right - 1; col += 2) {
            wallCols.push_back(col);
        }
        if (wallCols.empty()) {
            return;
        }

        int wallCol = wallCols[std::uniform_int_distribution<int>(0, static_cast<int>(wallCols.size()) - 1)(rng)];
        int passageRow = top + 2 * std::uniform_int_distribution<int>(0, (bottom - top) / 2)(rng);
        for (int row = top; row <= bottom; ++row) {
            maze.grid[row][wallCol] = CellType::Wall;
            notify(maze, callback, "分治：绘制垂直分割墙");
        }
        maze.grid[passageRow][wallCol] = CellType::Path;
        notify(maze, callback, "分治：在分割墙上保留通道");

        divideArea(maze, top, bottom, left, wallCol - 1, rng, callback);
        divideArea(maze, top, bottom, wallCol + 1, right, rng, callback);
    }
}

// BFS生成迷宫（按层扩展通路）
void MazeGenerator::generateByBfs(Maze& maze, std::mt19937& rng, const GenerationCallback& callback) {
    std::vector<std::vector<bool>> visited(maze.size, std::vector<bool>(maze.size, false));
    std::queue<Position> queue;

    maze.grid[maze.start.row][maze.start.col] = CellType::Path;
    visited[maze.start.row][maze.start.col] = true;
    queue.push(maze.start);
    notify(maze, callback, "BFS：从起点开始按层扩展");

    const std::vector<Position> baseDirections = {{-2, 0}, {2, 0}, {0, -2}, {0, 2}};
    while (!queue.empty()) {
        Position current = queue.front();
        queue.pop();

        std::vector<Position> directions = baseDirections;
        std::shuffle(directions.begin(), directions.end(), rng);

        std::vector<Position> availableDirections;
        for (const Position& direction : directions) {
            Position next{current.row + direction.row, current.col + direction.col};
            if (inBounds(maze, next) && !visited[next.row][next.col]) {
                availableDirections.push_back(direction);
            }
        }

        if (availableDirections.empty()) {
            continue;
        }

        int expandLimit = std::uniform_int_distribution<int>(1, std::min(3, static_cast<int>(availableDirections.size())))(rng);
        for (int i = 0; i < expandLimit; ++i) {
            const Position& direction = availableDirections[i];
            Position next{current.row + direction.row, current.col + direction.col};
            Position between{current.row + direction.row / 2, current.col + direction.col / 2};
            maze.grid[between.row][between.col] = CellType::Path;
            notify(maze, callback, "BFS：随机选择部分邻居扩展");
            maze.grid[next.row][next.col] = CellType::Path;
            visited[next.row][next.col] = true;
            queue.push(next);
            notify(maze, callback, "BFS：新格子入队，等待继续扩展");
        }

        if (expandLimit < static_cast<int>(availableDirections.size())) {
            queue.push(current);
        }
    }
}

// 贪心生成迷宫（优先扩展更接近终点的候选通路）
void MazeGenerator::generateByGreedy(Maze& maze, std::mt19937& rng, const GenerationCallback& callback) {
    struct Candidate {
        Position from;
        Position to;
    };

    auto distanceToEnd = [&](Position position) {
        int rowDistance = maze.end.row - position.row;
        int colDistance = maze.end.col - position.col;
        return rowDistance * rowDistance + colDistance * colDistance;
    };

    const std::vector<Position> directions = {{-2, 0}, {2, 0}, {0, -2}, {0, 2}};
    std::vector<std::vector<bool>> visited(maze.size, std::vector<bool>(maze.size, false));
    std::vector<Candidate> candidates;

    maze.grid[maze.start.row][maze.start.col] = CellType::Path;
    visited[maze.start.row][maze.start.col] = true;
    notify(maze, callback, "贪心：从起点加入候选通路");

    auto addCandidates = [&](Position from) {
        for (const Position& direction : directions) {
            Position next{from.row + direction.row, from.col + direction.col};
            if (inBounds(maze, next) && !visited[next.row][next.col]) {
                candidates.push_back({from, next});
            }
        }
    };

    addCandidates(maze.start);
    while (!candidates.empty()) {
        auto best = candidates.begin();
        for (auto current = candidates.begin() + 1; current != candidates.end(); ++current) {
            int currentScore = distanceToEnd(current->to) + std::uniform_int_distribution<int>(0, 6)(rng);
            int bestScore = distanceToEnd(best->to) + std::uniform_int_distribution<int>(0, 6)(rng);
            if (currentScore < bestScore) {
                best = current;
            }
        }

        Candidate candidate = *best;
        candidates.erase(best);
        if (visited[candidate.to.row][candidate.to.col]) {
            continue;
        }

        Position between{(candidate.from.row + candidate.to.row) / 2, (candidate.from.col + candidate.to.col) / 2};
        maze.grid[between.row][between.col] = CellType::Path;
        notify(maze, callback, "贪心：打通当前最优候选墙");
        maze.grid[candidate.to.row][candidate.to.col] = CellType::Path;
        visited[candidate.to.row][candidate.to.col] = true;
        notify(maze, callback, "贪心：扩展到更接近终点的格子");
        addCandidates(candidate.to);
    }
}

// 贪心算法（最小生成树 Prim）生成迷宫
void MazeGenerator::generateByMst(Maze& maze, std::mt19937& rng, const GenerationCallback& callback) {
    // 候选边：每条边记录 (权重, 墙位置, 目标格子位置)
    struct Edge {
        int weight;
        Position wall;
        Position target;
    };
    struct EdgeCompare {
        bool operator()(const Edge& a, const Edge& b) const { return a.weight > b.weight; }
    };

    std::priority_queue<Edge, std::vector<Edge>, EdgeCompare> frontier;  // 最小堆
    std::vector<std::vector<bool>> inTree(maze.size, std::vector<bool>(maze.size, false));// 标记已加入树的格子

    // 从起点开始
    maze.grid[maze.start.row][maze.start.col] = CellType::Path;
    inTree[maze.start.row][maze.start.col] = true;
    notify(maze, callback, "MST：从起点开始构造生成树");

    // 把起点的四条候选边加入堆（跳 2 格）
    auto pushEdges = [&](Position cell) {
        const std::vector<Position> directions = {{-2, 0}, {2, 0}, {0, -2}, {0, 2}};
        for (const Position& d : directions) {
            Position next{cell.row + d.row, cell.col + d.col};
            if (!inBounds(maze, next) || inTree[next.row][next.col]) {
                continue;
            }
            Position wall{cell.row + d.row / 2, cell.col + d.col / 2};
            int weight = static_cast<int>(rng() % 1000);  // 随机权重
            frontier.push({weight, wall, next});
        }
    };

    pushEdges(maze.start);

    while (!frontier.empty()) {
        Edge edge = frontier.top();
        frontier.pop();

        if (inTree[edge.target.row][edge.target.col]) {
            continue;  // 目标已在树中，跳过避免成环
        }

        // 挖通墙、加入新格子
        maze.grid[edge.wall.row][edge.wall.col] = CellType::Path;
        maze.grid[edge.target.row][edge.target.col] = CellType::Path;
        inTree[edge.target.row][edge.target.col] = true;
        notify(maze, callback, "MST：贪心选最小权边，挖通墙");

        pushEdges(edge.target);
    }
}

// 按支路奖励区放置金币、陷阱和Boss
void MazeGenerator::placeResources(Maze& maze, std::mt19937& rng, const GenerationCallback& callback) {
    maze.coins.clear();
    maze.traps.clear();
    maze.bosses.clear();

    const std::vector<Position> directions = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    std::vector<std::vector<int>> distance(maze.size, std::vector<int>(maze.size, -1));
    std::vector<std::vector<Position>> parent(maze.size, std::vector<Position>(maze.size, {-1, -1}));
    std::queue<Position> queue;

    distance[maze.start.row][maze.start.col] = 0;
    queue.push(maze.start);
    // 遍历所有可行走格子，记录起点最短距离与父节点
    while (!queue.empty()) {
        Position current = queue.front();
        queue.pop();

        for (const Position& direction : directions) {
            Position next{current.row + direction.row, current.col + direction.col};
            if (next.row < 0 || next.row >= maze.size || next.col < 0 || next.col >= maze.size) {
                continue;
            }
            if (distance[next.row][next.col] != -1 || !isWalkable(maze.grid[next.row][next.col])) {
                continue;
            }
            distance[next.row][next.col] = distance[current.row][current.col] + 1;
            parent[next.row][next.col] = current;
            queue.push(next);
        }
    }

    // 回溯生成起点 - 终点最短主路，标记 onShortestPath
    std::vector<std::vector<bool>> onShortestPath(maze.size, std::vector<bool>(maze.size, false));
    std::vector<Position> shortestPath;
    if (distance[maze.end.row][maze.end.col] != -1) {
        Position current = maze.end;
        while (!(current == maze.start)) {
            shortestPath.push_back(current);
            onShortestPath[current.row][current.col] = true;
            current = parent[current.row][current.col];
        }
        shortestPath.push_back(maze.start);
        onShortestPath[maze.start.row][maze.start.col] = true;
        std::reverse(shortestPath.begin(), shortestPath.end());
    }

    // 计算每个格子到主路的最短距离，标记 branchDepth
    std::vector<std::vector<int>> branchDepth(maze.size, std::vector<int>(maze.size, -1));
    for (Position position : shortestPath) {
        branchDepth[position.row][position.col] = 0;
        queue.push(position);
    }
    while (!queue.empty()) {
        Position current = queue.front();
        queue.pop();

        for (const Position& direction : directions) {
            Position next{current.row + direction.row, current.col + direction.col};
            if (next.row < 0 || next.row >= maze.size || next.col < 0 || next.col >= maze.size) {
                continue;
            }
            if (branchDepth[next.row][next.col] != -1 || !isWalkable(maze.grid[next.row][next.col])) {
                continue;
            }
            branchDepth[next.row][next.col] = branchDepth[current.row][current.col] + 1;
            queue.push(next);
        }
    }

    // 计算每个格子的度数（可行走邻居数量）
    auto degreeOf = [&](Position position) {
        int degree = 0;
        for (const Position& direction : directions) {
            Position next{position.row + direction.row, position.col + direction.col};
            if (next.row >= 0 && next.row < maze.size && next.col >= 0 && next.col < maze.size && isWalkable(maze.grid[next.row][next.col])) {
                ++degree;
            }
        }
        return degree;
    };

    // 收集所有支路奖励区，计算每个支路的评分
    struct BranchZone {
        std::vector<Position> path;
        double score = 0.0;
    };

    // 收集所有支路奖励区，计算每个支路的评分
    std::vector<BranchZone> zones;
    for (int row = 1; row < maze.size - 1; ++row) {
        for (int col = 1; col < maze.size - 1; ++col) {
            Position target{row, col};
            if (maze.grid[row][col] != CellType::Path || onShortestPath[row][col] || branchDepth[row][col] < 2) {
                continue;
            }
            if (degreeOf(target) > 1 && branchDepth[row][col] < 4) {
                continue;
            }

            std::vector<Position> path;
            Position current = target;
            // 沿着parent往回走，直到碰到最短主路为止
            while (current.row != -1 && !onShortestPath[current.row][current.col]) {
                path.push_back(current);
                current = parent[current.row][current.col];
            }
            if (path.size() < 2) {
                continue;
            }
            std::reverse(path.begin(), path.end());

            // 分支评分
            double deadEndBonus = degreeOf(target) <= 1 ? 1.0 : 0.0;
            // 得分 = 0.5 * 距离主路的距离 + 0.3 * 分支深度 + 0.2 * 死胡同加成 * 迷宫大小
            double score = 0.5 * distance[row][col] + 0.3 * branchDepth[row][col] + 0.2 * deadEndBonus * maze.size;

            auto sameEntrance = [&](const BranchZone& zone) {
                return zone.path.front() == path.front();
            };
            auto existing = std::find_if(zones.begin(), zones.end(), sameEntrance);
            if (existing == zones.end()) {
                zones.push_back({path, score});
            } else if (score > existing->score) {
                *existing = {path, score};
            }
        }
    }

    std::shuffle(zones.begin(), zones.end(), rng);

    // 按score降序
    std::sort(zones.begin(), zones.end(), [](const BranchZone& left, const BranchZone& right) {
        return left.score > right.score;
    });

    // 最高分分支开始遍历放置资源：死胡同、远端深层岔路优先填充 BOSS、奖励
    auto placeAt = [&](Position position, CellType cellType, const std::string& message) {
        maze.grid[position.row][position.col] = cellType;
        if (cellType == CellType::Coin) {
            maze.coins.push_back(position);
        } else if (cellType == CellType::Trap) {
            maze.traps.push_back(position);
        } else if (cellType == CellType::Boss) {
            maze.bosses.push_back(position);
        }
        notify(maze, callback, message);
    };

    auto isEmptyPath = [&](Position position) {
        return maze.grid[position.row][position.col] == CellType::Path && !(position == maze.start) && !(position == maze.end);
    };

    int bossCount = 1;
    int coinCount = std::max(6, maze.size / 2);
    int mainCoinCount = coinCount * 4 / 10;
    int bossCoinCount = coinCount * 4 / 10;
    int riskCoinCount = coinCount - mainCoinCount - bossCoinCount;
    int trapCount = std::max(3, maze.size / 3);

    // // 放置 BOSS（放在分支入口）打怪→拿奖励
    // for (const BranchZone& zone : zones) {
    //     if (static_cast<int>(maze.bosses.size()) >= bossCount) {
    //         break;
    //     }
    //     if (zone.path.size() < 2) {
    //         continue;
    //     }

    //     Position bossPosition = zone.path.front();
    //     if (!isEmptyPath(bossPosition) || distance[bossPosition.row][bossPosition.col] <= maze.size / 3) {
    //         continue;
    //     }
    //     placeAt(bossPosition, CellType::Boss, "资源：在奖励支路入口布置 BOSS");
    // }

    // 放置 BOSS：从主路中点开始向终点方向，以 50% 概率选择首个可用点
    Position fallbackBossPosition{-1, -1};
    int bossStartIndex = std::max(1, static_cast<int>(shortestPath.size()) / 2);
    for (int index = bossStartIndex; index + 1 < static_cast<int>(shortestPath.size()); ++index) {
        if (static_cast<int>(maze.bosses.size()) >= bossCount) {
            break;
        }

        Position bossPosition = shortestPath[index];
        if (!isEmptyPath(bossPosition)) {
            continue;
        }
        if (fallbackBossPosition.row == -1) {
            fallbackBossPosition = bossPosition;
        }
        if (std::uniform_int_distribution<int>(0, 1)(rng) == 1) {
            placeAt(bossPosition, CellType::Boss, "资源：在主路后半段布置 BOSS");
            break;
        }
    }
    if (maze.bosses.empty() && fallbackBossPosition.row != -1) {
        placeAt(fallbackBossPosition, CellType::Boss, "资源：在主路后半段补充 BOSS");
    }

    // 放置主路补给金币
    std::vector<int> supplyIndexes;
    for (Position boss : maze.bosses) {
        int bossDistance = distance[boss.row][boss.col];
        if (bossDistance > 3) {
            supplyIndexes.push_back(std::max(2, bossDistance - 2));
        }
    }

    // 没有 BOSS 时均匀生成主路点位
    if (supplyIndexes.empty()) {
        for (int i = 1; i <= mainCoinCount; ++i) {
            supplyIndexes.push_back(static_cast<int>(shortestPath.size()) * i / (mainCoinCount + 1));
        }
    }
    std::sort(supplyIndexes.begin(), supplyIndexes.end());

    for (int targetIndex : supplyIndexes) {
        if (static_cast<int>(maze.coins.size()) >= mainCoinCount) {
            break;
        }
        // 搜索区间：targetIndex前后各2格，限制边界
        int left = std::max(1, targetIndex - 2);
        int right = std::min(static_cast<int>(shortestPath.size()) - 2, targetIndex + 2);
        for (int index = left; index <= right; ++index) {
            Position position = shortestPath[index];
            if (isEmptyPath(position)) {
                placeAt(position, CellType::Coin, "资源：在 Boss 前放置主路补给金币 G");
                break;
            }
        }
    }

    // 如果主路补给金币数量不足，则在主路上均匀补充
    for (int i = 1; static_cast<int>(maze.coins.size()) < mainCoinCount && i <= mainCoinCount * 2; ++i) {
        int index = static_cast<int>(shortestPath.size()) * i / (mainCoinCount * 2 + 1);
        if (index > 1 && index + 1 < static_cast<int>(shortestPath.size()) && isEmptyPath(shortestPath[index])) {
            placeAt(shortestPath[index], CellType::Coin, "资源：均匀补充主路补给金币 G");
        }
    }

    // // BOSS 分支后方奖励金币
    // int rewardCoinTarget = static_cast<int>(maze.coins.size()) + bossCoinCount;
    // // // 遍历所有分支 Zone
    // for (const BranchZone& zone : zones) {
    //     if (static_cast<int>(maze.coins.size()) >= rewardCoinTarget) {
    //         break;
    //     }
    //     // 是否被BOSS把守
    //     bool gatedByBoss = false;
    //     for (Position position : zone.path) {
    //         if (maze.grid[position.row][position.col] == CellType::Boss) {
    //             gatedByBoss = true;
    //             break;
    //         }
    //     }
    //     if (!gatedByBoss) {
    //         continue;
    //     }

    //     // 奖励金币数量随机 0~3 个
    //     int rewardLimit = std::uniform_int_distribution<int>(0, 3)(rng);
    //     int placedRewards = 0;
    //     for (int index = static_cast<int>(zone.path.size()) - 1; index >= 1 && static_cast<int>(maze.coins.size()) < rewardCoinTarget && placedRewards < rewardLimit; --index) {
    //         Position rewardPosition = zone.path[index];
    //         if (isEmptyPath(rewardPosition) && std::uniform_int_distribution<int>(0, 4)(rng) == 1) {
    //             placeAt(rewardPosition, CellType::Coin, "资源：在 BOSS 后方放置奖励金币 G");
    //             ++placedRewards;
    //         }
    //     }
    // }

    // 主路 BOSS 后方奖励金币
    int rewardCoinTarget = static_cast<int>(maze.coins.size()) + bossCoinCount;
    for (Position boss : maze.bosses) {
        int bossIndex = -1;
        for (int index = 0; index < static_cast<int>(shortestPath.size()); ++index) {
            if (shortestPath[index] == boss) {
                bossIndex = index;
                break;
            }
        }
        if (bossIndex == -1) {
            continue;
        }

        for (int index = bossIndex + 1; index + 1 < static_cast<int>(shortestPath.size()) && static_cast<int>(maze.coins.size()) < rewardCoinTarget; ++index) {
            Position rewardPosition = shortestPath[index];
            if (isEmptyPath(rewardPosition) && std::uniform_int_distribution<int>(0, 4)(rng) == 1) {
                placeAt(rewardPosition, CellType::Coin, "资源：在 BOSS 后方主路放置奖励金币 G");
            }
        }
    }
    // 随机遍历后仍不足时，按顺序在 BOSS 后主路补足
    for (Position boss : maze.bosses) {
        int bossIndex = -1;
        for (int index = 0; index < static_cast<int>(shortestPath.size()); ++index) {
            if (shortestPath[index] == boss) {
                bossIndex = index;
                break;
            }
        }
        if (bossIndex == -1) {
            continue;
        }

        for (int index = bossIndex + 1; index + 1 < static_cast<int>(shortestPath.size()) && static_cast<int>(maze.coins.size()) < rewardCoinTarget; ++index) {
            Position rewardPosition = shortestPath[index];
            if (isEmptyPath(rewardPosition)) {
                placeAt(rewardPosition, CellType::Coin, "资源：补足 BOSS 后方主路奖励金币 G");
            }
        }
    }

    // 陷阱 + 风险金币成对生成
    int riskCoinTarget = static_cast<int>(maze.coins.size()) + riskCoinCount;
    for (const BranchZone& zone : zones) {
        if (static_cast<int>(maze.coins.size()) >= riskCoinTarget || static_cast<int>(maze.traps.size()) >= trapCount) {
            break;
        }
        if (zone.path.size() < 6) {
            continue;
        }
        for (std::size_t index = 0; index + 4 < zone.path.size(); ++index) {
            Position trapPosition = zone.path[index];
            std::vector<Position> coinCandidates;
            std::size_t farthestOffset = std::min<std::size_t>(6, zone.path.size() - index - 1);
            for (std::size_t offset = 4; offset <= farthestOffset; ++offset) {
                Position candidate = zone.path[index + offset];
                if (isEmptyPath(candidate)) {
                    coinCandidates.push_back(candidate);
                }
            }

            if (isEmptyPath(trapPosition) && !coinCandidates.empty()) {
                Position coinPosition = coinCandidates[std::uniform_int_distribution<std::size_t>(0, coinCandidates.size() - 1)(rng)];
                placeAt(trapPosition, CellType::Trap, "资源：在风险金币前放置陷阱 T");
                if (std::uniform_int_distribution<int>(0, 1)(rng) == 1 && static_cast<int>(maze.coins.size()) < riskCoinTarget) {
                    placeAt(coinPosition, CellType::Coin, "资源：在陷阱后 4-6 格放置风险金币 G");
                }
                break;
            }
        }
    }

    // 补充零散陷阱
    for (const BranchZone& zone : zones) {
        if (static_cast<int>(maze.traps.size()) >= trapCount) {
            break;
        }
        for (Position position : zone.path) {
            if (isEmptyPath(position) && branchDepth[position.row][position.col] > 1) {
                placeAt(position, CellType::Trap, "资源：补充支路风险陷阱 T");
                break;
            }
        }
    }

    // 如果资源数量仍然不足，则在所有可行走格子中随机补充
    std::vector<Position> fallbackCandidates;
    for (int row = 1; row < maze.size - 1; ++row) {
        for (int col = 1; col < maze.size - 1; ++col) {
            Position position{row, col};
            if (isEmptyPath(position)) {
                fallbackCandidates.push_back(position);
            }
        }
    }

    // 按距离+支路深度降序排序，优先在更深处放置资源
    std::sort(fallbackCandidates.begin(), fallbackCandidates.end(), [&](Position left, Position right) {
        return distance[left.row][left.col] + branchDepth[left.row][left.col] > distance[right.row][right.col] + branchDepth[right.row][right.col];
    });

    auto placeFallback = [&](CellType cellType, const std::string& message, int targetCount) {
        for (Position position : fallbackCandidates) {
            int currentCount = cellType == CellType::Coin ? static_cast<int>(maze.coins.size()) : cellType == CellType::Trap ? static_cast<int>(maze.traps.size()) : static_cast<int>(maze.bosses.size());
            if (currentCount >= targetCount) {
                break;
            }
            if (isEmptyPath(position) && std::uniform_int_distribution<int>(0, 4)(rng) == 1) {
                placeAt(position, cellType, message);
            }
        }
    };

    placeFallback(CellType::Boss, "资源：补充布置深处 BOSS", bossCount);
    placeFallback(CellType::Coin, "资源：补充布置金币 G", coinCount);
    placeFallback(CellType::Trap, "资源：补充布置陷阱 T", trapCount);
}

bool MazeGenerator::inBounds(const Maze& maze, Position position) const {
    return position.row > 0 && position.row < maze.size - 1 && position.col > 0 && position.col < maze.size - 1;
}

void MazeGenerator::notify(const Maze& maze, const GenerationCallback& callback, const std::string& message) const {
    if (callback) {
        callback(maze, message);
    }
}
