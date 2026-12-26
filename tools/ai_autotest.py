#!/usr/bin/env python3
"""AI 走法自动化测试脚本。

模拟 C++ 的完整 AI 对局流程：
1. 从初始局面开始
2. 每回合调用 AI（request_move）获取走法
3. 用 C++ 验证器检查走法是否合法
4. 合法则应用走法（验证器返回新 FEN），继续下一回合
5. 非法则重试（最多 3 次），记录统计

用法：
    python3 tools/ai_autotest.py [回合数] [--config 配置文件路径] [--validator 验证器路径]

不包含任何 API Key 硬编码；从 Weqi 的 ai_providers.json 读取。
"""

import argparse
import json
import os
import subprocess
import sys
import time

# 允许从仓库根目录运行
ROOT_DIR = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
sys.path.insert(0, os.path.join(ROOT_DIR, "ai_adapter"))

from parser import parse_ai_response
from providers.openai_compatible import request_move, OpenAICompatibleError

DEFAULT_VALIDATOR = os.path.join(ROOT_DIR, "build", "tests", "ai_move_validator")
DATA_HOME = os.environ.get("XDG_DATA_HOME") or os.path.expanduser("~/.local/share")
DEFAULT_CONFIG = os.path.join(DATA_HOME, "Weqi", "config", "ai_providers.json")
INITIAL_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"


def load_provider(config_path):
    """从配置文件读取第一个 provider，并校验必需字段。"""
    with open(config_path, encoding="utf-8") as f:
        providers = json.load(f)
    if not isinstance(providers, list) or not providers:
        raise ValueError("配置文件中没有 provider")
    provider = providers[0]
    if not isinstance(provider, dict):
        raise ValueError("provider 配置必须是对象")
    for key in ("name", "model", "baseUrl", "apiKey"):
        if not isinstance(provider.get(key), str) or not provider[key]:
            raise ValueError(f"provider 缺少字段: {key}")
    return provider


def _run_validator(validator, payload):
    """调用 C++ 验证器，检查可执行文件与退出码。"""
    if not os.path.isfile(validator) or not os.access(validator, os.X_OK):
        raise RuntimeError(f"验证器不存在或不可执行: {validator}（请先运行 cmake --build build）")
    proc = subprocess.run(
        [validator], input=json.dumps(payload), capture_output=True,
        text=True, timeout=10, check=False,
    )
    if proc.returncode and not proc.stdout.strip():
        raise RuntimeError(f"验证器退出码 {proc.returncode}: {proc.stderr.strip()[:200]}")
    return json.loads(proc.stdout.strip())


def validate_move(validator, fen, move):
    """调用 C++ 验证器检查走法是否合法。返回 (legal, new_fen, reason)。"""
    try:
        result = _run_validator(validator, {"fen": fen, "move": move})
        return result.get("legal", False), result.get("new_fen"), result.get("reason", "")
    except Exception as e:
        return False, None, f"validator_error: {e}"


def list_legal_moves(validator, fen):
    """调用 C++ 验证器获取当前方所有合法走法（UCI 格式）。"""
    try:
        result = _run_validator(validator, {"fen": fen, "list_legal": True})
        moves = result.get("legal_moves", [])
        return moves if isinstance(moves, list) else []
    except Exception as e:
        print(f"  [错误] 获取合法走法失败: {e}")
        return []


def parse_args(argv=None):
    parser = argparse.ArgumentParser(description="Weqi AI 走法自动化测试")
    parser.add_argument("max_moves", nargs="?", type=int, default=20, help="测试回合数")
    parser.add_argument("--config", default=DEFAULT_CONFIG, help="ai_providers.json 路径")
    parser.add_argument("--validator", default=DEFAULT_VALIDATOR, help="ai_move_validator 可执行文件路径")
    parser.add_argument("--timeout", type=float, default=60.0, help="单步 AI 超时（秒）")
    return parser.parse_args(argv)


def main(argv=None):
    args = parse_args(argv)
    if args.max_moves < 1:
        print("错误：回合数必须为正整数", file=sys.stderr)
        return 1
    try:
        provider = load_provider(args.config)
    except (OSError, ValueError, json.JSONDecodeError) as e:
        print(f"错误：读取 provider 配置失败: {e}", file=sys.stderr)
        return 1

    print(f"Provider: {provider['name']} ({provider['model']})")
    print(f"Base URL: {provider['baseUrl']}")
    print(f"Validator: {args.validator}")
    print(f"测试回合数: {args.max_moves}")
    print("=" * 60)

    fen = INITIAL_FEN
    move_history = []
    stats = {"legal": 0, "illegal": 0, "retries": 0, "failed_requests": 0}
    illegal_moves = []

    for ply in range(1, args.max_moves + 1):
        parts = fen.split(" ")
        if len(parts) < 2:
            print("  [失败] FEN 无效，对局终止")
            break
        turn = parts[1]
        print(f"\n--- 第 {ply} 步（{turn}）---")
        print(f"FEN: {fen}")

        legal_moves = list_legal_moves(args.validator, fen)
        if not legal_moves:
            print("  [失败] 当前方无合法走法（对局结束）")
            break
        print(f"  合法走法数: {len(legal_moves)}")

        deadline = time.monotonic() + args.timeout
        move = None
        last_error = ""
        for attempt in range(1, 4):
            try:
                raw = request_move(
                    provider["baseUrl"], provider["apiKey"], provider["model"],
                    fen, turn, move_history, legal_moves,
                    last_error=last_error, timeout=max(1.0, deadline - time.monotonic()),
                    max_retries=1,
                )
            except OpenAICompatibleError as e:
                print(f"  [请求失败] {e}")
                stats["failed_requests"] += 1
                break

            result = parse_ai_response(raw)
            if not result.get("ok"):
                print(f"  [解析失败] raw={raw!r}")
                stats["illegal"] += 1
                stats["retries"] += 1
                illegal_moves.append((ply, turn, raw, "parse_failed"))
                last_error = "上一步回复无法解析出合法 UCI 走法"
                continue

            move = result["move"]
            if move not in legal_moves:
                print(f"  AI 走法: {move}  ✗ 不在合法列表中")
                stats["illegal"] += 1
                stats["retries"] += 1
                illegal_moves.append((ply, turn, move, "not_in_legal_list"))
                last_error = move
                move = None
                continue

            legal, new_fen, reason = validate_move(args.validator, fen, move)
            if legal and new_fen:
                print(f"  AI 走法: {move}  ✓ 合法")
                stats["legal"] += 1
                fen = new_fen
                move_history.append(move)
                break
            else:
                print(f"  AI 走法: {move}  ✗ 非法 ({reason})")
                stats["illegal"] += 1
                stats["retries"] += 1
                illegal_moves.append((ply, turn, move, reason))
                last_error = move
                move = None
        else:
            print("  [失败] 3 次重试后仍无合法走法，对局终止")
            break

        if move is None:
            print("  [失败] 无法获得合法走法，对局终止")
            break

    print("\n" + "=" * 60)
    print("测试结果统计：")
    print(f"  合法走法: {stats['legal']}")
    print(f"  非法走法: {stats['illegal']}")
    print(f"  重试次数: {stats['retries']}")
    print(f"  请求失败: {stats['failed_requests']}")
    if illegal_moves:
        print("\n非法走法明细：")
        for ply, turn, move, reason in illegal_moves:
            print(f"  第{ply}步({turn}): {move!r} -> {reason}")
    print(f"\n最终 FEN: {fen}")
    print(f"走法历史: {' '.join(move_history)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
