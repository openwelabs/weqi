"""OpenAI-compatible API 提供商。

通过标准 OpenAI Chat Completions 接口调用第三方 AI。
只负责构造请求、调用 API、返回原始文本回复。
"""

import json
import re
import time
import urllib.parse
import urllib.request
import urllib.error


class OpenAICompatibleError(Exception):
    """调用 OpenAI-compatible API 时发生的错误。"""


class _NoRedirectHandler(urllib.request.HTTPRedirectHandler):
    """禁止重定向，避免 Authorization 头被复制到其他主机导致 API Key 泄露。"""

    def redirect_request(self, req, fp, code, msg, headers, newurl):
        raise OpenAICompatibleError("API 重定向被拒绝（请检查 Base URL）")


_OPEN_OPENER = urllib.request.build_opener(_NoRedirectHandler)

# 单次响应体读取上限（字节），防止慢速滴流响应无限占用连接
MAX_RESPONSE_BYTES = 65536


def normalize_api_url(base_url: str) -> str:
    """校验并规范化 OpenAI-compatible API 地址。

    - 仅允许 https；http 仅允许本机回环地址（便于本地模型）。
    - 拒绝 file/data 等非 HTTP scheme、查询串与片段。
    """
    base = (base_url or "").strip().rstrip("/")
    if not base:
        raise OpenAICompatibleError("provider 配置不完整（base_url 缺失）")
    parsed = urllib.parse.urlsplit(base)
    host = (parsed.hostname or "").lower()
    if parsed.scheme == "https":
        pass
    elif parsed.scheme == "http" and host in ("localhost", "127.0.0.1", "::1"):
        pass
    else:
        raise OpenAICompatibleError("不支持的 API 地址（仅允许 https 或本机 http）")
    if parsed.query or parsed.fragment or not host:
        raise OpenAICompatibleError("API 地址格式无效（不能包含查询串或片段）")
    if not base.endswith("/chat/completions"):
        base += "/chat/completions"
    return base


# ---- 语言检测 ----
# 依据 Unicode 字符范围判断一段文本的主要语言。
# 用于校验 AI 生成的 message 是否与当前界面语言一致，不一致则重试调教。

# 各语言的特征字符范围（Unicode 码点区间）
_LANG_RANGES = {
    "ko": [(0xAC00, 0xD7AF), (0x1100, 0x11FF), (0x3130, 0x318F)],  # 谚文
    "zh-CN": [(0x4E00, 0x9FFF), (0x3400, 0x4DBF)],  # CJK 统一表意文字（含扩展 A）
    "zh-TW": [(0x4E00, 0x9FFF), (0x3400, 0x4DBF)],
    "ja": [(0x3040, 0x309F), (0x30A0, 0x30FF)],  # 平假名/片假名
    "uk": [(0x0400, 0x04FF)],  # 西里尔字母（需结合乌克兰特有字母区分俄语）
    "en": [(0x0041, 0x005A), (0x0061, 0x007A)],  # 基本拉丁字母
}

# 西语/乌克兰语特有字母（避免法语重音或俄语西里尔字母误判）
_SPANISH_CHARS = set("áéíóúñüÁÉÍÓÚÑÜ¿¡")
_UKRAINIAN_CHARS = set("ІіЇїЄєҐґ")

# 繁体中文特有字符（用于区分 zh-CN / zh-TW）
_TRADITIONAL_CHARS = set("這為與從對說時後會來個過還進種樣點國學現發當")


def _count_in_ranges(text: str, ranges) -> int:
    """统计文本中落在给定 Unicode 区间的字符数。"""
    count = 0
    for ch in text:
        cp = ord(ch)
        for lo, hi in ranges:
            if lo <= cp <= hi:
                count += 1
                break
    return count


def detect_language(text: str) -> str:
    """检测一段文本的主要语言，返回语言代码（zh-CN/zh-TW/en/ja/es/uk/ko）。

    采用"决定性脚本优先"策略：
      1. 谚文/假名/CJK/西里尔等独特脚本一旦出现即判定为该语言；
      2. 拉丁系文本：含重音字符判为 es，否则判为 en。
    空文本或无法判断时返回 "en"。
    """
    if not text:
        return "en"

    # 1) 决定性脚本：出现即判定
    if _count_in_ranges(text, _LANG_RANGES["ko"]) > 0:
        return "ko"
    if _count_in_ranges(text, _LANG_RANGES["ja"]) > 0:
        return "ja"
    if _count_in_ranges(text, _LANG_RANGES["zh-CN"]) > 0:
        # 区分简体/繁体中文：至少 2 个繁体特有字符且占比达标，避免单个字误判触发重试
        cjk_count = _count_in_ranges(text, _LANG_RANGES["zh-CN"])
        trad_count = sum(1 for ch in text if ch in _TRADITIONAL_CHARS)
        return "zh-TW" if trad_count >= 2 and trad_count >= cjk_count * 0.15 else "zh-CN"
    if any(ch in _UKRAINIAN_CHARS for ch in text):
        return "uk"
    if _count_in_ranges(text, _LANG_RANGES["uk"]) > 0:
        return "ru"  # 普通西里尔字母：可能是俄语，不冒充乌克兰语

    # 2) 拉丁系：含西语特有字符 -> es，否则 en
    if any(ch in _SPANISH_CHARS for ch in text):
        return "es"
    return "en"


