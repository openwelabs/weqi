"""AI 回复解析器。

职责：从 AI 的原始回复中提取一个标准 UCI 走法（如 e2e4、e7e8q），
以及一句可选的聊天内容（message）。

支持两种回复格式：
1. JSON：{"move": "e7e5", "message": "哈哈，你这一步有点东西。"}
2. 纯文本：只包含一个 UCI 走法（如 e2e4），此时 message 为空。

只做文本清理与提取，不判断走法是否合法（合法性由 C++ 负责）。
"""

import json
import re

# UCI 走法：4 个字符（如 e2e4），升变时第 5 个字符为棋子字母（q/r/b/n）
_UCI_RE = re.compile(r"^[a-h][1-8][a-h][1-8][qrbn]?$")

# 带连字符的走法：e2-e4、e7-e8q
_HYPHEN_RE = re.compile(r"^[a-h][1-8]-[a-h][1-8][qrbn]?$")

# 从自由文本中提取 UCI 时要求词边界，避免把 "e2e4b because" 误读成升变 e2e4b
_UCI_SNIPPET_RE = re.compile(r"(?<![a-zA-Z0-9])[a-h][1-8][a-h][1-8][qrbn]?(?![a-zA-Z0-9])")
_HYPHEN_SNIPPET_RE = re.compile(
    r"(?<![a-zA-Z0-9])[a-h][1-8]-[a-h][1-8][qrbn]?(?![a-zA-Z0-9])"
)

# 聊天内容长度上限（避免异常长文本进入 UI）
MAX_MESSAGE_LEN = 300


def clean_text(text: str) -> str:
    """清理 AI 回复中的 Markdown、代码块、多余文本。"""
    if not text:
        return ""
    # 去掉代码块围栏
    text = re.sub(r"```[a-zA-Z]*\s*", "", text)
    text = text.replace("```", "")
    # 去掉行内代码反引号
    text = text.replace("`", "")
    # 去掉 Markdown 加粗/斜体标记
    text = re.sub(r"\*\*|\*|__|_", "", text)
    return text.strip()


def _normalize_hyphen(token: str) -> str:
    """把 e2-e4 转成 e2e4。"""
    return token.replace("-", "")


def _valid_uci(token: str) -> bool:
    """校验 UCI 格式，且升变后缀只能出现在升变排（7→8 或 2→1）。"""
    if not _UCI_RE.match(token):
        return False
    if len(token) == 5:
        src_rank, dst_rank = token[1], token[3]
        return (src_rank == "7" and dst_rank == "8") or (src_rank == "2" and dst_rank == "1")
    return True


def extract_uci(text: str) -> str:
    """从清理后的文本中提取第一个合法的 UCI 走法。

    优先匹配严格 UCI（e2e4、e7e8q），其次匹配带连字符形式（e2-e4）。
    返回匹配的 UCI 字符串；找不到返回空字符串。
    """
    if not text:
        return ""
    # 统一转小写，兼容 AI 返回大写走法（如 E7E8Q）
    lowered = text.lower()
    # 1) 优先查找严格 UCI 片段；若第 5 位不是合法升变标记，回退到 4 位走法
    for token in _UCI_SNIPPET_RE.findall(lowered):
        if _valid_uci(token):
            return token
        if len(token) == 5 and _valid_uci(token[:4]):
            return token[:4]
    # 2) 其次查找带连字符形式（e2-e4）
    for token in _HYPHEN_SNIPPET_RE.findall(lowered):
        normalized = _normalize_hyphen(token)
        if _valid_uci(normalized):
            return normalized
    return ""


