from collections import deque
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse
import json
import mimetypes
import re
import subprocess
import webbrowser

ROOT_DIR = Path(__file__).resolve().parent.parent
VISUALIZER_DIR = Path(__file__).resolve().parent
HOST = "127.0.0.1"
PORT = 8000
ALGORITHMS = {
    "dfs": "1",
    "division": "2",
    "bfs": "3",
    "greedy": "4",
    "mst": "5",
}
SKILL_NAMES = ["强力斩击", "普通攻击", "快速打击", "蓄力攻击"]
LAST_EXE_RESULT = {
    "file": None,
    "stdout": "",
    "resourcePlan": None,
    "bossPlan": None,
    "anyStartPlan": None,
}
RESOURCE_VALUES = {
    "G": 50,
    "T": -30,
}


def get_skill_name(index):
    if 0 <= index < len(SKILL_NAMES):
        return SKILL_NAMES[index]
    return f"技能{index + 1}"


def parse_animation_frames(stdout, size):
    frames = []
    raw_parts = re.split(r"\x1b\[2J\x1b\[H", stdout)
    for part in raw_parts[1:]:
        if not part.strip():
            continue

        lines = part.strip("\r\n").split("\n")
        lines = [line.rstrip("\r") for line in lines]

        message = ""
        grid_start = 0
        for index, line in enumerate(lines):
            if line.startswith("当前步骤:"):
                message = line[len("当前步骤:"):].strip()
                grid_start = index + 2
                break

        if grid_start == 0:
            continue

        grid = []
        for offset in range(size):
            line_index = grid_start + offset
            if line_index < len(lines):
                cells = lines[line_index][::2]
                if len(cells) >= size:
                    grid.append(list(cells[:size]))

        if len(grid) == size:
            frames.append({"message": message, "grid": grid})

    return frames


def normalize_player_skills(skills):
    normalized = []
    if not isinstance(skills, list):
        return normalized

    for index, skill in enumerate(skills):
        if isinstance(skill, dict):
            damage = skill.get("damage", 0)
            cooldown = skill.get("cooldown", 0)
            name = skill.get("name") or get_skill_name(index)
        elif isinstance(skill, list) and len(skill) >= 2:
            damage = skill[0]
            cooldown = skill[1]
            name = get_skill_name(index)
        else:
            continue

        try:
            damage = int(damage)
            cooldown = int(cooldown)
        except (TypeError, ValueError):
            continue

        normalized.append({
            "index": index + 1,
            "name": name,
            "damage": damage,
            "cooldown": cooldown,
        })
    return normalized


def enrich_maze_data(data):
    data["PlayerSkillDetails"] = normalize_player_skills(data.get("PlayerSkills", []))
    return data


def parse_any_start_plan(cleaned):
    """解析「任意起点最优资源收集路径/步数」输出区块"""
    section_match = re.search(r"任意起点最优资源收集路径/步数\n(.*?)(?=BOSS战开始|---|$)", cleaned, re.DOTALL)
    if not section_match:
        return None

    section = section_match.group(1)
    result = {"source": "maze_game.exe"}

    resource_match = re.search(r"最多资源价值:\s*(-?\d+)", section)
    coins_match = re.search(r"收集金币数量:\s*(\d+)", section)
    traps_match = re.search(r"触发陷阱数量:\s*(\d+)", section)
    edges_match = re.search(r"最小子树边数:\s*(\d+)", section)
    diameter_match = re.search(r"子树直径:\s*(\d+)", section)
    steps_match = re.search(r"最短步数:\s*(\d+)", section)
    start_match = re.search(r"最优起点:\s*\((\d+),(\d+)\)", section)
    end_match = re.search(r"最优终点[（(]最后一个金币[）)]:\s*\((\d+),(\d+)\)", section)

    if resource_match:
        result["maxResource"] = int(resource_match.group(1))
    if coins_match:
        result["coinsCollected"] = int(coins_match.group(1))
    if traps_match:
        result["trapsTriggered"] = int(traps_match.group(1))
    if edges_match:
        result["subtreeEdges"] = int(edges_match.group(1))
    if diameter_match:
        result["diameter"] = int(diameter_match.group(1))
    if steps_match:
        result["optimalSteps"] = int(steps_match.group(1))
    if start_match:
        result["startPoint"] = [int(start_match.group(1)), int(start_match.group(2))]
    if end_match:
        result["endPoint"] = [int(end_match.group(1)), int(end_match.group(2))]

    # 金币收集顺序
    coin_seq_match = re.search(r"金币收集顺序:\s*(.+)", section)
    if coin_seq_match:
        coins = [[int(row), int(col)] for row, col in re.findall(r"\((\d+),(\d+)\)", coin_seq_match.group(1))]
        result["collectedCoins"] = coins

    # 行走路径
    walk_match = re.search(r"行走路径[（(]共\s*\d+\s*个节点[，,]\s*\d+\s*步[）)]:\s*(.+)", section)
    if walk_match:
        path = [[int(row), int(col)] for row, col in re.findall(r"\((\d+),(\d+)\)", walk_match.group(1))]
        result["walkPath"] = path

    if not result.get("walkPath") and not result.get("optimalSteps"):
        return None

    return result


