"""国际化（i18n）AI 语言测试。

覆盖 AI 聊天内容跟随当前界面语言的行为：
  - 测试 10：AI 聊天使用当前界面语言（_build_prompt 按语言生成）
  - 测试 11：AI vs AI 双方使用同一界面语言
  - 测试 3：不支持的系统语言回退到 English

这些测试不发起真实网络请求，只验证 Prompt 构造逻辑。
"""
import sys
import os
import time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from providers.openai_compatible import (_build_prompt, _LANG_PROMPTS,
                                          detect_language,
                                          _extract_message_from_raw,
                                          normalize_api_url, fen_to_ascii,
                                          request_move, _call_api_stream,
                                          fetch_models, OpenAICompatibleError)

FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
LEGAL = ["a2a3", "a2a4", "b2b3", "b2b4", "c2c3", "c2c4", "d2d3", "d2d4",
         "e2e3", "e2e4", "f2f3", "f2f4", "g2g3", "g2g4", "h2h3", "h2h4",
         "b1a3", "b1c3", "g1f3", "g1h3"]


def check(name, cond, detail=""):
    assert cond, f"{name}: 失败 {detail}"
    print(f"PASS {name}")


# ---- 测试 10：AI 聊天使用当前界面语言 ----
def test_ai_chat_uses_ui_language():
    # 每种受支持语言都应生成对应语言的 Prompt
    for lang in _LANG_PROMPTS:
        prompt = _build_prompt(FEN, "white", [], LEGAL, "", lang)
        # 系统指令应使用该语言
        check(f"chat_lang_{lang}_system",
              _LANG_PROMPTS[lang]["system"] in prompt,
              f"语言 {lang} 的 system 文案未出现在 prompt 中")
        # 回合名应使用该语言
        turn_name = _LANG_PROMPTS[lang]["turn"][0]
        check(f"chat_lang_{lang}_turn",
              turn_name in prompt,
              f"语言 {lang} 的回合名 {turn_name} 未出现在 prompt 中")
        # 吐槽指令应使用该语言
        check(f"chat_lang_{lang}_chat",
              _LANG_PROMPTS[lang]["chat"] in prompt,
              f"语言 {lang} 的 chat 文案未出现在 prompt 中")
        # 应要求模型先输出一句简短思路，便于实时显示思考过程
        check(f"chat_lang_{lang}_thinking",
              _LANG_PROMPTS[lang]["thinking_req"] in prompt,
              f"语言 {lang} 的 thinking_req 未出现在 prompt 中")


# ---- 测试 11：AI vs AI 双方使用同一界面语言 ----
def test_both_ais_same_language():
    # 白方与黑方使用同一界面语言时，生成的 Prompt 语言一致
    for lang in _LANG_PROMPTS:
        white_prompt = _build_prompt(FEN, "white", [], LEGAL, "", lang)
        black_prompt = _build_prompt(FEN, "black", [], LEGAL, "", lang)
        # 双方都包含该语言的系统指令
        check(f"both_ai_{lang}_white",
              _LANG_PROMPTS[lang]["system"] in white_prompt)
        check(f"both_ai_{lang}_black",
              _LANG_PROMPTS[lang]["system"] in black_prompt)
        # 白方回合名 = 该语言的白，黑方回合名 = 该语言的黑
        check(f"both_ai_{lang}_turn_names",
              _LANG_PROMPTS[lang]["turn"][0] in white_prompt
              and _LANG_PROMPTS[lang]["turn"][1] in black_prompt)


# ---- 测试 3：不支持的系统语言回退到 English ----
def test_unsupported_language_falls_back_to_english():
    # 不支持的代码（如 fr、de、pt）应回退到 en 文案
    for bad in ["fr", "de", "pt", "ru", "xx-YY", ""]:
        prompt = _build_prompt(FEN, "white", [], LEGAL, "", bad)
        check(f"fallback_{bad or 'empty'}_system",
              _LANG_PROMPTS["en"]["system"] in prompt,
              f"语言 {bad!r} 未回退到英文 system 文案")
        check(f"fallback_{bad or 'empty'}_turn",
              _LANG_PROMPTS["en"]["turn"][0] in prompt,
              f"语言 {bad!r} 未回退到英文回合名")