def fen_to_ascii(fen: str) -> str:
    """把 FEN 转成带坐标的 ASCII 棋盘图，帮助语言模型理解局面。

    白方棋子用大写字母（P N B R Q K），黑方用小写（p n b r q k）。
    棋盘从第 8 行（黑方底线）到第 1 行（白方底线）排列。
    """
    board_part = fen.split(" ")[0]
    rows = board_part.split("/")
    if len(rows) != 8:
        raise ValueError("FEN 行数必须为 8")
    lines = []
    lines.append("   a b c d e f g h")
    for rank, row in enumerate(rows):
        rank_label = 8 - rank
        cells = []
        for ch in row:
            if "1" <= ch <= "8":
                cells.extend(["."] * int(ch))
            elif ch in "pnbrqkPNBRQK":
                cells.append(ch)
            else:
                raise ValueError("FEN 包含非法字符")
        if len(cells) != 8:
            raise ValueError("FEN 每行必须为 8 格")
        lines.append(f"{rank_label}  " + " ".join(cells) + f"  {rank_label}")
    lines.append("   a b c d e f g h")
    return "\n".join(lines)


# 语言代码 -> 该语言下 Prompt 的本地化文案。
# 每个语言条目包含：turn 名称、无历史/无合法走法占位、吐槽指令、示例、JSON 说明。
# 关键：明确告知模型当前界面语言，要求 message 必须用该语言生成。
_LANG_PROMPTS = {
    "zh-CN": {
        "turn": ("白方", "黑方"),
        "none": "(无)",
        "lang_instruction": "你必须用简体中文生成 message。",
        "system": "你是一个国际象棋引擎，只负责输出下一步棋的走法，以及一句符合你性格的简短吐槽。",
        "board": "下面是当前棋盘（大写=白方，小写=黑方，. =空格）：",
        "turn_line": "当前轮到：{turn}（{side}）",
        "history": "已走的棋步：{history}",
        "legal": "当前方（{turn}）所有合法走法如下：",
        "choose": "请从上面的合法走法列表中，选择你认为最好的一步棋。",
        "important": "【重要】你只能从上面列出的合法走法中选择，绝不能输出列表之外的走法。",
        "feedback": "\n【上次你选错了】你上次输出了 {last}，但它不是合法走法。\n请务必从上面的合法走法列表中重新选择一个不同的走法。\n",
        "chat": "同时，根据当前棋局、你刚走的这步棋、以及对手的行动，用一句简短的话吐槽/调侃/阴阳怪气一下（30 个中文字符以内）。",
        "examples": "语气示例（只是示例，不要照抄）：\n“哈哈哈哈！你马炸了！”\n“不是哥们，你这一步认真的？”\n“好好好，这么玩是吧。”\n“完了，你的王要遭罪了。”\n“漂亮，不过你真的确定要这么走？”\n“哈哈，终于让我逮到了。”",
        "chat_req": "要求：必须和当前棋局相关；不要每次用相同句式；不要长篇大论；不要输出思考过程；不要解释分析；不要为了凑字数强行说话。",
        "thinking_req": "在 JSON 的 thinking 字段里用一句简短的话说明你的下一步思路（不要长篇分析，不要 Markdown）。",
        "json": "最后一行必须严格遵循以下 JSON 格式，不要输出其他字段：",
        "json_example": '{"thinking": "我先控制中心。", "move": "e7e5", "message": "哈哈，你这一步有点东西。"}',
        "json_note": "其中 move 是标准 UCI 走法（如 e2e4、g1f3、e1g1、e7e8q），必须从上面的合法走法列表中选择；thinking 是你对这步棋的一句简短思路；message 是你的一句话。",
        "no_extra": "禁止输出 Markdown、代码块、解释、多个候选走法或任何其他字段。",
    },
    "zh-TW": {
        "turn": ("白方", "黑方"),
        "none": "(無)",
        "lang_instruction": "你必須用繁體中文生成 message。",
        "system": "你是一個國際象棋引擎，只負責輸出下一步棋的走法，以及一句符合你性格的簡短吐槽。",
        "board": "下面是當前棋盤（大寫=白方，小寫=黑方，. =空格）：",
        "turn_line": "當前輪到：{turn}（{side}）",
        "history": "已走的棋步：{history}",
        "legal": "當前方（{turn}）所有合法走法如下：",
        "choose": "請從上面的合法走法列表中，選擇你認為最好的一步棋。",
        "important": "【重要】你只能從上面列出的合法走法中選擇，絕不能輸出列表之外的走法。",
        "feedback": "\n【上次你選錯了】你上次輸出了 {last}，但它不是合法走法。\n請務必從上面的合法走法列表中重新選擇一個不同的走法。\n",
        "chat": "同時，根據當前棋局、你剛走的這步棋、以及對手的行動，用一句簡短的話吐槽/調侃/陰陽怪氣一下（30 個中文字元以內）。",
        "examples": "語氣示例（只是示例，不要照抄）：\n“哈哈哈哈！你馬炸了！”\n“不是哥們，你這一步認真的？”\n“好好好，這麼玩是吧。”\n“完了，你的王要遭罪了。”\n“漂亮，不過你真的確定要這麼走？”\n“哈哈，終於讓我逮到了。”",
        "chat_req": "要求：必須和當前棋局相關；不要每次用相同句式；不要長篇大論；不要輸出思考過程；不要解釋分析；不要為了湊字數強行說話。",
        "thinking_req": "在 JSON 的 thinking 欄位裡用一句簡短的話說明你的下一步思路（不要長篇分析，不要 Markdown）。",
        "json": "你的整個回覆必須嚴格遵循以下 JSON 格式，不要輸出任何其他內容：",
        "json_example": '{"thinking": "我先控制中心。", "move": "e7e5", "message": "哈哈，你這一步有點東西。"}',
        "json_note": "其中 move 是標準 UCI 走法（如 e2e4、g1f3、e1g1、e7e8q），必須從上面的合法走法列表中選擇；thinking 是你對這步棋的一句簡短思路；message 是你的一句話。",
        "no_extra": "禁止輸出 Markdown、程式碼區塊、解釋、多個候選走法或任何其他欄位。",
    },
    "en": {
        "turn": ("White", "Black"),
        "none": "(none)",
        "lang_instruction": "You MUST generate the message in English.",
        "system": "You are a chess engine. Your only job is to output the next move and one short, in-character quip.",
        "board": "Here is the current board (uppercase=White, lowercase=Black, .=empty):",
        "turn_line": "Turn: {turn} ({side})",
        "history": "Moves played: {history}",
        "legal": "All legal moves for {turn}:",
        "choose": "Pick the move you think is best from the legal move list above.",
        "important": "[IMPORTANT] You may ONLY choose from the legal moves listed above. Never output a move outside that list.",
        "feedback": "\n[You were wrong last time] You previously output {last}, which is not a legal move.\nPlease choose a different move from the legal move list above.\n",
        "chat": "Also, based on the current position, the move you just made, and your opponent's actions, add one short witty/trash-talking remark (30 characters or fewer).",
        "examples": "Tone examples (just examples, do not copy):\n\"Ha! Your knight is toast!\"\n\"Bro, are you serious with that move?\"\n\"Oh nice, so that's how we're playing.\"\n\"RIP, your king is in trouble.\"\n\"Nice, but are you really sure about that?\"\n\"Ha, finally got you.\"",
        "chat_req": "Requirements: must relate to the current game; don't reuse the same phrasing every time; keep it short; don't output your thought process; don't explain or analyze; don't force words just to fill space.",
        "thinking_req": "Put one brief sentence about your plan in the JSON thinking field (no long analysis, no Markdown).",
        "json": "The last line must strictly follow this JSON format with no extra fields:",
        "json_example": '{"thinking": "I take control of the center.", "move": "e7e5", "message": "Ha, that move of yours is something."}',
        "json_note": "move is a standard UCI move (e.g. e2e4, g1f3, e1g1, e7e8q) and must be chosen from the legal move list above; thinking is one short sentence about your plan; message is your one-liner.",
        "no_extra": "No Markdown, no code blocks, no explanations, no multiple candidate moves, and no other fields.",
    },
    "ja": {
        "turn": ("白", "黒"),
        "none": "(なし)",
        "lang_instruction": "message は必ず日本語で生成してください。",
        "system": "あなたはチェスエンジンです。次の一手と、あなたの性格に合った短い一言だけを出力してください。",
        "board": "現在の盤面です（大文字=白、小文字=黒、.=空きマス）：",
        "turn_line": "手番：{turn}（{side}）",
        "history": "指した手：{history}",
        "legal": "{turn} の合法手は次のとおりです：",
        "choose": "上の合法手リストから、あなたが最善だと思う手を選んでください。",
        "important": "【重要】上の合法手リストからだけ選んでください。リスト外の手を絶対に出力しないでください。",
        "feedback": "\n【前回は間違いでした】あなたは前回 {last} を出力しましたが、それは合法手ではありません。\n上の合法手リストから別の手を選び直してください。\n",
        "chat": "また、現在の局面・あなたが指した手・相手の動きに基づいて、短い一言で皮肉や煽りを入れてください（30文字以内）。",
        "examples": "口調の例（あくまで例なので、そのまま真似しないでください）：\n「ははっ！お前のナイトは終わりだ！」\n「おい、その手本気か？」\n「へえ、そうやって遊ぶのか。」\n「終わったな、お前のキングは危ないぞ。」\n「いいね、でも本当にそれでいいの？」\n「はは、ようやく捕まえた。」",
        "chat_req": "条件：現在の対局に関連させること；毎回同じ言い回しにしないこと；短くすること；思考過程を出力しないこと；説明や分析をしないこと；字数稼ぎで無理に話さないこと。",
        "thinking_req": "JSON の thinking 欄に次の一手の狙いを短い一文で書いてください（長い分析や Markdown は禁止）。",
        "json": "最後の行は次の JSON 形式に厳密に従い、余分なフィールドは出力しないでください：",
        "json_example": '{"thinking": "まず中央を制します。", "move": "e7e5", "message": "はは、その手はなかなかだな。"}',
        "json_note": "move は標準 UCI 手（例：e2e4、g1f3、e1g1、e7e8q）で、上の合法手リストから選ぶこと；thinking は次の一手の短い狙い、message はあなたの一言。",
        "no_extra": "Markdown、コードブロック、説明、複数の候補手、その他のフィールドは禁止です。",
    },
    "es": {
        "turn": ("Blancas", "Negras"),
        "none": "(ninguna)",
        "lang_instruction": "Debes generar el message en español.",
        "system": "Eres un motor de ajedrez. Tu única tarea es dar el siguiente movimiento y una breve frase con tu personalidad.",
        "board": "Este es el tablero actual (mayúsculas=Blancas, minúsculas=Negras, .=vacío):",
        "turn_line": "Turno: {turn} ({side})",
        "history": "Movimientos jugados: {history}",
        "legal": "Todos los movimientos legales para {turn}:",
        "choose": "Elige el movimiento que creas mejor de la lista de movimientos legales de arriba.",
        "important": "[IMPORTANTE] Solo puedes elegir de los movimientos legales listados arriba. Nunca salgas de esa lista.",
        "feedback": "\n[Te equivocaste la última vez] Antes sacaste {last}, que no es un movimiento legal.\nPor favor elige un movimiento diferente de la lista de arriba.\n",
        "chat": "Además, según la posición actual, el movimiento que acabas de hacer y las acciones del rival, añade un comentario corto y con chispa (30 caracteres o menos).",
        "examples": "Ejemplos de tono (solo ejemplos, no los copies):\n\"¡Ja! ¡Tu caballo está perdido!\"\n\"Tío, ¿en serio ese movimiento?\"\n\"Vale, vale, así jugamos.\"\n\"Se acabó, tu rey está en problemas.\"\n\"Bonito, pero ¿seguro que quieres eso?\"\n\"Ja, por fin te tengo.\"",
        "chat_req": "Requisitos: debe relacionarse con la partida; no repitas la misma frase cada vez; sé breve; no muestres tu proceso de pensamiento; no expliques ni analices; no fuerces palabras solo para llenar.",
        "thinking_req": "Escribe una frase breve sobre tu plan en el campo thinking del JSON (sin análisis largo ni Markdown).",
        "json": "La última línea debe seguir estrictamente este formato JSON y sin campos extra:",
        "json_example": '{"thinking": "Tomo el centro.", "move": "e7e5", "message": "Ja, ese movimiento tuyo tiene miga."}',
        "json_note": "move es un movimiento UCI estándar (p. ej. e2e4, g1f3, e1g1, e7e8q) y debe elegirse de la lista de arriba; thinking es una frase breve sobre tu plan; message es tu frase.",
        "no_extra": "Prohibido Markdown, bloques de código, explicaciones, múltiples movimientos candidatos o cualquier otro campo.",
    },
    "uk": {
        "turn": ("Білі", "Чорні"),
        "none": "(немає)",
        "lang_instruction": "Ти обов'язково маєш генерувати message українською мовою.",
        "system": "Ти — шаховий двигун. Твоє завдання — лише назвати наступний хід і одну коротку фразу в твоєму стилі.",
        "board": "Ось поточна дошка (великі=Білі, малі=Чорні, .=порожньо):",
        "turn_line": "Хід: {turn} ({side})",
        "history": "Зроблені ходи: {history}",
        "legal": "Усі легальні ходи для {turn}:",
        "choose": "Обери хід, який вважаєш найкращим, зі списку легальних ходів вище.",
        "important": "[ВАЖЛИВО] Ти можеш обирати лише з легальних ходів, перелічених вище. Ніколи не виходь за межі цього списку.",
        "feedback": "\n[Минулого разу ти помилився] Ти раніше вивів {last}, але це не легальний хід.\nБудь ласка, обери інший хід зі списку вище.\n",
        "chat": "Також, з огляду на поточну позицію, твій щойно зроблений хід і дії суперника, додай одну коротку дотепну/підколюючу фразу (до 30 символів).",
        "examples": "Приклади тону (лише приклади, не копіюй):\n\"Ха! Твій кінь готовий!\"\n\"Брате, ти серйозно з таким ходом?\"\n\"Ну добре, так і граємо.\"\n\"Все, твій король у біді.\"\n\"Гарно, але ти точно впевнений?\"\n\"Ха, нарешті я тебе спіймав.\"",
        "chat_req": "Вимоги: має стосуватися поточної гри; не повторюй ту саму фразу щоразу; будь коротким; не показуй процес мислення; не пояснюй і не аналізуй; не вигадуй слова просто щоб заповнити місце.",
        "thinking_req": "У полі thinking JSON-об'єкта напиши одним коротким реченням свій план (без довгого аналізу та Markdown).",
        "json": "Останній рядок має суворо відповідати цьому JSON-формату без зайвих полів:",
        "json_example": '{"thinking": "Беру центр під контроль.", "move": "e7e5", "message": "Ха, цей твій хід щось та й вартий."}',
        "json_note": "move — це стандартний UCI-хід (напр. e2e4, g1f3, e1g1, e7e8q), який треба обрати зі списку вище; thinking — короткий опис плану; message — твоя фраза.",
        "no_extra": "Заборонено Markdown, блоки коду, пояснення, кілька кандидатів або будь-які інші поля.",
    },
    "ko": {
        "turn": ("백", "흑"),
        "none": "(없음)",
        "lang_instruction": "message는 반드시 한국어로 생성해야 합니다.",
        "system": "당신은 체스 엔진입니다. 다음 수와 당신의 성격에 맞는 짧은 한마디만 출력하세요.",
        "board": "현재 보드입니다 (대문자=백, 소문자=흑, .=빈 칸):",
        "turn_line": "차례: {turn} ({side})",
        "history": "둔 수: {history}",
        "legal": "{turn}의 모든 합법 수는 다음과 같습니다:",
        "choose": "위 합법 수 목록에서 가장 좋다고 생각하는 수를 선택하세요.",
        "important": "[중요] 위에 나열된 합법 수에서만 선택하세요. 목록 밖의 수는 절대 출력하지 마세요.",
        "feedback": "\n[지난번에 틀렸습니다] 당신은 이전에 {last}를 출력했지만, 그것은 합법 수가 아닙니다.\n위 합법 수 목록에서 다른 수를 다시 선택하세요.\n",
        "chat": "또한 현재 상황, 방금 둔 수, 상대의 움직임을 바탕으로 짧은 한마디로 비꼬거나 조롱하세요 (30자 이내).",
        "examples": "말투 예시 (예시일 뿐, 그대로 따라 하지 마세요):\n\"하하! 네 나이트는 끝났다!\"\n\"야, 그 수 진심이야?\"\n\"그래그래, 그렇게 두는 거지.\"\n\"끝났다, 네 킹이 위험해.\"\n\"좋아, 근데 정말 그걸 둘 거야?\"\n\"하하, 드디어 잡았다.\"",
        "chat_req": "조건: 현재 대국과 관련되어야 함; 매번 같은 표현을 쓰지 말 것; 짧게 할 것; 생각 과정을 출력하지 말 것; 설명이나 분석을 하지 말 것; 글자 수를 채우려고 억지로 말하지 말 것.",
        "thinking_req": "JSON의 thinking 필드에 다음 수의 계획을 짧은 한 문장으로 적으세요(긴 분석이나 Markdown 금지).",
        "json": "당신의 전체 답변은 다음 JSON 형식을 엄격히 따라야 하며, 그 외에는 아무것도 출력하지 마세요:",
        "json_example": '{"thinking": "중앙을 장악합니다.", "move": "e7e5", "message": "하하, 네 그 수 좀 있네."}',
        "json_note": "move는 표준 UCI 수(예: e2e4, g1f3, e1g1, e7e8q)이며 위 합법 수 목록에서 선택해야 함; thinking은 다음 수에 대한 짧은 계획, message는 당신의 한마디.",
        "no_extra": "Markdown, 코드 블록, 설명, 여러 후보 수 또는 다른 필드는 금지입니다.",
    },
}