def parse_exe_output(stdout):
    resource_plan = None
    boss_plan = None

    # system("pause") 在 pipe 捕获时会随机插入到 stdout 中，需要移除
    cleaned = stdout.replace("Press any key to continue . . .", "")

    path_match = re.search(r"最优资源收集路径\(不含起点和终点\):\s*(.+)", cleaned)
    ratio_match = re.search(r"金币/步数比：([^（\n]+).*?移动步数\s*=\s*(\d+)", cleaned)
    resource_match = re.search(r"最多资源价值:\s*(-?\d+)", cleaned)
    coins_match = re.search(r"收集金币数量:\s*(\d+)", cleaned)
    traps_match = re.search(r"触发陷阱数量:\s*(\d+)", cleaned)
    pre_boss_match = re.search(r"打\s*BOSS\s*前最多可获得资源[：:]\s*(-?\d+)", cleaned)
    if path_match:
        coords = [[int(row), int(col)] for row, col in re.findall(r"\((\d+),(\d+)\)", path_match.group(1))]
        move_steps = int(ratio_match.group(2)) if ratio_match else max(0, len(coords) + 1)
        final_coin = int(resource_match.group(1)) if resource_match else 0
        resource_plan = {
            "path": coords,
            "resourcePath": coords,
            "moveSteps": move_steps,
            "finalCoin": final_coin,
            "coinStepRatio": round(float(ratio_match.group(1).strip()), 2) if ratio_match else (round(final_coin / move_steps, 2) if move_steps else 0),
            "coinsCollected": int(coins_match.group(1)) if coins_match else 0,
            "trapsTriggered": int(traps_match.group(1)) if traps_match else 0,
            "preBossResource": int(pre_boss_match.group(1)) if pre_boss_match else 0,
            "dpSteps": [],
            "source": "maze_game.exe",
        }

    dp_steps = []
    dp_section = re.search(r"动态规划状态转移过程:\n(.*?)(?=最优资源收集路径|BOSS战开始|$)", cleaned, re.DOTALL)
    if dp_section:
        for line in dp_section.group(1).split("\n"):
            line = line.strip()
            m = re.match(r"DP\[(\d+)\]\[(\d+)\]\s*=\s*当前格价值\s*(-?\d+),\s*最优累计价值\s*(-?\d+)", line)
            if m:
                dp_steps.append({
                    "row": int(m.group(1)),
                    "col": int(m.group(2)),
                    "cellValue": int(m.group(3)),
                    "bestValue": int(m.group(4)),
                })
    if resource_plan and dp_steps:
        resource_plan["dpSteps"] = dp_steps

    sequence_match = re.search(r"最优技能序列:\s*(.+)", cleaned)
    turns_match = re.search(r"理论最小回合数:\s*(\d+)", cleaned)
    limit_match = re.search(r"AI 玩家挑战限定回合数:\s*(\d+)", cleaned)
    round_pattern = re.compile(r"回合(\d+):\s*(?:挑战BOSS(\d+)，)?使用([^，]+)，BOSS(\d+)血量:\s*(-?\d+)")
    skill_damage_by_name = {skill["name"]: skill["damage"] for skill in normalize_player_skills([[8, 4], [2, 0], [4, 2], [6, 3]])}
    steps = []
    sequence = []
    for match in round_pattern.finditer(cleaned):
        skill_name = match.group(3).strip()
        sequence.append(skill_name)
        damage = skill_damage_by_name.get(skill_name)
        steps.append({
            "turn": int(match.group(1)),
            "skillIndex": 0,
            "skillName": skill_name,
            "damage": damage,
            "bossIndex": int(match.group(4)),
            "remainingHealth": int(match.group(5)),
        })
    if sequence_match or steps:
        if not sequence:
            sequence = [item.strip() for item in sequence_match.group(1).split("→") if item.strip()]
        turns = int(turns_match.group(1)) if turns_match else len(sequence)
        limit = int(limit_match.group(1)) if limit_match else turns
        boss_plan = {
            "success": True,
            "turns": turns,
            "withinLimit": turns <= limit,
            "sequence": sequence,
            "steps": steps,
            "source": "maze_game.exe",
        }

    return resource_plan, boss_plan


