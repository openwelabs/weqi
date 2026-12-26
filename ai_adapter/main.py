#!/usr/bin/env python3
"""Weqi AI Adapter 入口。

C++ 通过 QProcess 启动本脚本，从 stdin 读取 JSON 请求，
调用第三方 AI API，解析出 UCI 走法，将结果以 JSON 写入 stdout。

请求格式（stdin）：
{
    "action": "get_ai_move",
    "provider": {"base_url": "...", "api_key": "...", "model": "..."},
    "game": {"fen": "...", "turn": "white|black", "move_history": [...],
             "legal_moves": [...], "language": "zh-CN", "timeout_ms": 60000}
}

响应格式（stdout）：
成功：{"ok": true, "move": "e2e4", "message": "..."}
失败：{"ok": false, "error": "..."}

本脚本只负责 AI 通信与走法提取，不判断走法合法性（由 C++ 负责）。
"""

import json
import os
import sys
import time

from parser import parse_ai_response
from providers.openai_compatible import request_move, fetch_models, OpenAICompatibleError

# 调试日志默认关闭；仅在设置 WEQI_AI_DEBUG=1 时写入用户数据目录，
# 使用 O_NOFOLLOW + 0600 避免 /tmp 符号链接攻击与隐私泄露。
_MAX_LOG_BYTES = 1024 * 1024
_MAX_LINE_BYTES = 65536


def _debug_log_path() -> str:
    base = os.environ.get("XDG_DATA_HOME") or os.path.expanduser("~/.local/share")
    return os.path.join(base, "Weqi", "ai_debug.log")


def _log_debug(model: str, fen: str, turn: str, history: list, raw: str,
               result: dict, api_key: str) -> None:
    if os.environ.get("WEQI_AI_DEBUG") != "1":
        return
    try:
        path = _debug_log_path()
        os.makedirs(os.path.dirname(path), exist_ok=True)
        if os.path.exists(path) and os.path.getsize(path) > _MAX_LOG_BYTES:
            return
        flags = os.O_WRONLY | os.O_CREAT | os.O_APPEND | getattr(os, "O_NOFOLLOW", 0)
        fd = os.open(path, flags, 0o600)
        safe_raw = raw.replace(api_key, "[REDACTED]") if api_key else raw
        with os.fdopen(fd, "a", encoding="utf-8") as f:
            f.write("=== model=%s turn=%s ===\n" % (model, turn))
            f.write("fen: %s\n" % fen)
            f.write("history: %s\n" % " ".join(history))
            f.write("raw: %r\n" % safe_raw)
            f.write("result: %s\n" % json.dumps(result, ensure_ascii=False))
            f.write("\n")
    except Exception:
        pass


def _read_request() -> dict:
    """从 stdin 读取一行 JSON 请求，并校验顶层结构。"""
    line = sys.stdin.readline(_MAX_LINE_BYTES)
    if not line:
        raise ValueError("stdin 无输入")
    obj = json.loads(line)
    if not isinstance(obj, dict):
        raise ValueError("请求顶层必须为 JSON 对象")
    return obj


def _string_list(value, name: str, max_items: int = 200) -> list:
    """校验字符串列表字段，防止类型错误污染 prompt。"""
    if value is None:
        return []
    if not isinstance(value, list) or len(value) > max_items:
        raise ValueError(f"{name} 必须为字符串列表")
    for item in value:
        if not isinstance(item, str):
            raise ValueError(f"{name} 必须为字符串列表")
    return value


def _write_response(obj: dict) -> None:
    """将 JSON 响应写入 stdout 并刷新。"""
    sys.stdout.write(json.dumps(obj, ensure_ascii=False))
    sys.stdout.write("\n")
    sys.stdout.flush()


def _emit_progress(text: str) -> None:
    """实时输出一行 NDJSON 思考片段，C++ 端逐行读取并刷新界面。"""
    if not text:
        return
    # 去除控制字符并限制片段长度，避免异常输出污染协议或界面
    clean = "".join(ch for ch in text if ch >= " " or ch in "\n\t")[:300]
    if clean:
        _write_response({"event": "thinking", "text": clean})