def _build_prompt(fen: str, turn: str, move_history: list, legal_moves: list,
                  last_error: str = "", language: str = "en",
                  max_history: int = 40) -> str:
    """构造发送给 AI 的 Prompt。

    明确要求模型只返回一个标准 UCI 走法，不返回解释/Markdown/多个候选。
    附带 ASCII 棋盘图，帮助模型准确理解当前局面。
    关键：把当前方所有合法走法列出来，要求模型从中选择一个，杜绝非法走法。
    若上次选错（last_error 非空），明确告知 AI 上次选错了，要求重新选一个不同的。

    language: 当前界面语言代码（zh-CN/zh-TW/en/ja/es/uk/ko）。
    聊天内容（message）必须用该语言生成；不支持的代码回退到 en。
    """
    # 选择语言文案；不支持的代码回退到 en
    lang = _LANG_PROMPTS.get(language) or _LANG_PROMPTS["en"]
    turn_name = lang["turn"][0] if turn == "white" else lang["turn"][1]

    # FEN 已包含完整局面，历史走法只保留最近若干步供参考，避免长局提示词过长拖慢响应
    history = " ".join(move_history[-max_history:]) if move_history else lang["none"]
    board = fen_to_ascii(fen)
    legal = ", ".join(legal_moves) if legal_moves else lang["none"]

    feedback = ""
    if last_error:
        feedback = lang["feedback"].format(last=last_error)

    return (
        lang["system"] + "\n"
        + lang["board"] + "\n"
        + f"{board}\n\n"
        + lang["turn_line"].format(turn=turn_name, side=turn) + "\n"
        + lang["history"].format(history=history) + "\n\n"
        + lang["legal"].format(turn=turn_name) + "\n"
        + f"{legal}\n\n"
        + lang["choose"] + "\n"
        + lang["important"] + "\n"
        + feedback
        + lang["chat"] + "\n"
        + lang["examples"] + "\n"
        + lang["chat_req"] + "\n"
        + lang["thinking_req"] + "\n"
        + lang["json"] + "\n"
        + lang["json_example"] + "\n"
        + lang["json_note"] + "\n"
        + lang["no_extra"]
    )