# ---- 测试 12：语言检测 detect_language ----
def test_detect_language():
    # 韩语
    check("detect_ko", detect_language("하하, 네 그 수 좀 있네.") == "ko")
    # 简体中文
    check("detect_zh_cn", detect_language("哈哈，你这一步有点东西。") == "zh-CN")
    # 繁体中文
    check("detect_zh_tw", detect_language("哈哈，你這一步有點東西。") == "zh-TW")
    # 日语
    check("detect_ja", detect_language("はは、その手はなかなかだな。") == "ja")
    # 西班牙语
    check("detect_es", detect_language("¡Ja! Tu caballo está perdido.") == "es")
    # 乌克兰语
    check("detect_uk", detect_language("Ха! Твій кінь готовий!") == "uk")
    # 英语
    check("detect_en", detect_language("Ha, that move of yours is something.") == "en")
    # 空文本回退 en
    check("detect_empty", detect_language("") == "en")


# ---- 测试 13：从原始回复提取 message ----
def test_extract_message_from_raw():
    # JSON 格式
    check("extract_json",
          _extract_message_from_raw('{"move": "e7e5", "message": "하하, 네 그 수 좀 있네."}')
          == "하하, 네 그 수 좀 있네.")
    # 纯文本（剥离走法）
    check("extract_plain",
          _extract_message_from_raw("e7e5 하하, 네 그 수 좀 있네.") == "하하, 네 그 수 좀 있네")
    # 空文本
    check("extract_empty", _extract_message_from_raw("") == "")
    check("extract_content_null", _extract_message_from_raw(None) == "")
    check("extract_upper_uci", _extract_message_from_raw("E2E4 好棋") == "好棋")

    # _call_api 应能处理 content 为数组（部分 OpenAI 兼容端点）以及 content 为 null
    import providers.openai_compatible as mod
    original_opener = mod._OPEN_OPENER
    try:
        class _DummyResp:
            def __init__(self, body: bytes):
                self._body = body
            def read(self, _n=-1):
                return self._body
            def __enter__(self):
                return self
            def __exit__(self, *args):
                return False

        for content, expected in (
            ([{"type": "text", "text": '{"move": "e2e4", "message": "好棋"}'}],
             '{"move": "e2e4", "message": "好棋"}'),
            (None, ""),
        ):
            import json
            body = json.dumps({"choices": [{"message": {"content": content}}]}).encode("utf-8")
            mod._OPEN_OPENER = type("Opener", (), {"open": lambda self, req, timeout: _DummyResp(body)})()
            got = mod._call_api("https://api.example.com/v1/chat/completions", "k", {}, 1.0)
            check(f"call_api_content_{type(content).__name__}", got == expected, repr(got))
    finally:
        mod._OPEN_OPENER = original_opener


def test_security_and_protocol():
    check("url_https", normalize_api_url("https://api.example.com/v1/")
          == "https://api.example.com/v1/chat/completions")
    check("url_local_http", normalize_api_url("http://127.0.0.1:11434/v1")
          == "http://127.0.0.1:11434/v1/chat/completions")
    for bad in ("http://api.example.com/v1", "file:///etc/passwd",
                "data:text/plain,hello", "https://api.example.com/v1?key=x"):
        try:
            normalize_api_url(bad)
            check(f"url_reject_{bad}", False, "应拒绝")
        except OpenAICompatibleError:
            check(f"url_reject_{bad}", True)
    try:
        fen_to_ascii("rnbqkbnr/pppp²ppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1")
        check("fen_unicode_digits", False)
    except ValueError:
        check("fen_unicode_digits", True)
    check("detect_ru_not_uk", detect_language("Привет, как дела?") == "ru")
    check("detect_fr_not_es", detect_language("Très bien, mon ami!") != "es")

    # 不支持的语言应回退英文 prompt，并只发一次请求（避免必然的 3 次重试）
    calls = []
    import providers.openai_compatible as mod
    original = mod._call_api
    try:
        mod._call_api = lambda url, api_key, payload, timeout: (
            calls.append(payload) or '{"move": "e2e4", "message": "Good move!"}')
        out = request_move("https://api.example.com/v1", "k", "m", FEN, "white",
                           [], LEGAL, language="fr", timeout=30.0, max_retries=3)
        check("unsupported_lang_no_retry", len(calls) == 1 and '"e2e4"' in out)
        check("unsupported_lang_english_prompt", "You are a chess engine" in calls[0]["messages"][0]["content"])
    finally:
        mod._call_api = original


