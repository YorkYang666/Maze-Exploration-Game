#include "BossStrategy.h"
#include "JsonExporter.h"
#include "MazeGenerator.h"
#include "MazeValidator.h"
#include "ResourcePlanner.h"
#include "Visualization.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
    struct BossCase {
        std::vector<int> bossHealths;
        std::vector<Skill> skills;
        bool hasMinRounds = false;
        int minRounds = 0;
    };

    std::string readFile(const std::filesystem::path& filePath) {
        std::ifstream input(filePath);
        if (!input) {
            throw std::runtime_error("无法打开 BOSS 配置文件: " + filePath.string());
        }

        std::ostringstream buffer;
        buffer << input.rdbuf();
        return buffer.str();
    }

    void skipWhitespace(const std::string& text, std::size_t& index) {
        while (index < text.size() && std::isspace(static_cast<unsigned char>(text[index]))) {
            ++index;
        }
    }

    int parseNumber(const std::string& text, std::size_t& index) {
        skipWhitespace(text, index);
        if (index >= text.size()) {
            throw std::runtime_error("JSON 数字解析失败");
        }

        int sign = 1;
        if (text[index] == '-') {
            sign = -1;
            ++index;
        }

        if (index >= text.size() || !std::isdigit(static_cast<unsigned char>(text[index]))) {
            throw std::runtime_error("JSON 数字解析失败");
        }

        int value = 0;
        while (index < text.size() && std::isdigit(static_cast<unsigned char>(text[index]))) {
            value = value * 10 + (text[index] - '0');
            ++index;
        }
        return sign * value;
    }

    std::vector<int> parseNumberArray(const std::string& text, std::size_t& index) {
        skipWhitespace(text, index);
        if (index >= text.size() || text[index] != '[') {
            throw std::runtime_error("JSON 数组解析失败");
        }
        ++index;

        std::vector<int> values;
        while (true) {
            skipWhitespace(text, index);
            if (index < text.size() && text[index] == ']') {
                ++index;
                break;
            }

            values.push_back(parseNumber(text, index));

            skipWhitespace(text, index);
            if (index < text.size() && text[index] == ',') {
                ++index;
                continue;
            }
            if (index < text.size() && text[index] == ']') {
                ++index;
                break;
            }
            throw std::runtime_error("JSON 数组分隔符解析失败");
        }
        return values;
    }

    std::vector<Skill> parseSkillArray(const std::string& text, std::size_t& index) {
        skipWhitespace(text, index);
        if (index >= text.size() || text[index] != '[') {
            throw std::runtime_error("PlayerSkills 数组解析失败");
        }
        ++index;

        std::vector<Skill> skills;
        while (true) {
            skipWhitespace(text, index);
            if (index < text.size() && text[index] == ']') {
                ++index;
                break;
            }

            std::vector<int> skillConfig = parseNumberArray(text, index);
            if (skillConfig.size() != 2) {
                throw std::runtime_error("每个技能必须包含伤害和冷却两个数字");
            }
            skills.push_back({"技能" + std::to_string(skills.size() + 1), skillConfig[0], skillConfig[1]});

            skipWhitespace(text, index);
            if (index < text.size() && text[index] == ',') {
                ++index;
                continue;
            }
            if (index < text.size() && text[index] == ']') {
                ++index;
                break;
            }
            throw std::runtime_error("PlayerSkills 数组分隔符解析失败");
        }
        return skills;
    }

    std::size_t findValueStart(const std::string& text, const std::string& key) {
        std::size_t keyPosition = text.find('"' + key + '"');
        if (keyPosition == std::string::npos) {
            throw std::runtime_error("BOSS 配置缺少字段: " + key);
        }

        std::size_t colonPosition = text.find(':', keyPosition);
        if (colonPosition == std::string::npos) {
            throw std::runtime_error("字段缺少冒号: " + key);
        }
        return colonPosition + 1;
    }

    bool findOptionalValueStart(const std::string& text, const std::string& key, std::size_t& index) {
        std::size_t keyPosition = text.find('"' + key + '"');
        if (keyPosition == std::string::npos) {
            return false;
        }

        std::size_t colonPosition = text.find(':', keyPosition);
        if (colonPosition == std::string::npos) {
            throw std::runtime_error("字段缺少冒号: " + key);
        }
        index = colonPosition + 1;
        return true;
    }

    BossCase loadBossCase(const std::filesystem::path& filePath) {
        std::string text = readFile(filePath);
        BossCase bossCase;

        std::size_t bossIndex = findValueStart(text, "B");
        bossCase.bossHealths = parseNumberArray(text, bossIndex);

        std::size_t skillIndex = findValueStart(text, "PlayerSkills");
        bossCase.skills = parseSkillArray(text, skillIndex);

        std::size_t minRoundsIndex = 0;
        if (findOptionalValueStart(text, "minRouds", minRoundsIndex)) {
            bossCase.hasMinRounds = true;
            bossCase.minRounds = parseNumber(text, minRoundsIndex);
        } else if (findOptionalValueStart(text, "minRounds", minRoundsIndex)) {
            bossCase.hasMinRounds = true;
            bossCase.minRounds = parseNumber(text, minRoundsIndex);
        }

        return bossCase;
    }

    std::vector<std::filesystem::path> listBossCaseFiles(const std::filesystem::path& caseDirectory) {
        std::vector<std::filesystem::path> files;
        if (!std::filesystem::exists(caseDirectory)) {
            return files;
        }

        for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(caseDirectory)) {
            if (entry.is_regular_file() && entry.path().extension() == ".json") {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());
        return files;
    }

    std::filesystem::path chooseBossCaseFile(const std::filesystem::path& caseDirectory) {
        std::vector<std::filesystem::path> files = listBossCaseFiles(caseDirectory);
        if (files.empty()) {
            throw std::runtime_error("未找到可导入的 BOSS 配置 JSON 文件");
        }

        std::cout << "可导入的 BOSS 配置文件：\n";
        for (std::size_t i = 0; i < files.size(); ++i) {
            std::cout << i + 1 << ". " << files[i].filename().string() << "\n";
        }
        std::cout << "请输入编号或文件名(默认 1):";

        std::string input;
        std::getline(std::cin, input);
        if (input.empty()) {
            return files.front();
        }

        std::istringstream indexStream(input);
        int fileIndex = 0;
        if (indexStream >> fileIndex && fileIndex >= 1 && fileIndex <= static_cast<int>(files.size())) {
            return files[fileIndex - 1];
        }

        std::filesystem::path filePath = input;
        if (!filePath.has_parent_path()) {
            filePath = caseDirectory / filePath;
        }
        if (filePath.extension().empty()) {
            filePath += ".json";
        }
        return filePath;
    }

    std::vector<SkillConfig> toSkillConfigs(const std::vector<Skill>& skills) {
        std::vector<SkillConfig> skillConfigs;
        for (const Skill& skill : skills) {
            skillConfigs.push_back({skill.damage, skill.cooldown});
        }
        return skillConfigs;
    }

    // ---- 迷宫 JSON 导入 ----

    std::vector<std::vector<std::string>> parseStringMatrix(const std::string& text, std::size_t& index) {
        skipWhitespace(text, index);
        if (index >= text.size() || text[index] != '[') {
            throw std::runtime_error("迷宫矩阵解析失败");
        }
        ++index;

        std::vector<std::vector<std::string>> rows;
        while (true) {
            skipWhitespace(text, index);
            if (index < text.size() && text[index] == ']') {
                ++index;
                break;
            }

            // parse one row (string array)
            skipWhitespace(text, index);
            if (index >= text.size() || text[index] != '[') {
                throw std::runtime_error("迷宫行解析失败");
            }
            ++index;

            std::vector<std::string> row;
            while (true) {
                skipWhitespace(text, index);
                if (index < text.size() && text[index] == ']') {
                    ++index;
                    break;
                }

                // parse one string value
                skipWhitespace(text, index);
                if (index >= text.size() || text[index] != '"') {
                    throw std::runtime_error("迷宫单元格字符串解析失败");
                }
                ++index;
                std::string cell;
                while (index < text.size() && text[index] != '"') {
                    cell += text[index];
                    ++index;
                }
                if (index >= text.size()) {
                    throw std::runtime_error("迷宫单元格字符串未闭合");
                }
                ++index;  // skip closing quote
                row.push_back(cell);

                skipWhitespace(text, index);
                if (index < text.size() && text[index] == ',') {
                    ++index;
                    continue;
                }
                if (index < text.size() && text[index] == ']') {
                    ++index;
                    break;
                }
                throw std::runtime_error("迷宫单元格分隔符解析失败");
            }
            rows.push_back(row);

            skipWhitespace(text, index);
            if (index < text.size() && text[index] == ',') {
                ++index;
                continue;
            }
            if (index < text.size() && text[index] == ']') {
                ++index;
                break;
            }
            throw std::runtime_error("迷宫行分隔符解析失败");
        }
        return rows;
    }

    Maze buildMazeFromGrid(const std::vector<std::vector<std::string>>& grid) {
        Maze maze;
        maze.size = static_cast<int>(grid.size());
        maze.grid.resize(maze.size, std::vector<CellType>(maze.size, CellType::Path));

        for (int r = 0; r < maze.size; ++r) {
            for (int c = 0; c < static_cast<int>(grid[r].size()); ++c) {
                const std::string& ch = grid[r][c];
                if (ch == "#") {
                    maze.grid[r][c] = CellType::Wall;
                } else if (ch == "S" || ch == "s") {
                    maze.grid[r][c] = CellType::Start;
                    maze.start = {r, c};
                } else if (ch == "E" || ch == "e") {
                    maze.grid[r][c] = CellType::End;
                    maze.end = {r, c};
                } else if (ch == "B" || ch == "b") {
                    maze.grid[r][c] = CellType::Boss;
                    maze.bosses.push_back({r, c});
                } else if (ch == "G" || ch == "g") {
                    maze.grid[r][c] = CellType::Coin;
                    maze.coins.push_back({r, c});
                } else if (ch == "T" || ch == "t") {
                    maze.grid[r][c] = CellType::Trap;
                    maze.traps.push_back({r, c});
                } else {
                    maze.grid[r][c] = CellType::Path;  // " " or unknown → path
                }
            }
        }
        return maze;
    }

    Maze loadMazeFromJson(const std::filesystem::path& filePath) {
        std::string text = readFile(filePath);
        std::size_t mazeIndex = findValueStart(text, "maze");
        std::vector<std::vector<std::string>> grid = parseStringMatrix(text, mazeIndex);
        return buildMazeFromGrid(grid);
    }

    std::vector<std::filesystem::path> listMazeFiles() {
        std::vector<std::filesystem::path> files;

        const std::filesystem::path testDir = "迷宫组测试数据/迷宫测试样例及测试方法/mazes";
        if (std::filesystem::exists(testDir)) {
            for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(testDir)) {
                if (entry.is_regular_file() && entry.path().extension() == ".json") {
                    files.push_back(entry.path());
                }
            }
        }

        std::sort(files.begin(), files.end());
        return files;
    }

    std::filesystem::path chooseMazeFile() {
        std::vector<std::filesystem::path> files = listMazeFiles();
        if (files.empty()) {
            throw std::runtime_error("未找到可导入的迷宫 JSON 文件");
        }

        std::cout << "可导入的迷宫 JSON 文件：\n";
        for (std::size_t i = 0; i < files.size(); ++i) {
            std::cout << i + 1 << ". " << files[i].string() << "\n";
        }
        std::cout << "请输入编号或路径(默认 1):";

        std::string input;
        std::getline(std::cin, input);
        if (input.empty()) {
            return files.front();
        }

        std::istringstream indexStream(input);
        int fileIndex = 0;
        if (indexStream >> fileIndex && fileIndex >= 1 && fileIndex <= static_cast<int>(files.size())) {
            return files[fileIndex - 1];
        }

        return std::filesystem::path(input);
    }
}