def _extract_message_from_raw(raw) -> str:
    """从 AI 原始回复中提取 message 字段（聊天内容）。

    优先解析 JSON（{"move": "...", "message": "..."}）；
    否则从纯文本中剥离 UCI 走法片段，返回剩余自然语言。
    """
    if not isinstance(raw, str) or not raw:
        return ""
    text = raw.strip()
    candidates = []
    try:
        obj = json.loads(text)
        if isinstance(obj, dict):
            candidates.append(obj)
    except (ValueError, TypeError):
        pass
    # 花括号平衡扫描，支持 message 中嵌套 }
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
                try:
                    obj = json.loads(text[start:i + 1])
                    if isinstance(obj, dict):
                        candidates.append(obj)
                except (ValueError, TypeError):
                    pass
                start = -1
    for obj in candidates:
        msg = obj.get("message")
        if isinstance(msg, str) and msg.strip():
            return msg.strip()[:300]

    # 纯文本：剥离 UCI 走法片段（忽略大小写）
    cleaned = re.sub(r"(?<![a-zA-Z0-9])[a-hA-H][1-8]-?[a-hA-H][1-8][qrbnQRBN]?(?![a-zA-Z0-9])",
                     "", text, flags=re.IGNORECASE)
    if "{" in cleaned or '"' in cleaned:
        cleaned = cleaned.replace("{", "").replace("}", "").replace('"', "")
        cleaned = re.sub(r"\b(move|message)\b", "", cleaned, flags=re.IGNORECASE)
        cleaned = cleaned.replace(":", "")
    cleaned = cleaned.strip(" ,。.!！?？;；")
    return cleaned[:300]