def list_maze_files():
    """Only scan the maze test data directory — matches C++ listMazeFiles()."""
    test_dir = ROOT_DIR / "迷宫组测试数据" / "迷宫测试样例及测试方法" / "mazes"
    files = []
    if test_dir.exists():
        for entry in sorted(test_dir.iterdir()):
            if entry.is_file() and entry.suffix == ".json":
                files.append(entry)
    return files


def list_boss_files():
    """Match C++ listBossCaseFiles() ordering so index-based selection is consistent."""
    case_dir = ROOT_DIR / "迷宫组测试数据" / "Boss战测试样例"
    files = []
    if case_dir.exists():
        for entry in sorted(case_dir.iterdir()):
            if entry.is_file() and entry.suffix == ".json":
                files.append(entry)
    return files


def find_default_maze_file():
    best_files = sorted(ROOT_DIR.glob("best_maze_design_*.json"))
    if best_files:
        return best_files[0]

    generated_files = sorted(
        ROOT_DIR.glob("generated_maze_*_*.json"),
        key=lambda path: path.stat().st_mtime,
        reverse=True
    )
    if generated_files:
        return generated_files[0]

    return ROOT_DIR / "generated_maze_15_15.json"


def is_inside(child, parent):
    try:
        child.resolve().relative_to(parent.resolve())
        return True
    except ValueError:
        return False


def resolve_maze_file(file_name):
    if not file_name:
        return find_default_maze_file()

    candidate = (ROOT_DIR / file_name).resolve()
    if candidate.suffix.lower() == ".json" and is_inside(candidate, ROOT_DIR) and candidate.exists():
        return candidate
    return None


def load_maze_data(file_name=None):
    maze_file = resolve_maze_file(file_name)
    if maze_file is None or not maze_file.exists():
        raise FileNotFoundError("未找到指定迷宫 JSON 文件")

    data = json.loads(maze_file.read_text(encoding="utf-8"))
    data["__fileName"] = maze_file.name
    data["__filePath"] = str(maze_file.relative_to(ROOT_DIR)).replace("\\", "/")
    return enrich_maze_data(data), maze_file


def neighbors(row, col, maze):
    height = len(maze)
    width = len(maze[0]) if height else 0
    for dr, dc in ((-1, 0), (1, 0), (0, -1), (0, 1)):
        nr, nc = row + dr, col + dc
        if 0 <= nr < height and 0 <= nc < width and maze[nr][nc] != "#":
            yield nr, nc


def bfs_path(maze, start, goal):
    if start == goal:
        return [start]

    queue = deque([start])
    previous = {start: None}
    while queue:
        current = queue.popleft()
        for nxt in neighbors(current[0], current[1], maze):
            if nxt in previous:
                continue
            previous[nxt] = current
            if nxt == goal:
                path = [goal]
                while path[-1] != start:
                    path.append(previous[path[-1]])
                path.reverse()
                return path
            queue.append(nxt)
    return []


def find_cell(maze, target):
    for row, line in enumerate(maze):
        for col, value in enumerate(line):
            if value == target:
                return row, col
    return None