def _iter_json_objects(text: str):
    """提取文本中所有花括号平衡的 {...} 候选片段（支持字符串内嵌花括号）。"""
    depth = 0
    start = -1
    in_string = False
    escaped = False
    for i, ch in enumerate(text):
        if in_string:
            if escaped:
                escaped = False
            elif ch == "\\":
                escaped = True
            elif ch == '"':
                in_string = False
            continue
        if ch == '"':
            in_string = True
        elif ch == "{":
            if depth == 0:
                start = i
            depth += 1
        elif ch == "}" and depth > 0:
            depth -= 1
            if depth == 0 and start >= 0:
                yield text[start:i + 1]
                start = -1


def _normalize_message(msg: str) -> str:
    """限制聊天内容长度并移除控制字符。"""
    cleaned = "".join(ch for ch in msg if ch >= " " or ch in "\n\t")
    return cleaned.strip()[:MAX_MESSAGE_LEN]


def _extract_message(text: str) -> str:
    """从清理后的文本中提取一句聊天内容。

    去掉走法片段与 JSON 残留，返回一句简短的自然语言内容。
    找不到则返回空字符串。
    """
    if not text:
        return ""
    # 去掉 UCI 走法片段（忽略大小写，兼容 E2E4）
    cleaned = re.sub(r"(?<![a-zA-Z0-9])[a-hA-H][1-8]-?[a-hA-H][1-8][qrbnQRBN]?(?![a-zA-Z0-9])",
                     "", text, flags=re.IGNORECASE)
    # 仅当文本含 JSON 残留时才清理键名与符号，避免破坏自然语言
    if "{" in cleaned or '"' in cleaned:
        cleaned = cleaned.replace("{", "").replace("}", "").replace('"', "")
        cleaned = re.sub(r"\b(move|message)\b", "", cleaned, flags=re.IGNORECASE)
        cleaned = cleaned.replace(":", "")
    cleaned = cleaned.strip(" ,。.!！?？;；")
    return _normalize_message(cleaned)


def parse_ai_response(raw: str) -> dict:
    """解析 AI 原始回复，返回标准响应。

    成功：{"ok": true, "move": "e2e4", "message": "..."}
    失败：{"ok": false, "error": "invalid_ai_response"}

    优先尝试解析 JSON（{"move": "...", "message": "..."}）；
    若 AI 只返回纯 UCI 走法，则 message 为空字符串。
    """
    if not raw:
        return {"ok": False, "error": "invalid_ai_response"}

    cleaned = clean_text(raw)

    # 1) 尝试解析 JSON 格式（可能被解释文本包裹，先找 {...} 片段）
    move = ""
    message = ""
    thinking = ""
    json_parsed = False
    json_candidates = []
    # 直接整体解析
    try:
        obj = json.loads(cleaned)
        if isinstance(obj, dict):
            json_candidates.append(obj)
    except (ValueError, TypeError):
        pass
    # 从文本中提取花括号平衡的 {...} 片段再解析
    for snippet in _iter_json_objects(cleaned):
        try:
            obj = json.loads(snippet)
            if isinstance(obj, dict):
                json_candidates.append(obj)
        except (ValueError, TypeError):
            continue
    for obj in json_candidates:
        cand_move = obj.get("move")
        if not isinstance(cand_move, str):
            continue
        cand_move = cand_move.strip().lower()
        if _HYPHEN_RE.match(cand_move):
            cand_move = _normalize_hyphen(cand_move)
        if not _valid_uci(cand_move):
            continue
        json_parsed = True
        move = cand_move
        raw_msg = obj.get("message")
        message = _normalize_message(raw_msg.strip()) if isinstance(raw_msg, str) else ""
        raw_thinking = obj.get("thinking")
        thinking = _normalize_message(raw_thinking.strip()) if isinstance(raw_thinking, str) else ""
        break

    # 2) 若 JSON 解析失败或缺少 move，回退到纯文本提取
    if not move:
        move = extract_uci(cleaned)
        if not json_parsed:
            message = _extract_message(cleaned)

    if move:
        result = {"ok": True, "move": move, "message": message}
        if thinking:
            result["thinking"] = thinking
        return result
    return {"ok": False, "error": "invalid_ai_response"}