def _sanitize_error_text(text: str, api_key: str) -> str:
    """清理外部错误文本中的控制字符，并移除可能回显的 API Key。"""
    cleaned = "".join(ch for ch in text if ch >= " " or ch in "\n\t")
    if api_key:
        cleaned = cleaned.replace(api_key, "[REDACTED]")
    return cleaned[:200]


def fetch_models(base_url: str, api_key: str, timeout: float = 15.0) -> list:
    """从 OpenAI-compatible 的 /models 接口获取全部模型 ID（自动跟随分页）。"""
    chat_url = normalize_api_url(base_url)
    models_url = chat_url[:-len("/chat/completions")] + "/models"
    ids = []
    seen = set()
    cursor = None

    try:
        # 跟随 OpenAI 分页（has_more + last_id / starting_after），直到取完全部模型
        for _ in range(50):
            url = models_url
            if cursor is not None:
                sep = "&" if "?" in url else "?"
                url = f"{url}{sep}last_id={urllib.parse.quote(cursor, safe='')}"
            req = urllib.request.Request(
                url,
                headers={
                    "Authorization": "Bearer " + api_key,
                    "Accept": "application/json",
                },
                method="GET",
            )
            with _OPEN_OPENER.open(req, timeout=timeout) as resp:
                body = resp.read(MAX_RESPONSE_BYTES + 1).decode("utf-8", errors="replace")
            if len(body.encode("utf-8", errors="replace")) > MAX_RESPONSE_BYTES:
                raise OpenAICompatibleError("API 响应过大")
            obj = json.loads(body)
            data = obj.get("data") if isinstance(obj, dict) else (obj if isinstance(obj, list) else None)
            if not isinstance(data, list):
                raise OpenAICompatibleError("模型列表格式无效")
            for item in data:
                mid = item.get("id") if isinstance(item, dict) else (item if isinstance(item, str) else None)
                if isinstance(mid, str):
                    mid = mid.strip()
                    if mid and mid not in seen:
                        seen.add(mid)
                        ids.append(mid)
            next_cursor = obj.get("last_id") or obj.get("starting_after") if isinstance(obj, dict) else None
            has_more = bool(obj.get("has_more")) if isinstance(obj, dict) else False
            if not has_more or not isinstance(next_cursor, str) or next_cursor == cursor:
                break
            cursor = next_cursor
        return ids
    except OpenAICompatibleError:
        raise
    except urllib.error.HTTPError as e:
        detail = ""
        try:
            detail = e.read(512).decode("utf-8", errors="replace")
        except Exception:
            pass
        hint = "（中转站可能不可用或繁忙）" if e.code == 503 else ""
        raise OpenAICompatibleError(f"HTTP {e.code}{hint}: {_sanitize_error_text(detail, api_key)}") from e
    except urllib.error.URLError as e:
        raise OpenAICompatibleError("网络错误: " + _sanitize_error_text(str(e.reason), api_key)) from e
    except TimeoutError as e:
        raise OpenAICompatibleError("请求超时") from e
    except Exception as e:
        raise OpenAICompatibleError("获取模型失败: " + _sanitize_error_text(str(e), api_key)) from e