def collect_resource_points(maze):
    points = []
    for row, line in enumerate(maze):
        for col, value in enumerate(line):
            if value in RESOURCE_VALUES:
                points.append((row, col))
    return points


def score_path(maze, path):
    seen = set()
    final_coin = 0
    coins = 0
    traps = 0
    resource_path = []
    full_path = []
    start = find_cell(maze, "S")
    end = find_cell(maze, "E")
    previous = start
    if start is not None:
        full_path.append(start)

    for cell in path:
        if previous is not None:
            segment = bfs_path(maze, previous, cell)
            if segment:
                full_path.extend(segment[1:])
        previous = cell
        if cell in seen:
            continue
        seen.add(cell)
        value = maze[cell[0]][cell[1]]
        if value == "G":
            final_coin += 50
            coins += 1
            resource_path.append(cell)
        elif value == "T":
            final_coin -= 30
            traps += 1
            resource_path.append(cell)

    if previous is not None and end is not None:
        segment = bfs_path(maze, previous, end)
        if segment:
            full_path.extend(segment[1:])
    elif end is not None and not full_path:
        full_path.append(end)

    move_steps = max(0, len(full_path) - 1)
    return {
        "finalCoin": final_coin,
        "coinsCollected": coins,
        "trapsTriggered": traps,
        "moveSteps": move_steps,
        "coinStepRatio": round(final_coin / move_steps, 2) if move_steps else 0,
        "resourcePath": [[row, col] for row, col in resource_path],
        "fullPath": [[row, col] for row, col in full_path],
    }


def compute_resource_plan(maze):
    start = find_cell(maze, "S")
    end = find_cell(maze, "E")
    if start is None or end is None:
        raise ValueError("迷宫缺少起点 S 或终点 E")

    main_path = bfs_path(maze, start, end)
    if not main_path:
        raise ValueError("起点无法到达终点")

    main_set = set(main_path)
    explored_branches = set()
    full_path = [start]

    def collect_branch(entry):
        stack = [entry]
        component = set()
        resource_value = 0
        while stack:
            cell = stack.pop()
            if cell in component or cell in main_set:
                continue
            component.add(cell)
            resource_value += RESOURCE_VALUES.get(maze[cell[0]][cell[1]], 0)
            for nxt in neighbors(cell[0], cell[1], maze):
                if nxt not in component and nxt not in main_set:
                    stack.append(nxt)
        return component, resource_value

    def append_branch_walk(entry, component):
        visited = set()

        def walk(cell, parent):
            visited.add(cell)
            for nxt in neighbors(cell[0], cell[1], maze):
                if nxt == parent or nxt not in component or nxt in visited:
                    continue
                full_path.append(nxt)
                walk(nxt, cell)
                full_path.append(cell)

        full_path.append(entry)
        walk(entry, None)

    for index, cell in enumerate(main_path):
        if index > 0 and full_path[-1] != cell:
            full_path.append(cell)

        for entry in neighbors(cell[0], cell[1], maze):
            if entry in main_set or entry in explored_branches:
                continue
            component, resource_value = collect_branch(entry)
            explored_branches.update(component)
            if resource_value <= 0:
                continue

            before_len = len(full_path)
            append_branch_walk(entry, component)
            if full_path[-1] != cell:
                full_path.append(cell)
            if len(full_path) == before_len:
                continue

    best_score = score_path(maze, full_path)
    best_score["path"] = best_score.get("fullPath", [[row, col] for row, col in full_path])
    best_score["preBossResource"] = None
    best_score["dpSteps"] = []
    best_score["source"] = "visualizer"
    return best_score


