"""parser 单元测试。"""
import sys
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from parser import parse_ai_response, extract_uci, _extract_message


def check(name, raw, expected_move):
    result = parse_ai_response(raw)
    if expected_move is None:
        assert result["ok"] is False, f"{name}: 应失败，实际 {result}"
        print(f"PASS {name}: 正确拒绝")
    else:
        assert result["ok"] is True and result["move"] == expected_move, \
            f"{name}: 期望 {expected_move}，实际 {result}"
        print(f"PASS {name}: {result['move']}")


def check_json(name, raw, expected_move, expected_message):
    result = parse_ai_response(raw)
    assert result["ok"] is True, f"{name}: 应成功，实际 {result}"
    assert result["move"] == expected_move, f"{name}: move 期望 {expected_move}，实际 {result}"
    assert result.get("message", "") == expected_message, \
        f"{name}: message 期望 {expected_message!r}，实际 {result.get('message')!r}"
    print(f"PASS {name}: move={result['move']} message={result['message']!r}")


def main():
    check("纯UCI", "e2e4", "e2e4")
    check("代码块", "```\ne2e4\n```", "e2e4")
    check("带语言代码块", "```python\ne2e4\n```", "e2e4")
    check("带解释", "I would play **e2e4** because it controls the center.", "e2e4")
    check("带解释2", "The best move is e7e5. Let me explain why...", "e7e5")
    check("多个走法取第一个", "e2e4 g1f3", "e2e4")
    check("升变", "e7e8q", "e7e8q")
    check("升变大写", "E7E8Q", "e7e8q")
    check("带连字符", "e2-e4", "e2e4")
    check("带连字符升变", "e7-e8q", "e7e8q")
    check("带连字符+解释", "I recommend e2-e4 here.", "e2e4")
    check("无走法", "no valid move here", None)
    check("空串", "", None)
    check("非法走法", "z9z9", None)
    check("自然语言", "I think white is winning", None)
    check("词边界防误判升变", "I recommend e2e4b because...", "e2e4")
    check("非法升变后缀", "e7e8x", None)

    check_json("JSON完整", '{"move": "e7e5", "message": "哈哈，你这一步有点东西。"}', "e7e5", "哈哈，你这一步有点东西。")
    check_json("JSON无message", '{"move": "e2e4"}', "e2e4", "")
    check_json("JSON带代码块", '```json\n{"move": "g1f3", "message": "将军！"}\n```', "g1f3", "将军！")
    check_json("JSON升变", '{"move": "e7e8q", "message": "升变！"}', "e7e8q", "升变！")
    check_json("JSON带解释前缀", '我选择 e2e4。{"move": "e2e4", "message": "走这里"}', "e2e4", "走这里")
    check_json("JSON大写UCI归一", '{"move": "E7E8Q", "message": "ok"}', "e7e8q", "ok")
    check_json("JSON非字符串message", '{"move": "e2e4", "message": null}', "e2e4", "")
    check_json("JSON花括号嵌套message", '我走：{"move": "e2e4", "message": "a}b"}', "e2e4", "a}b")
    check_json("思路句子+JSON", '我先控制中心。\n{"move": "e2e4", "message": "好棋"}', "e2e4", "好棋")
    result = parse_ai_response('{"thinking": "先控制中心。", "move": "e2e4", "message": "好棋"}')
    assert result["ok"] and result["move"] == "e2e4" and result["thinking"] == "先控制中心。", result

    assert parse_ai_response('{"move": null, "message": "hello"}')["ok"] is False
    assert parse_ai_response('{"move": 1234, "message": "hello"}')["ok"] is False
    assert "your knight" in _extract_message("Move your knight")
    assert extract_uci("E2E4") == "e2e4"
    print("\n全部通过")


if __name__ == "__main__":
    main()