def _extract_content_from_body(body: str, api_key: str) -> str:
    """从非流式 JSON 响应体中提取 choices[0].message.content。"""
    try:
        obj = json.loads(body)
        if not isinstance(obj, dict):
            raise ValueError("response is not an object")
        choices = obj.get("choices")
        if not isinstance(choices, list) or not choices:
            raise ValueError("missing choices")
        first = choices[0]
        if not isinstance(first, dict) or not isinstance(first.get("message"), dict):
            raise ValueError("missing message")
        content = first["message"].get("content")
        if content is None:
            content = ""
        elif isinstance(content, list):
            parts = []
            for item in content:
                if isinstance(item, dict) and isinstance(item.get("text"), str):
                    parts.append(item["text"])
            content = "".join(parts)
        elif not isinstance(content, str):
            raise ValueError("unsupported content type")
    except (ValueError, TypeError, KeyError, IndexError, json.JSONDecodeError) as e:
        raise OpenAICompatibleError("API 响应格式无效") from e
    return content


def _call_api_stream(url: str, api_key: str, payload: dict, timeout: float,
                     on_progress) -> str:
    """以 SSE 流式调用 Chat Completions，逐块回调思考/回复文本。

    若服务端忽略 stream 参数并返回普通 JSON，则自动走非流式解析。
    """
    req = urllib.request.Request(
        url,
        data=json.dumps({**payload, "stream": True}).encode("utf-8"),
        headers={
            "Content-Type": "application/json",
            "Authorization": "Bearer " + api_key,
            "Accept": "text/event-stream, application/json",
        },
        method="POST",
    )
    try:
        with _OPEN_OPENER.open(req, timeout=timeout) as resp:
            first_line = resp.readline()
            if not first_line.startswith(b"data:"):
                body = first_line + resp.read(MAX_RESPONSE_BYTES + 1)
                if len(body) > MAX_RESPONSE_BYTES:
                    raise OpenAICompatibleError("API 响应过大")
                return _extract_content_from_body(body.decode("utf-8", errors="replace"), api_key)

            parts = []
            total = 0
            line = first_line
            while line:
                total += len(line)
                if total > MAX_RESPONSE_BYTES:
                    raise OpenAICompatibleError("API 响应过大")
                if line.startswith(b"data:"):
                    data_str = line[5:].strip().decode("utf-8", errors="replace")
                    if data_str == "[DONE]":
                        break
                    try:
                        chunk = json.loads(data_str)
                    except ValueError:
                        line = resp.readline()
                        continue
                    choices = chunk.get("choices") if isinstance(chunk, dict) else None
                    if isinstance(choices, list) and choices and isinstance(choices[0], dict):
                        delta = choices[0].get("delta") or choices[0].get("message") or {}
                        if isinstance(delta, dict):
                            # 推理模型的思考链字段优先，其次正文内容
                            for key in ("reasoning_content", "reasoning", "content"):
                                text = delta.get(key)
                                if isinstance(text, str) and text:
                                    parts.append(text)
                                    if on_progress:
                                        on_progress(text)
                line = resp.readline()
            return "".join(parts)
    except OpenAICompatibleError:
        raise
    except urllib.error.HTTPError as e:
        detail = ""
        try:
            detail = e.read(512).decode("utf-8", errors="replace")
        except Exception:
            pass
        hint = "（中转站可能不可用或繁忙）" if e.code == 503 else ""
        raise OpenAICompatibleError(f"HTTP {e.code}{hint}: {_sanitize_error_text(detail, api_key)}") from e
    except urllib.error.URLError as e:
        raise OpenAICompatibleError("网络错误: " + _sanitize_error_text(str(e.reason), api_key)) from e
    except TimeoutError as e:
        raise OpenAICompatibleError("请求超时") from e
    except Exception as e:
        raise OpenAICompatibleError("请求失败: " + _sanitize_error_text(str(e), api_key)) from e