def test_streaming_sse():
    import json
    import threading
    from http.server import BaseHTTPRequestHandler, HTTPServer

    class StreamHandler(BaseHTTPRequestHandler):
        def do_POST(self):
            n = int(self.headers.get("Content-Length", 0))
            self.rfile.read(n)
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream")
            self.end_headers()
            for chunk in ("让我看看局面…", "e2", "e4 不错", '{"move": "e2e4", "message": "好棋"}'):
                data = json.dumps({"choices": [{"delta": {"content": chunk}}]},
                                  ensure_ascii=False).encode("utf-8")
                self.wfile.write(b"data: " + data + b"\n\n")
                self.wfile.flush()
            self.wfile.write(b"data: [DONE]\n\n")
            self.wfile.flush()

        def log_message(self, *args):
            pass

    srv = HTTPServer(("127.0.0.1", 0), StreamHandler)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    try:
        seen = []
        out = _call_api_stream(
            "http://127.0.0.1:%d/v1/chat/completions" % srv.server_port,
            "k", {"model": "m", "messages": []}, 5.0, seen.append)
        check("sse_progress_chunks", len(seen) == 4, repr(seen))
        check("sse_content", out == "让我看看局面…e2e4 不错{\"move\": \"e2e4\", \"message\": \"好棋\"}", repr(out))
    finally:
        srv.shutdown()


def test_fetch_models():
    import json
    import threading
    from http.server import BaseHTTPRequestHandler, HTTPServer

    class ModelsHandler(BaseHTTPRequestHandler):
        def do_GET(self):
            if self.path != "/v1/models":
                self.send_error(404)
                return
            body = json.dumps({"data": [{"id": "m1"}, {"id": "m2"}, {"id": "m1"}]}).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *args):
            pass

    srv = HTTPServer(("127.0.0.1", 0), ModelsHandler)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    try:
        models = fetch_models("http://127.0.0.1:%d/v1" % srv.server_port, "dummy", timeout=5.0)
        check("fetch_models_list", models == ["m1", "m2"], repr(models))
    finally:
        srv.shutdown()
    try:
        fetch_models("file:///etc/passwd", "dummy", timeout=5.0)
        check("fetch_models_reject_unsafe_url", False)
    except OpenAICompatibleError:
        check("fetch_models_reject_unsafe_url", True)


def test_relay_stream_503_fallback():
    import json
    import threading
    from http.server import BaseHTTPRequestHandler, HTTPServer

    class RelayHandler(BaseHTTPRequestHandler):
        def do_POST(self):
            n = int(self.headers.get("Content-Length", 0))
            body = self.rfile.read(n).decode("utf-8")
            if '"stream": true' in body:
                self.send_response(503)
                self.send_header("Content-Length", "0")
                self.end_headers()
                return
            content = json.dumps({"thinking": "直接给出答案。", "move": "e2e4", "message": "走中心。"})
            resp = json.dumps({"choices": [{"message": {"content": content}}]}).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(resp)))
            self.end_headers()
            self.wfile.write(resp)

        def log_message(self, *args):
            pass

    srv = HTTPServer(("127.0.0.1", 0), RelayHandler)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    try:
        seen = []
        raw = request_move(
            "http://127.0.0.1:%d/v1" % srv.server_port, "dummy", "m",
            "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
            "white", [], ["e2e4"], language="zh-CN", timeout=10.0,
            max_retries=1, deadline=time.monotonic() + 10.0, on_progress=seen.append)
        check("relay_503_fallback_result", '"move": "e2e4"' in raw, repr(raw))
        check("relay_503_fallback_notice", "非流式" in "".join(seen), repr(seen))
    finally:
        srv.shutdown()