int main() {
    system("chcp 65001 > nul");
    try {
        MazeGenerator generator;
        MazeValidator validator;
        ResourcePlanner resourcePlanner;
        Visualization visualization;
        JsonExporter jsonExporter;
        BossStrategy bossStrategy;

        std::cout << "迷宫探险游戏 - 迷宫生成过程演示\n";

        std::cout << "迷宫来源：\n";
        std::cout << "1. 随机生成\n";
        std::cout << "2. 从 JSON 文件导入\n";
        std::cout << "输入选项(默认 1):";
        std::string mazeSourceChoice;
        std::getline(std::cin, mazeSourceChoice);
        bool importMaze = mazeSourceChoice == "2";
        Maze maze;
        std::filesystem::path importedMazeFile;

        if (importMaze) {
            importedMazeFile = chooseMazeFile();
            std::cout << "正在导入迷宫: " << importedMazeFile.string() << "\n";
            maze = loadMazeFromJson(importedMazeFile);
            std::cout << "导入成功，迷宫尺寸: " << maze.size << "x" << maze.size << "\n";
        } else {
            std::cout << "请选择生成算法：\n";
            std::cout << "1. DFS / 回溯法\n";
            std::cout << "2. 递归分治法\n";
            std::cout << "3. BFS / 广度优先生成\n";
            std::cout << "4. Greedy / 贪心生成\n";
            std::cout << "5. 最小生成树(Prim贪心)生成\n";
            std::cout << "输入选项(默认 2):";

            std::string choice;
            std::getline(std::cin, choice);
            std::string algorithm = "division";
            if (choice == "1") {
                algorithm = "dfs";
            } else if (choice == "3") {
                algorithm = "bfs";
            } else if (choice == "4") {
                algorithm = "greedy";
            } else if (choice == "5") {
                algorithm = "mst";
            }

            std::cout << "请输入迷宫尺寸(默认 15，最小 5，偶数会自动调整为下一个奇数):";
            std::string sizeInput;
            std::getline(std::cin, sizeInput);
            int mazeSize = 15;
            if (!sizeInput.empty()) {
                std::istringstream sizeStream(sizeInput);
                if (!(sizeStream >> mazeSize)) {
                    std::cout << "输入无效，使用默认尺寸 15。\n";
                    mazeSize = 15;
                }
            }
            if (mazeSize < 5) {
                std::cout << "迷宫尺寸过小，已调整为 5。\n";
                mazeSize = 5;
            }
            if (mazeSize % 2 == 0) {
                ++mazeSize;
                std::cout << "迷宫尺寸已调整为奇数 " << mazeSize << "。\n";
            }

            std::cout << "是否展示生成过程？(Y/N,默认 Y):";
            std::string animationChoice;
            std::getline(std::cin, animationChoice);
            bool showAnimation = animationChoice != "n" && animationChoice != "N";

            if (showAnimation) {
                maze = generator.generate(mazeSize, algorithm, 0, [&](const Maze& currentMaze, const std::string& message) {
                    visualization.printMazeFrame(currentMaze, message);
                    std::this_thread::sleep_for(std::chrono::milliseconds(80));
                });
            } else {
                maze = generator.generate(mazeSize, algorithm, 0);
            }
        }
        ValidationResult result = validator.validate(maze);
        ResourcePlanResult resourcePlan = resourcePlanner.plan(maze);
        ResourcePlanResult preBossResourcePlan = resourcePlanner.planBeforeBoss(maze);
        AnyStartPlanResult anyStartPlan = resourcePlanner.planAnyStart(maze);
        GameConfig config;
        std::mt19937 configRng(std::random_device{}());
        std::uniform_int_distribution<int> bossHealthDistribution(24, 44);
        config.playerSkills = {{8, 4}, {2, 0}, {4, 2}, {6, 3}};
        config.coinConsumption = 20;

        std::vector<Skill> bossSkills = {
            {"强力斩击", 8, 4},
            {"普通攻击", 2, 0},
            {"快速打击", 4, 2},
            {"蓄力攻击", 6, 3}
        };

        std::cout << "BOSS 配置来源：\n";
        std::cout << "1. 随机生成\n";
        std::cout << "2. 从测试 JSON 导入\n";
        std::cout << "输入选项(默认 1):";
        std::string bossSourceChoice;
        std::getline(std::cin, bossSourceChoice);
        bool importBossCase = bossSourceChoice == "2";
        std::filesystem::path importedBossFile;

        int searchUpperBound = 100;
        int difficultyMargin = 2;   // 给最优策略的回合数增加一定余量，以便贪心策略可能无法在限定回合内通关
        BossCampaignResult campaignResult;
        GreedyCampaignResult greedyResult;

        if (importBossCase) {
            const std::filesystem::path caseDirectory = "迷宫组测试数据/Boss战测试样例";
            importedBossFile = chooseBossCaseFile(caseDirectory);
            BossCase bossCase = loadBossCase(importedBossFile);
            config.bossHealths = bossCase.bossHealths;
            bossSkills = bossCase.skills;
            config.playerSkills = toSkillConfigs(bossSkills);
            searchUpperBound = bossCase.hasMinRounds ? bossCase.minRounds : 1000;

            BossCampaignResult optimalCampaignResult = bossStrategy.solveCampaign(
                config.bossHealths,
                bossSkills,
                searchUpperBound
            );
            if (!optimalCampaignResult.canClear) {
                throw std::runtime_error("导入的 BOSS 配置无法在搜索上限内通关");
            }

            config.minRounds = bossCase.hasMinRounds
                ? bossCase.minRounds
                : optimalCampaignResult.minTurns + difficultyMargin;
            campaignResult = bossStrategy.solveCampaign(
                config.bossHealths,
                bossSkills,
                config.minRounds
            );
            greedyResult = bossStrategy.solveGreedyCampaign(
                config.bossHealths,
                bossSkills,
                config.minRounds
            );
        } else {
            int bossGroupCount = std::max(3, maze.size / 4);
            for (int attempt = 0; attempt < 200; ++attempt) {
                config.bossHealths.clear();
                for (int i = 0; i < bossGroupCount; ++i) {
                    config.bossHealths.push_back(bossHealthDistribution(configRng));
                }

                BossCampaignResult optimalCampaignResult = bossStrategy.solveCampaign(
                    config.bossHealths,
                    bossSkills,
                    searchUpperBound
                );
                if (!optimalCampaignResult.canClear) {
                    continue;
                }

                config.minRounds = optimalCampaignResult.minTurns + difficultyMargin;
                GreedyCampaignResult candidateGreedyResult = bossStrategy.solveGreedyCampaign(
                    config.bossHealths,
                    bossSkills,
                    config.minRounds
                );

                if (!candidateGreedyResult.canClear || candidateGreedyResult.turns > config.minRounds) {
                    campaignResult = bossStrategy.solveCampaign(
                        config.bossHealths,
                        bossSkills,
                        config.minRounds
                    );
                    greedyResult = candidateGreedyResult;
                    break;
                }
            }
        }

        if (config.bossHealths.empty() || !campaignResult.canClear) {
            throw std::runtime_error(importBossCase
                ? "导入的 BOSS 配置在限定回合内无法通关"
                : "无法生成满足最优策略可通关且贪心策略受限的 BOSS 配置");
        }

        int availableResource = std::max(0, preBossResourcePlan.maxResource);
        int moveSteps = resourcePlan.fullPath.empty()
            ? 0
            : std::max(0, static_cast<int>(resourcePlan.fullPath.size()));
        double coinStepRatio = moveSteps > 0
            ? static_cast<double>(resourcePlan.maxResource) / moveSteps
            : 0.0;
        config.baseline.coinStepRatio = coinStepRatio;
        config.baseline.finalResource = resourcePlan.maxResource;
        config.baseline.steps = moveSteps;
        config.baseline.paths = resourcePlan.fullPath;
        for (int skillIndex : campaignResult.skillIndexes) {
            config.baseline.skillSequence.push_back(skillIndex + 1);
        }
        int expectedRevives = greedyResult.canClear
            ? std::max(1, greedyResult.turns - config.minRounds + 1)
            : std::max(1, difficultyMargin + 1);
        config.coinConsumption = availableResource > 0
            ? std::max(1, availableResource / expectedRevives)
            : 1;

        std::string outputFile = "generated_maze_" + std::to_string(maze.size) + "_" + std::to_string(maze.size) + ".json";
        jsonExporter.exportToFile(maze, config, outputFile);

        std::cout << "迷宫探险游戏 - 迷宫设计\n\n";
        visualization.printMaze(maze);
        visualization.printValidation(result);
        visualization.printResourcePlan(resourcePlan);
        visualization.printAnyStartPlan(anyStartPlan);
        std::cout << "\nBOSS战开始！\n";
        if (importBossCase) {
            std::cout << "BOSS 配置来源: 导入 " << importedBossFile.filename().string() << "\n";
        } else {
            std::cout << "BOSS 配置来源: 随机生成\n";
        }
        std::cout << "BOSS触发点对应的连续血量序列: ";
        for (std::size_t i = 0; i < config.bossHealths.size(); ++i) {
            std::cout << config.bossHealths[i];
            if (i + 1 < config.bossHealths.size()) {
                std::cout << ", ";
            }
        }
        std::cout << '\n';
        std::cout << "玩家可用技能: ";
        for (std::size_t i = 0; i < bossSkills.size(); ++i) {
            std::cout << bossSkills[i].name << "(伤害" << bossSkills[i].damage << ",冷却" << bossSkills[i].cooldown << ')';
            if (i + 1 < bossSkills.size()) {
                std::cout << ", ";
            }
        }
        std::cout << '\n';
        if (importBossCase) {
            std::cout << "限定总回合数：" << config.minRounds << "（导入配置";
            if (!campaignResult.canClear && searchUpperBound == config.minRounds) {
                std::cout << "，当前限定回合内未通关";
            }
            std::cout << "）\n";
        } else {
            std::cout << "限定总回合数：" << config.minRounds << "（最优回合 + " << difficultyMargin << " 回合难度余量）\n";
        }
        std::cout << "打 BOSS 前最多可获得资源：" << preBossResourcePlan.maxResource
                  << "（总最优资源 " << resourcePlan.maxResource << " 中，BOSS 后资源不计入复活预算）\n";
        std::cout << "金币/步数比：" << coinStepRatio << "（最终金币 / 移动步数，其中移动步数 = " << moveSteps << "）\n";
        std::cout << "复活所需金币数：" << config.coinConsumption
                  << "（打 BOSS 前可收集资源 " << availableResource
                  << " / 预计复活次数 " << expectedRevives << "，提供给 AI 玩家用于失败后复活判定）\n";

        std::cout << "\n分支限界最优战斗过程：\n";
        if (campaignResult.rounds.empty()) {
            std::cout << "没有需要执行的 BOSS 战回合\n";
        }
        for (std::size_t i = 0; i < campaignResult.rounds.size(); ++i) {
            const BossCampaignRound& round = campaignResult.rounds[i];
            std::cout << "回合" << i + 1 << ": ";
            if (i == 0 || campaignResult.rounds[i - 1].bossIndex != round.bossIndex) {
                std::cout << "挑战BOSS" << round.bossIndex + 1 << "，";
            }
            std::cout << "使用" << round.skillName << "，BOSS" << round.bossIndex + 1 << "血量: " << round.remainingHealth << '\n';
        }

        if (campaignResult.canClear) {
            std::cout << "\nBOSS战配置生成成功！\n";
            std::cout << "理论最小回合数: " << campaignResult.minTurns << '\n';
            std::cout << "AI 玩家挑战限定回合数: " << config.minRounds << '\n';
            std::cout << "最优技能序列: ";
            for (std::size_t i = 0; i < campaignResult.skillSequence.size(); ++i) {
                std::cout << campaignResult.skillSequence[i];
                if (i + 1 < campaignResult.skillSequence.size()) {
                    std::cout << "→";
                }
            }
            std::cout << '\n';
            std::cout << "贪心策略结果: ";
            if (greedyResult.canClear) {
                std::cout << greedyResult.turns << " 回合通关";
            } else {
                std::cout << "限定回合内未通关，已用 " << greedyResult.turns << " 回合";
            }
            std::cout << '\n';
            std::cout << "区分效果: 分支限界最优策略可通关，简单贪心策略会受到限定回合约束\n";
        } else {
            std::cout << "\nBOSS战配置生成失败！\n";
            std::cout << "当前限定回合数不足以让最优策略击败全部 BOSS\n";
        }
        std::cout << "\nJSON 导出到 " << outputFile << "\n";
    } catch (const std::exception& exception) {
        std::cerr << "错误： " << exception.what() << '\n';
        return 1;
    }

    return 0;
}