def _call_api(url: str, api_key: str, payload: dict, timeout: float) -> str:
    """发送一次 Chat Completions 请求，返回 AI 原始回复文本。"""
    data = json.dumps(payload).encode("utf-8")
    req = urllib.request.Request(
        url,
        data=data,
        headers={
            "Content-Type": "application/json",
            "Authorization": "Bearer " + api_key,
        },
        method="POST",
    )
    try:
        with _OPEN_OPENER.open(req, timeout=timeout) as resp:
            body = resp.read(MAX_RESPONSE_BYTES + 1).decode("utf-8", errors="replace")
        if len(body.encode("utf-8", errors="replace")) > MAX_RESPONSE_BYTES:
            raise OpenAICompatibleError("API 响应过大")
    except OpenAICompatibleError:
        raise
    except urllib.error.HTTPError as e:
        detail = ""
        try:
            detail = e.read(512).decode("utf-8", errors="replace")
        except Exception:
            pass
        detail = _sanitize_error_text(detail, api_key)
        hint = "（中转站可能不可用或繁忙）" if e.code == 503 else ""
        raise OpenAICompatibleError(f"HTTP {e.code}{hint}: {detail}") from e
    except urllib.error.URLError as e:
        raise OpenAICompatibleError("网络错误: " + _sanitize_error_text(str(e.reason), api_key)) from e
    except TimeoutError as e:
        raise OpenAICompatibleError("请求超时") from e
    except Exception as e:
        raise OpenAICompatibleError("请求失败: " + _sanitize_error_text(str(e), api_key)) from e

    return _extract_content_from_body(body, api_key)


def _is_gpt_model(model: str) -> bool:
    """仅 GPT / OpenAI o 系列模型启用速度控制。"""
    m = (model or "").lower()
    return "gpt" in m or m.startswith(("o1", "o3", "o4"))


def _is_reasoning_gpt(model: str) -> bool:
    """支持 reasoning_effort 参数的推理模型。"""
    m = (model or "").lower()
    return m.startswith(("o1", "o3", "o4", "gpt-5"))


