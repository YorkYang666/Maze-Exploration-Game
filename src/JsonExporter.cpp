#include "JsonExporter.h"

#include <fstream>
#include <iomanip>
#include <stdexcept>

void JsonExporter::exportToFile(const Maze& maze, const GameConfig& config, const std::string& filePath) const {
    std::ofstream output(filePath);
    if (!output) {
        throw std::runtime_error("failed to open output file: " + filePath);
    }

    output << "{\n";
    output << "  \"maze\": [\n";
    for (int row = 0; row < maze.size; ++row) {
        output << "    [";
        for (int col = 0; col < maze.size; ++col) {
            output << "\"" << toChar(maze.grid[row][col]) << "\"";
            if (col + 1 < maze.size) {
                output << ",";
            }
        }
        output << "]";
        if (row + 1 < maze.size) {
            output << ",";
        }
        output << "\n";
    }
    output << "  ],\n";

    output << "  \"PlayerSkills\":[";
    for (std::size_t i = 0; i < config.playerSkills.size(); ++i) {
        output << "[" << config.playerSkills[i].damage << "," << config.playerSkills[i].cooldown << "]";
        if (i + 1 < config.playerSkills.size()) {
            output << ",";
        }
    }
    output << "],\n";

    output << "  \"minRouds\": " << config.minRounds << ",\n";
    output << "  \"CoinConsumption\": " << config.coinConsumption << ",\n";

    output << "  \"B\":[";
    for (std::size_t i = 0; i < config.bossHealths.size(); ++i) {
        output << config.bossHealths[i];
        if (i + 1 < config.bossHealths.size()) {
            output << ",";
        }
    }
    output << "],\n";

    output << "  \"baseline\": {\n";
    output << "    \"final_resource\": " << config.baseline.finalResource << ",\n";
    output << "    \"steps\": " << config.baseline.steps << ",\n";
    output << "    \"ratio\": " << std::fixed << std::setprecision(2) << config.baseline.coinStepRatio << ",\n";
    output << "    \"paths\": [";
    for (std::size_t i = 0; i < config.baseline.paths.size(); ++i) {
        output << "[" << config.baseline.paths[i].row << "," << config.baseline.paths[i].col << "]";
        if (i + 1 < config.baseline.paths.size()) {
            output << ",";
        }
    }
    output << "],\n";

    output << "    \"SkillSequence\": [";
    for (std::size_t i = 0; i < config.baseline.skillSequence.size(); ++i) {
        output << config.baseline.skillSequence[i];
        if (i + 1 < config.baseline.skillSequence.size()) {
            output << ",";
        }
    }
    output << "]\n";
    output << "  }\n";
    output << "}\n";
}
