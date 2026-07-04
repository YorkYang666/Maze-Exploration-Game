#ifndef JSON_EXPORTER_H
#define JSON_EXPORTER_H

#include "Maze.h"

#include <string>
#include <vector>

struct SkillConfig {
    int damage = 0;
    int cooldown = 0;
};

struct BaselineConfig {
    double coinStepRatio = 0.0;
    int finalResource = 0;
    int steps = 0;
    std::vector<Position> paths;
    std::vector<int> skillSequence;
};

struct GameConfig {
    std::vector<int> bossHealths;
    std::vector<SkillConfig> playerSkills;
    int minRounds = 20;
    int coinConsumption = 5;
    BaselineConfig baseline;
};

class JsonExporter {
public:
    void exportToFile(const Maze& maze, const GameConfig& config, const std::string& filePath) const;
};

#endif