def solve_boss_plan(data):
    boss_healths = data.get("B", [])
    skills = data.get("PlayerSkills", [])
    max_turns = int(data.get("minRouds", 0) or 0)
    if not isinstance(boss_healths, list) or not isinstance(skills, list) or not skills:
        raise ValueError("JSON 缺少 B 或 PlayerSkills 配置")
    if max_turns <= 0:
        max_turns = 120

    skill_data = []
    for skill in normalize_player_skills(skills):
        skill_data.append({
            "index": skill["index"] - 1,
            "damage": skill["damage"],
            "cooldown": skill["cooldown"],
            "name": skill["name"],
        })
    if not skill_data:
        raise ValueError("PlayerSkills 格式应为 [damage, cooldown]")

    living = 0
    while living < len(boss_healths) and int(boss_healths[living]) <= 0:
        living += 1
    if living == len(boss_healths):
        return {"success": True, "turns": 0, "withinLimit": True, "sequence": [], "steps": [], "source": "visualizer"}

    skill_order = sorted(skill_data, key=lambda item: item["damage"], reverse=True)
    max_damage = max(item["damage"] for item in skill_data)
    start_state = (living, int(boss_healths[living]), tuple(0 for _ in skill_data))
    queue = deque([(start_state, [], [])])
    seen = {start_state: 0}
    state_limit = 200000

    while queue and len(seen) < state_limit:
        (boss_index, remaining_health, cooldowns), sequence, steps = queue.popleft()
        turn = len(sequence)
        if turn >= max_turns:
            continue

        remaining_total = remaining_health + sum(int(value) for value in boss_healths[boss_index + 1:])
        if max_damage <= 0 or turn + ((remaining_total + max_damage - 1) // max_damage) > max_turns:
            continue

        for skill in skill_order:
            idx = skill["index"]
            if skill["damage"] <= 0 or cooldowns[idx] > 0:
                continue

            next_cooldowns = [max(0, value - 1) for value in cooldowns]
            next_cooldowns[idx] = skill["cooldown"]
            next_health = max(0, remaining_health - skill["damage"])
            next_boss = boss_index
            step = {
                "turn": turn + 1,
                "skillIndex": idx + 1,
                "skillName": skill["name"],
                "damage": skill["damage"],
                "bossIndex": boss_index + 1,
                "remainingHealth": next_health,
            }
            while next_health == 0:
                next_boss += 1
                if next_boss == len(boss_healths):
                    next_sequence = sequence + [skill["name"]]
                    return {
                        "success": True,
                        "turns": turn + 1,
                        "withinLimit": turn + 1 <= max_turns,
                        "sequence": next_sequence,
                        "steps": steps + [step],
                        "source": "visualizer",
                    }
                next_health = int(boss_healths[next_boss])

            next_state = (next_boss, next_health, tuple(next_cooldowns))
            if seen.get(next_state, max_turns + 1) <= turn + 1:
                continue
            seen[next_state] = turn + 1
            queue.append((next_state, sequence + [skill["name"]], steps + [step]))

    return {
        "success": False,
        "turns": -1,
        "withinLimit": False,
        "sequence": [],
        "steps": [],
        "source": "visualizer",
        "error": "在限定回合或状态上限内未找到通关序列",
    }


class MazeVisualizerHandler(BaseHTTPRequestHandler):
    def send_text(self, status, content, content_type="text/plain; charset=utf-8"):
        encoded = content.encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(encoded)))
        self.end_headers()
        self.wfile.write(encoded)

    def send_json(self, status, payload):
        self.send_text(status, json.dumps(payload, ensure_ascii=False), "application/json; charset=utf-8")

    def send_file(self, file_path):
        if not file_path.exists() or not file_path.is_file():
            self.send_text(404, "文件不存在")
            return

        content_type = mimetypes.guess_type(str(file_path))[0] or "application/octet-stream"
        data = file_path.read_bytes()
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def parse_file_param(self):
        query = parse_qs(urlparse(self.path).query)
        return query.get("file", [None])[0]

    def send_maze_json(self):
        try:
            data, _ = load_maze_data(self.parse_file_param())
        except FileNotFoundError:
            self.send_json(404, {
                "error": "未找到迷宫 JSON 文件，请先运行 maze_game.exe 生成 generated_maze_15_15.json，或放置 best_maze_design_组长名.json。"
            })
            return
        except json.JSONDecodeError as exception:
            self.send_json(500, {"error": "JSON 解析失败", "detail": str(exception)})
            return

        self.send_json(200, data)

    def send_resource_plan(self):
        try:
            data, maze_file = load_maze_data(self.parse_file_param())
            if LAST_EXE_RESULT.get("file") == str(maze_file.resolve()) and LAST_EXE_RESULT.get("resourcePlan"):
                self.send_json(200, LAST_EXE_RESULT["resourcePlan"])
                return
            maze = data.get("maze")
            if not isinstance(maze, list):
                raise ValueError("JSON 中缺少 maze 数组字段")
            self.send_json(200, compute_resource_plan(maze))
        except (FileNotFoundError, ValueError, json.JSONDecodeError) as exception:
            self.send_json(400, {"error": str(exception)})

    def send_boss_plan(self):
        try:
            data, maze_file = load_maze_data(self.parse_file_param())
            if LAST_EXE_RESULT.get("file") == str(maze_file.resolve()) and LAST_EXE_RESULT.get("bossPlan"):
                self.send_json(200, LAST_EXE_RESULT["bossPlan"])
                return
            self.send_json(200, solve_boss_plan(data))
        except (FileNotFoundError, ValueError, json.JSONDecodeError) as exception:
            self.send_json(400, {"error": str(exception)})

    def send_any_start_plan(self):
        try:
            _, maze_file = load_maze_data(self.parse_file_param())
            if LAST_EXE_RESULT.get("file") == str(maze_file.resolve()) and LAST_EXE_RESULT.get("anyStartPlan"):
                self.send_json(200, LAST_EXE_RESULT["anyStartPlan"])
                return
            self.send_json(400, {"error": "没有任意起点路径数据，请先通过 maze_game.exe 生成迷宫"})
        except (FileNotFoundError, ValueError, json.JSONDecodeError) as exception:
            self.send_json(400, {"error": str(exception)})

    def read_json_body(self):
        length = int(self.headers.get("Content-Length", "0"))
        if length <= 0:
            return {}
        return json.loads(self.rfile.read(length).decode("utf-8"))

    def send_maze_files(self):
        raw = []
        for path in list_maze_files():
            raw.append({
                "index": len(raw) + 1,
                "name": path.name,
                "path": str(path.relative_to(ROOT_DIR)).replace("\\", "/"),
            })
        self.send_json(200, {"files": raw})

    def send_boss_files(self):
        raw = []
        for path in list_boss_files():
            raw.append({
                "index": len(raw) + 1,
                "name": path.name,
                "path": str(path.relative_to(ROOT_DIR)).replace("\\", "/"),
            })
        self.send_json(200, {"files": raw})

    def generate_maze(self):
        try:
            payload = self.read_json_body()
        except json.JSONDecodeError:
            self.send_json(400, {"error": "请求体不是有效 JSON"})
            return

        maze_source = str(payload.get("mazeSource", "generate"))
        boss_source = str(payload.get("bossSource", "generate"))

        executable = ROOT_DIR / "maze_game.exe"
        if not executable.exists():
            self.send_json(500, {"error": "maze_game.exe 不存在，请先构建项目"})
            return

        # Build stdin input matching the C++ interactive flow:
        #   1. maze source (1=generate, 2=import)
        #   2. if generate: algorithm, size, animation
        #      if import:   file index
        #   3. boss source (1=generate, 2=import)
        #   4. if import:   file index
        user_input_lines = []

        if maze_source == "import":
            maze_index = payload.get("mazeFileIndex", 1)
            user_input_lines.append("2")          # choose "import maze"
            user_input_lines.append(str(maze_index))
        else:
            user_input_lines.append("1")          # choose "generate maze"

            algorithm = str(payload.get("algorithm", "division"))
            if algorithm not in ALGORITHMS:
                self.send_json(400, {"error": "未知生成方法"})
                return

            try:
                size = int(payload.get("size", 15))
            except (TypeError, ValueError):
                self.send_json(400, {"error": "迷宫大小必须是数字"})
                return
            if size < 5:
                self.send_json(400, {"error": "迷宫大小至少为 5"})
                return
            if size % 2 == 0:
                size += 1

            animate = bool(payload.get("animate", False))
            user_input_lines.append(ALGORITHMS[algorithm])
            user_input_lines.append(str(size))
            user_input_lines.append("y" if animate else "n")

        if boss_source == "import":
            boss_index = payload.get("bossFileIndex", 1)
            user_input_lines.append("2")          # choose "import BOSS"
            user_input_lines.append(str(boss_index))
        else:
            user_input_lines.append("1")          # choose "random BOSS"

        user_input = "\n".join(user_input_lines) + "\n"
        animate = bool(payload.get("animate", False))

        # For imported mazes we don't know size upfront — parse it from the C++ welcome line
        size = int(payload.get("size", 15))

        try:
            result = subprocess.run(
                [str(executable)],
                cwd=ROOT_DIR,
                input=user_input,
                text=True,
                capture_output=True,
                timeout=120,
                encoding="utf-8",
                errors="replace",
            )
        except subprocess.TimeoutExpired:
            self.send_json(504, {"error": "生成迷宫超时"})
            return

        if result.returncode != 0:
            self.send_json(500, {
                "error": "maze_game.exe 运行失败",
                "stdout": result.stdout,
                "stderr": result.stderr,
            })
            return

        # Parse actual maze size from stdout to locate the exact output file
        size = int(payload.get("size", 15))
        size_match = re.search(r"导入成功，迷宫尺寸:\s*(\d+)", result.stdout)
        if not size_match:
            size_match = re.search(r"迷宫尺寸[已调整为奇数：:\s]*(\d+)", result.stdout)
        if size_match:
            size = int(size_match.group(1))

        # Always try the exact filename first — the C++ always writes generated_maze_<N>_<N>.json
        output_file = ROOT_DIR / f"generated_maze_{size}_{size}.json"
        if not output_file.exists():
            output_file = find_default_maze_file()
        if not output_file.exists():
            self.send_json(500, {"error": "生成后未找到输出 JSON 文件"})
            return

        try:
            data, _ = load_maze_data(str(output_file.relative_to(ROOT_DIR)))
        except (FileNotFoundError, json.JSONDecodeError) as exception:
            self.send_json(500, {"error": str(exception)})
            return

        resource_plan, boss_plan = parse_exe_output(result.stdout)
        any_start_plan = parse_any_start_plan(result.stdout.replace("Press any key to continue . . .", ""))
        LAST_EXE_RESULT["file"] = str(output_file.resolve())
        LAST_EXE_RESULT["stdout"] = result.stdout
        LAST_EXE_RESULT["resourcePlan"] = resource_plan
        LAST_EXE_RESULT["bossPlan"] = boss_plan
        LAST_EXE_RESULT["anyStartPlan"] = any_start_plan

        response = {
            "ok": True,
            "file": data.get("__filePath", data.get("__fileName")),
            "maze": data,
            "resourcePlan": resource_plan,
            "bossPlan": boss_plan,
            "anyStartPlan": any_start_plan,
            "stdout": result.stdout,
        }
        if animate and maze_source != "import":
            response["frames"] = parse_animation_frames(result.stdout, size)

        self.send_json(200, response)

    def do_GET(self):
        path = urlparse(self.path).path
        if path == "/" or path == "/index.html":
            self.send_file(VISUALIZER_DIR / "index.html")
            return

        if path == "/api/maze":
            self.send_maze_json()
            return

        if path == "/api/resource-plan":
            self.send_resource_plan()
            return

        if path == "/api/boss-plan":
            self.send_boss_plan()
            return

        if path == "/api/any-start-plan":
            self.send_any_start_plan()
            return

        if path == "/api/maze-files":
            self.send_maze_files()
            return

        if path == "/api/boss-files":
            self.send_boss_files()
            return

        self.send_text(404, "页面不存在")

    def do_POST(self):
        path = urlparse(self.path).path
        if path == "/api/generate":
            self.generate_maze()
            return
        self.send_json(404, {"error": "页面不存在"})

    def log_message(self, format, *args):
        print("[%s] %s" % (self.log_date_time_string(), format % args))


def main():
    server = ThreadingHTTPServer((HOST, PORT), MazeVisualizerHandler)
    url = f"http://{HOST}:{PORT}"
    print(f"迷宫可视化服务已启动: {url}")
    print("读取优先级: best_maze_design_*.json -> 最新 generated_maze_*_*.json -> generated_maze_15_15.json")
    print("按 Ctrl+C 退出服务")
    webbrowser.open(url)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\n迷宫可视化服务已停止")
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