def test_fetch_models_pagination():
    import json
    import threading
    from http.server import BaseHTTPRequestHandler, HTTPServer

    class PagedModelsHandler(BaseHTTPRequestHandler):
        def do_GET(self):
            if "last_id=m2" in self.path:
                resp = json.dumps({"data": [{"id": "m3"}, {"id": "m4"}, {"id": "m5"}]}).encode()
            else:
                resp = json.dumps({"data": [{"id": "m1"}, {"id": "m2"}],
                                   "has_more": True, "last_id": "m2"}).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(resp)))
            self.end_headers()
            self.wfile.write(resp)

        def log_message(self, *args):
            pass

    srv = HTTPServer(("127.0.0.1", 0), PagedModelsHandler)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    try:
        models = fetch_models("http://127.0.0.1:%d/v1" % srv.server_port, "dummy", timeout=5.0)
        check("fetch_models_all_pages", models == ["m1", "m2", "m3", "m4", "m5"], repr(models))
    finally:
        srv.shutdown()


def test_gpt_speed_only_for_gpt():
    import json
    import threading
    from http.server import BaseHTTPRequestHandler, HTTPServer

    captured = []

    class CaptureHandler(BaseHTTPRequestHandler):
        def do_POST(self):
            n = int(self.headers.get("Content-Length", 0))
            captured.append(json.loads(self.rfile.read(n).decode("utf-8")))
            content = json.dumps({"thinking": "好的。", "move": "e2e4", "message": "好手。"})
            resp = json.dumps({"choices": [{"message": {"content": content}}]}).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(resp)))
            self.end_headers()
            self.wfile.write(resp)

        def log_message(self, *args):
            pass

    srv = HTTPServer(("127.0.0.1", 0), CaptureHandler)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    base = "http://127.0.0.1:%d/v1" % srv.server_port
    fen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
    try:
        request_move(base, "dummy", "gpt-4o-mini", fen, "white", [], ["e2e4"],
                     language="zh-CN", timeout=10.0, max_retries=1,
                     deadline=time.monotonic() + 10.0, on_progress=lambda s: None,
                     gpt_speed="fast")
        request_move(base, "dummy", "deepseek-chat", fen, "white", [], ["e2e4"],
                     language="zh-CN", timeout=10.0, max_retries=1,
                     deadline=time.monotonic() + 10.0, on_progress=lambda s: None,
                     gpt_speed="fast")
        check("gpt_speed_fast_max_tokens", captured[0].get("max_tokens") == 64, repr(captured[0]))
        check("gpt_speed_no_effort_on_gpt4o", "reasoning_effort" not in captured[0], repr(captured[0]))
        check("gpt_speed_ignored_for_non_gpt", captured[1].get("max_tokens") == 512, repr(captured[1]))
    finally:
        srv.shutdown()


def test_fast_mode_single_request():
    import json
    import threading
    from http.server import BaseHTTPRequestHandler, HTTPServer

    counts = {"fast": 0, "normal": 0}

    class SlowHandler(BaseHTTPRequestHandler):
        def do_POST(self):
            n = int(self.headers.get("Content-Length", 0))
            body = json.loads(self.rfile.read(n).decode("utf-8"))
            fast = "reasoning_effort" in body
            counts["fast" if fast else "normal"] += 1
            content = json.dumps({"thinking": "Thinking.", "move": "e2e4", "message": "Good move."})
            resp = json.dumps({"choices": [{"message": {"content": content}}]}).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(resp)))
            self.end_headers()
            self.wfile.write(resp)

        def log_message(self, *args):
            pass

    srv = HTTPServer(("127.0.0.1", 0), SlowHandler)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    base = "http://127.0.0.1:%d/v1" % srv.server_port
    fen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
    try:
        seen = []
        request_move(base, "dummy", "o4-mini", fen, "white", [], ["e2e4"],
                     language="zh-CN", timeout=43.0, max_retries=1,
                     deadline=time.monotonic() + 43.0, on_progress=seen.append,
                     gpt_speed="fast")
    finally:
        srv.shutdown()
    # 快速模式语言不重试：仅 1 次请求，即使返回英文消息
    check("fast_mode_single_http_request", counts["fast"] == 1, repr(counts))


if __name__ == "__main__":
    test_ai_chat_uses_ui_language()
    test_both_ais_same_language()
    test_unsupported_language_falls_back_to_english()
    test_detect_language()
    test_extract_message_from_raw()
    test_security_and_protocol()
    test_streaming_sse()
    test_fetch_models()
    test_relay_stream_503_fallback()
    test_fetch_models_pagination()
    test_gpt_speed_only_for_gpt()
    test_fast_mode_single_request()
    print("ALL PASS")