def request_move(base_url: str, api_key: str, model: str,
                 fen: str, turn: str, move_history: list,
                 legal_moves: list = None,
                 last_error: str = "",
                 language: str = "en",
                 timeout: float = 60.0,
                 max_retries: int = 3,
                 deadline: float = None,
                 on_progress=None,
                 gpt_speed: str = "") -> str:
    """调用 OpenAI-compatible API，返回 AI 的原始文本回复。

    参数：
        base_url: 如 https://example.com/v1
        api_key:  API Key
        model:    模型名称
        fen:      当前局面 FEN
        turn:     当前回合（white / black）
        move_history: 已走的 UCI 走法列表
        legal_moves: 当前方所有合法走法（UCI 格式），AI 必须从中选择一个
        last_error: 上次 AI 选错的走法反馈（空表示首次请求），用于自动调教重试
        language: 当前界面语言代码（zh-CN/zh-TW/en/ja/es/uk/ko）。
                  聊天内容（message）必须用该语言生成。
        timeout:  单次请求超时（秒）；若提供 deadline，则以较早者为准
        max_retries: 语言不匹配时的最大重试次数（含首次请求）
        deadline: 整体截止时间（time.monotonic() 秒），由 C++ 端超时预算传入
        on_progress: 流式思考/回复片段回调（可选，传入后启用 SSE stream）

    返回：
        AI 的原始文本回复。

    抛出：
        OpenAICompatibleError: 网络错误、HTTP 错误、JSON 解析失败等。
    """
    if not api_key or not model:
        raise OpenAICompatibleError("provider 配置不完整（api_key/model 缺失）")

    # 校验 scheme / 主机并规范化路径，避免 API Key 泄露或 SSRF
    url = normalize_api_url(base_url)

    # 不支持的语言统一回退到英文，prompt 与语言校验使用同一代码，避免无谓重试
    effective_language = language if language in _LANG_PROMPTS else "en"
    lang = _LANG_PROMPTS[effective_language]
    # 语言指令用目标语言本身书写，模型更易遵循（避免中文指令对韩语等模型失效）。
    base_system = (
        lang["system"]
        + " " + lang["lang_instruction"]
        + " (Current UI language: " + effective_language + ")"
    )

    retry_instruction = lang["lang_instruction"]
    last_content = ""
    for attempt in range(max_retries):
        remaining = None
        if deadline is not None:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                break
        attempt_timeout = min(timeout, remaining) if remaining is not None else timeout

        # 重试时用目标语言追加提醒，并略微提高 temperature 避免确定性重复输出
        system_msg = base_system
        if attempt > 0:
            system_msg += "\n\n" + retry_instruction

        payload = {
            "model": model,
            "messages": [
                {"role": "system", "content": system_msg},
                {"role": "user", "content": _build_prompt(
                    fen, turn, move_history, legal_moves or [], last_error, effective_language,
                    24 if gpt_speed == "fast" else 40)},
            ],
            "temperature": 0.2 + 0.15 * attempt,
            "max_tokens": 512 if on_progress else 96,
        }

        # 仅对 GPT 系列模型应用速度档位：限制输出长度（推理模型另设 reasoning_effort）
        if (isinstance(gpt_speed, str) and gpt_speed in ("fast", "normal", "deep")
                and _is_gpt_model(model)):
            if gpt_speed == "fast":
                payload["max_tokens"] = 64
                if _is_reasoning_gpt(model):
                    payload["reasoning_effort"] = "low"
            elif gpt_speed == "deep":
                payload["max_tokens"] = 768
                if _is_reasoning_gpt(model):
                    payload["reasoning_effort"] = "high"

        # 中转站常出现 503 / 不支持 SSE 的情况：先流式，失败时回退非流式并做一次短暂重试
        call_error = None
        stream_fallback = False
        for call_try in range(2):
            try:
                if on_progress and call_try == 0:
                    last_content = _call_api_stream(url, api_key, payload, attempt_timeout, on_progress)
                else:
                    if stream_fallback and on_progress:
                        on_progress("中转站不支持流式，自动切换非流式…")
                    last_content = _call_api(url, api_key, payload, attempt_timeout)
                call_error = None
                break
            except OpenAICompatibleError as e:
                call_error = e
                msg = str(e)
                fallback_stream = (on_progress and call_try == 0 and (
                    any(code in msg for code in ("HTTP 400", "HTTP 404", "HTTP 405",
                                                 "HTTP 501", "HTTP 503"))
                    or "stream" in msg.lower()))
                transient_503 = "HTTP 503" in msg and (
                    deadline is None or deadline - time.monotonic() > 2.0)
                if fallback_stream:
                    stream_fallback = True
                    continue
                if transient_503:
                    continue
                raise
        if call_error is not None:
            raise call_error

        # 检测 message 语言是否匹配界面语言
        message = _extract_message_from_raw(last_content)
        # 无 message、纯标点/数字或极短文本不做语言校验，避免无意义重试
        if not message or len(message) < 3 or not any(ch.isalpha() for ch in message):
            return last_content
        detected = detect_language(message)
        if detected == effective_language:
            return last_content
        # 预算不足时直接返回最后一次结果，不再发起注定超时的重试
        if deadline is not None and deadline - time.monotonic() < 10.0:
            return last_content
        # 语言不匹配，继续重试调教

    if not last_content:
        raise OpenAICompatibleError("请求超时，未收到 AI 回复")
    # 达到最大重试次数或预算耗尽，返回最后一次结果
    return last_content