def main() -> int:
    try:
        req = _read_request()
    except Exception as e:
        _write_response({"ok": False, "error": f"invalid_request: {e}"})
        return 1

    action = req.get("action")
    if action == "list_models":
        provider = req.get("provider")
        if not isinstance(provider, dict):
            _write_response({"ok": False, "error": "invalid_request: provider 缺失或类型错误"})
            return 1
        base_url = provider.get("base_url", "")
        api_key = provider.get("api_key", "")
        if not isinstance(base_url, str) or not isinstance(api_key, str):
            _write_response({"ok": False, "error": "invalid_request: base_url/api_key 必须为字符串"})
            return 1
        try:
            models = fetch_models(base_url, api_key, timeout=15.0)
        except Exception as e:
            _write_response({"ok": False, "error": str(e)})
            return 1
        _write_response({"ok": True, "models": models})
        return 0

    if action != "get_ai_move":
        _write_response({"ok": False, "error": f"unknown_action: {action}"})
        return 1

    provider = req.get("provider")
    game = req.get("game")
    if not isinstance(provider, dict) or not isinstance(game, dict):
        _write_response({"ok": False, "error": "invalid_request: provider/game 缺失或类型错误"})
        return 1

    base_url = provider.get("base_url", "")
    api_key = provider.get("api_key", "")
    model = provider.get("model", "")
    fen = game.get("fen", "")
    turn = game.get("turn", "white")
    language = game.get("language", "en") or "en"
    last_error = game.get("last_error", "") or ""
    timeout_ms = game.get("timeout_ms", 60000)
    gpt_speed = game.get("gpt_speed", "")

    for name, value in (("base_url", base_url), ("api_key", api_key),
                        ("model", model), ("fen", fen), ("turn", turn),
                        ("language", language), ("last_error", last_error)):
        if not isinstance(value, str):
            _write_response({"ok": False, "error": f"invalid_request: {name} 必须为字符串"})
            return 1
    if not isinstance(timeout_ms, (int, float)) or timeout_ms <= 0:
        timeout_ms = 60000

    try:
        move_history = _string_list(game.get("move_history", []), "move_history")
        legal_moves = _string_list(game.get("legal_moves", []), "legal_moves")
    except ValueError as e:
        _write_response({"ok": False, "error": f"invalid_request: {e}"})
        return 1

    if not fen:
        _write_response({"ok": False, "error": "missing_fen"})
        return 1

    # 总预算与 C++ AIManager 超时保持一致，预留收尾时间；
    # 纠错请求（last_error 非空）只发一次，避免在修正走法时叠加语言重试导致长时间等待。
    budget = min(45.0, max(1.0, float(timeout_ms) / 1000.0 - 2.0))
    # 快速模式只发一次请求，把整个预算给单次调用，避免语言校验重试把时限劈成两半
    if last_error or budget < 20.0 or gpt_speed == "fast":
        max_retries = 1
    else:
        max_retries = 2
    per_attempt_timeout = budget / max_retries
    deadline = time.monotonic() + budget

    progress_chunks = []

    def _on_progress(text: str) -> None:
        progress_chunks.append(text)
        _emit_progress(text)

    # 请求发起即输出一条状态，确保界面不会出现空白等待
    _emit_progress("正在请求 AI 分析局面…")

    try:
        raw = request_move(base_url, api_key, model, fen, turn, move_history,
                           legal_moves, last_error=last_error, language=language,
                           timeout=per_attempt_timeout, max_retries=max_retries,
                           deadline=deadline, on_progress=_on_progress,
                           gpt_speed=gpt_speed if isinstance(gpt_speed, str) else "")
    except OpenAICompatibleError as e:
        _write_response({"ok": False, "error": str(e)})
        return 1
    except Exception as e:
        _write_response({"ok": False, "error": f"adapter_error: {e}"})
        return 1

    # 解析 AI 回复，提取 UCI 走法
    try:
        result = parse_ai_response(raw)
    except Exception:
        result = {"ok": False, "error": "invalid_ai_response"}
    # 无论流式还是非流式，都把 JSON 中的 thinking 思路作为进度输出；
    # 若服务端未遵循 thinking 字段，则回退输出 JSON 前的说明文字。
    if result.get("ok"):
        thinking = result.get("thinking", "")
        if thinking:
            _emit_progress(thinking)
        elif len(progress_chunks) <= 1:
            prefix = raw.split("{", 1)[0].strip()
            if prefix:
                _emit_progress(prefix)
    _log_debug(model, fen, turn, move_history, raw, result, api_key)
    _write_response(result)
    return 0 if result.get("ok") else 1


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception:
        # 兜底：任何未捕获异常都输出 JSON 错误，避免 C++ 解析失败
        _write_response({"ok": False, "error": "adapter_crash"})
        sys.exit(1)
