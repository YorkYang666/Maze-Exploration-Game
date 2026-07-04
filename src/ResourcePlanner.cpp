#include "ResourcePlanner.h"

#include <algorithm>
#include <functional>
#include <queue>

int ResourcePlanner::resourceValue(CellType cell) const {
    if (cell == CellType::Coin) {
        return 50;
    }
    if (cell == CellType::Trap) {
        return -30;
    }
    return 0;
}

ResourcePlanner::SubtreePlan ResourcePlanner::solveSubtree(
    const Maze& maze,
    Position current,
    const std::vector<std::vector<std::vector<Position>>>& children,
    const std::vector<std::vector<bool>>& onMainPath,
    std::vector<ResourceDpStep>& dpSteps
) const {
    SubtreePlan result;
    result.value = resourceValue(maze.grid[current.row][current.col]);
    if (maze.grid[current.row][current.col] == CellType::Coin) {
        result.coins = 1;
    } else if (maze.grid[current.row][current.col] == CellType::Trap) {
        result.traps = 1;
    }
    result.path.push_back(current);

    // 遍历当前点所有子节点
    for (Position child : children[current.row][current.col]) {
        if (onMainPath[child.row][child.col]) {
            continue;
        }
        SubtreePlan childPlan = solveSubtree(maze, child, children, onMainPath, dpSteps);
        // 如果子节点的资源分值为负数，则不考虑该分支
        if (childPlan.value <= 0) {
            continue;
        }
        result.value += childPlan.value;
        result.coins += childPlan.coins;
        result.traps += childPlan.traps;
        result.path.insert(result.path.end(), childPlan.path.begin(), childPlan.path.end());
        result.path.push_back(current);
    }

    dpSteps.push_back({current, resourceValue(maze.grid[current.row][current.col]), result.value});
    return result;
}

ResourcePlanResult ResourcePlanner::plan(const Maze& maze) const {
    return planWithBossAccess(maze, true);
}

ResourcePlanResult ResourcePlanner::planBeforeBoss(const Maze& maze) const {
    return planWithBossAccess(maze, false);
}

ResourcePlanResult ResourcePlanner::planWithBossAccess(const Maze& maze, bool allowBossCell) const {
    ResourcePlanResult result;
    if (maze.size == 0 || maze.grid.empty()) {
        return result;
    }

    const std::vector<Position> directions = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    std::vector<std::vector<bool>> visited(maze.size, std::vector<bool>(maze.size, false));
    std::vector<std::vector<Position>> parent(maze.size, std::vector<Position>(maze.size, {-1, -1}));
    std::vector<std::vector<std::vector<Position>>> children(
        maze.size,
        std::vector<std::vector<Position>>(maze.size)
    );
    std::queue<Position> queue;
    Position preBossTarget{-1, -1};

    visited[maze.start.row][maze.start.col] = true;
    queue.push(maze.start);
    while (!queue.empty()) {
        Position current = queue.front();
        queue.pop();

        for (Position direction : directions) {
            Position next{current.row + direction.row, current.col + direction.col};
            if (next.row < 0 || next.row >= maze.size || next.col < 0 || next.col >= maze.size) {
                continue;
            }
            if (visited[next.row][next.col] || !isWalkable(maze.grid[next.row][next.col])) {
                continue;
            }
            if (!allowBossCell && maze.grid[next.row][next.col] == CellType::Boss) {
                if (preBossTarget.row == -1) {
                    preBossTarget = current;
                }
                continue;
            }
            visited[next.row][next.col] = true;
            parent[next.row][next.col] = current;
            children[current.row][current.col].push_back(next);
            queue.push(next);
        }
    }

    Position target = maze.end;
    if (!allowBossCell && preBossTarget.row != -1) {
        target = preBossTarget;
    } else if (!visited[maze.end.row][maze.end.col]) {
        return result;
    }

    std::vector<Position> mainPath;
    std::vector<std::vector<bool>> onMainPath(maze.size, std::vector<bool>(maze.size, false));
    Position current = target;
    while (!(current == maze.start)) {
        mainPath.push_back(current);
        onMainPath[current.row][current.col] = true;
        current = parent[current.row][current.col];
    }
    mainPath.push_back(maze.start);
    onMainPath[maze.start.row][maze.start.col] = true;
    std::reverse(mainPath.begin(), mainPath.end());

    result.fullPath.push_back(maze.start);
    for (std::size_t index = 0; index < mainPath.size(); ++index) {
        Position pathPosition = mainPath[index];
        if (index > 0) {
            result.fullPath.push_back(pathPosition);
        }

        result.maxResource += resourceValue(maze.grid[pathPosition.row][pathPosition.col]);
        if (maze.grid[pathPosition.row][pathPosition.col] == CellType::Coin) {
            ++result.coinsCollected;
        } else if (maze.grid[pathPosition.row][pathPosition.col] == CellType::Trap) {
            ++result.trapsTriggered;
        }

        // 遍历当前主线节点所有子支路
        for (Position child : children[pathPosition.row][pathPosition.col]) {
            if (onMainPath[child.row][child.col]) {
                continue;
            }
            SubtreePlan branchPlan = solveSubtree(maze, child, children, onMainPath, result.dpSteps);
            if (branchPlan.value <= 0) {
                continue;
            }
            result.maxResource += branchPlan.value;
            result.coinsCollected += branchPlan.coins;
            result.trapsTriggered += branchPlan.traps;
            result.fullPath.insert(result.fullPath.end(), branchPlan.path.begin(), branchPlan.path.end());
            result.fullPath.push_back(pathPosition);
        }
    }

    for (Position position : result.fullPath) {
        if (!(position == maze.start) && !(position == maze.end)) {
            result.resourcePath.push_back(position);
        }
    }

    return result;
}

// 任意起点最优资源收集路径规划
AnyStartPlanResult ResourcePlanner::planAnyStart(const Maze& maze) const {
    AnyStartPlanResult result;
    if (maze.size == 0 || maze.grid.empty()) {
        return result;
    }

    // 获取已有的最优资源规划，提取目标金币集合
    ResourcePlanResult basePlan = plan(maze);
    if (basePlan.coinsCollected == 0) {
        return result;
    }

    int size = maze.size;
    std::vector<std::vector<bool>> isTarget(size, std::vector<bool>(size, false));
    std::vector<Position> targetCoins;

    for (const Position& pos : basePlan.fullPath) {
        if (maze.grid[pos.row][pos.col] == CellType::Coin && !isTarget[pos.row][pos.col]) {
            isTarget[pos.row][pos.col] = true;
            targetCoins.push_back(pos);
        }
    }

    if (targetCoins.empty()) {
        return result;
    }

    // 直接使用基础规划的资源统计
    result.maxResource = basePlan.maxResource;
    result.coinsCollected = basePlan.coinsCollected;
    result.trapsTriggered = basePlan.trapsTriggered;

    // 只有一个金币的特殊情况
    if (targetCoins.size() == 1) {
        result.startPoint = targetCoins[0];
        result.endPoint = targetCoins[0];
        result.walkPath.push_back(targetCoins[0]);
        result.collectedCoins.push_back(targetCoins[0]);
        result.optimalSteps = 1;    // 只有一个金币，步数为 1
        result.subtreeEdges = 0;
        result.diameter = 0;
        return result;
    }

    // 构建 BFS 树（以 S 为根）
    const std::vector<Position> directions = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    std::vector<std::vector<bool>> visited(size, std::vector<bool>(size, false));
    std::vector<std::vector<Position>> parent(size, std::vector<Position>(size, {-1, -1}));
    std::vector<std::vector<std::vector<Position>>> children(size,
        std::vector<std::vector<Position>>(size));
    std::vector<Position> bfsOrder;
    std::queue<Position> queue;

    visited[maze.start.row][maze.start.col] = true;
    queue.push(maze.start);

    while (!queue.empty()) {
        Position curr = queue.front();
        queue.pop();
        bfsOrder.push_back(curr);

        for (Position dir : directions) {
            Position next{curr.row + dir.row, curr.col + dir.col};
            if (next.row < 0 || next.row >= size || next.col < 0 || next.col >= size) continue;
            if (visited[next.row][next.col] || !isWalkable(maze.grid[next.row][next.col])) continue;
            visited[next.row][next.col] = true;
            parent[next.row][next.col] = curr;
            children[curr.row][curr.col].push_back(next);
            queue.push(next);
        }
    }

    // 计算最小连接子树 T
    // 自底向上传播：标记所有目标节点及其祖先
    std::vector<std::vector<bool>> inSubtree(size, std::vector<bool>(size, false));
    for (auto it = bfsOrder.rbegin(); it != bfsOrder.rend(); ++it) {
        Position node = *it;
        // 当前是目标金币，则属于子树
        if (isTarget[node.row][node.col]) {
            inSubtree[node.row][node.col] = true;
        }
        // 如果任何子节点在子树中，则当前节点也在子树中（祖先传播）
        for (Position child : children[node.row][node.col]) {
            if (inSubtree[child.row][child.col]) {
                inSubtree[node.row][node.col] = true;
                break;
            }
        }
    }

    // 剪枝：反复删除非目标的叶子节点
    bool changed = true;
    while (changed) {
        changed = false;
        // 从叶子到根处理
        for (auto it = bfsOrder.rbegin(); it != bfsOrder.rend(); ++it) {
            Position node = *it;
            if (!inSubtree[node.row][node.col]) continue;
            if (isTarget[node.row][node.col]) continue;  // 保留目标节点

            // 统计在子树中的邻居数
            int markedNeighbors = 0;
            Position par = parent[node.row][node.col];
            if (par.row >= 0 && inSubtree[par.row][par.col]) {
                ++markedNeighbors;
            }
            for (Position child : children[node.row][node.col]) {
                if (inSubtree[child.row][child.col]) {
                    ++markedNeighbors;
                }
            }

            if (markedNeighbors <= 1) {
                inSubtree[node.row][node.col] = false;
                changed = true;
            }
        }
    }

    // 使用迷宫实际邻接关系计算子树边数 |E_T|，并构建子树邻接表用于直径和路径生成
    int subtreeEdges = 0;
    std::vector<std::vector<std::vector<Position>>> subtreeNeighbors(size,
        std::vector<std::vector<Position>>(size));

    for (int r = 0; r < size; ++r) {
        for (int c = 0; c < size; ++c) {
            if (!inSubtree[r][c]) continue;
            for (Position dir : directions) {
                int nr = r + dir.row;
                int nc = c + dir.col;
                if (nr < 0 || nr >= size || nc < 0 || nc >= size) continue;
                if (!inSubtree[nr][nc]) continue;
                subtreeNeighbors[r][c].push_back({nr, nc});
                // 每条边只计数一次
                if ((r * size + c) < (nr * size + nc)) {
                    ++subtreeEdges;
                }
            }
        }
    }
    result.subtreeEdges = subtreeEdges;

    // 求子树直径（使用邻接表 BFS）
    auto bfsDiameter = [&](Position start) -> std::pair<Position, int> {
        std::vector<std::vector<bool>> visited(size, std::vector<bool>(size, false));
        std::vector<std::vector<int>> dist(size, std::vector<int>(size, 0));
        std::queue<Position> q;
        visited[start.row][start.col] = true;
        q.push(start);
        Position farthest = start;
        int maxDist = 0;
        while (!q.empty()) {
            Position curr = q.front();
            q.pop();
            if (dist[curr.row][curr.col] > maxDist) {
                maxDist = dist[curr.row][curr.col];
                farthest = curr;
            }
            for (Position nb : subtreeNeighbors[curr.row][curr.col]) {
                if (!visited[nb.row][nb.col]) {
                    visited[nb.row][nb.col] = true;
                    dist[nb.row][nb.col] = dist[curr.row][curr.col] + 1;
                    q.push(nb);
                }
            }
        }
        return {farthest, maxDist};
    };

    Position anyTarget = targetCoins[0];
    auto [farthestA, distA] = bfsDiameter(anyTarget);
    auto [farthestB, diameter] = bfsDiameter(farthestA);

    result.diameter = diameter;
    result.startPoint = farthestA;
    result.endPoint = farthestB;

    // 计算最短步数
    result.optimalSteps = 2 * subtreeEdges - diameter + 1;  // 起点和终点都在子树中
    if (result.optimalSteps < 0) result.optimalSteps = 0;

    // 生成行走路径
    // BFS 找主干道路径
    auto bfsPath = [&](Position start, Position end, std::vector<std::vector<Position>>& pathPrev) {
        std::vector<std::vector<bool>> visited(size, std::vector<bool>(size, false));
        std::queue<Position> q;
        visited[start.row][start.col] = true;
        q.push(start);
        while (!q.empty()) {
            Position curr = q.front();
            q.pop();
            if (curr == end) break;
            for (Position nb : subtreeNeighbors[curr.row][curr.col]) {
                if (!visited[nb.row][nb.col]) {
                    visited[nb.row][nb.col] = true;
                    pathPrev[nb.row][nb.col] = curr;
                    q.push(nb);
                }
            }
        }
    };

    std::vector<std::vector<Position>> pathPrev(size,
        std::vector<Position>(size, {-1, -1}));
    bfsPath(farthestA, farthestB, pathPrev);

    // 重建主干道
    std::vector<Position> spine;
    Position curr = farthestB;
    while (!(curr == farthestA)) {
        spine.push_back(curr);
        curr = pathPrev[curr.row][curr.col];
    }
    spine.push_back(farthestA);
    std::reverse(spine.begin(), spine.end());

    // 标记主干节点
    std::vector<std::vector<bool>> onSpine(size, std::vector<bool>(size, false));
    for (Position pos : spine) {
        onSpine[pos.row][pos.col] = true;
    }

    // DFS 遍历侧枝（使用邻接表，不走主干方向）
    std::function<void(Position, Position)> collectBranch =
        [&](Position node, Position parent) {
            for (Position nb : subtreeNeighbors[node.row][node.col]) {
                if (nb == parent) continue;
                if (onSpine[nb.row][nb.col]) continue;
                result.walkPath.push_back(nb);
                collectBranch(nb, node);
                result.walkPath.push_back(node);  // 回溯
            }
        };

    // 沿主干行走
    result.walkPath.push_back(farthestA);
    // 先从起点访问侧枝
    for (Position nb : subtreeNeighbors[farthestA.row][farthestA.col]) {
        if (onSpine[nb.row][nb.col]) continue;
        result.walkPath.push_back(nb);
        collectBranch(nb, farthestA);
        result.walkPath.push_back(farthestA);
    }
    // 沿主干走到终点
    for (std::size_t i = 1; i < spine.size(); ++i) {
        result.walkPath.push_back(spine[i]);
        for (Position nb : subtreeNeighbors[spine[i].row][spine[i].col]) {
            if (onSpine[nb.row][nb.col]) continue;
            result.walkPath.push_back(nb);
            collectBranch(nb, spine[i]);
            result.walkPath.push_back(spine[i]);
        }
    }

    // 按行走顺序提取金币（每个金币只记录首次出现）
    std::vector<std::vector<bool>> coinRecorded(size, std::vector<bool>(size, false));
    for (const Position& pos : result.walkPath) {
        if (maze.grid[pos.row][pos.col] == CellType::Coin && !coinRecorded[pos.row][pos.col]) {
            coinRecorded[pos.row][pos.col] = true;
            result.collectedCoins.push_back(pos);
        }
    }

    return result;
}
