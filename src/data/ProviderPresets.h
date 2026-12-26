#pragma once

#include <QString>
#include <QStringList>
#include <QVector>
#include <QIcon>
#include <QPixmap>
#include <QPainter>
#include <QFont>
#include <QColor>

// 常用 AI 服务商预设：选择后自动填入正式名称、类型、Base URL 与推荐模型列表，
// 用户只需填写 API Key；若服务商地址/模型有变化，可切到「自定义」手动填写或拉取模型。
struct ProviderPreset
{
    QString key;
    QString displayName;
    QString providerType;
    QString baseUrl;
    QStringList models;
    QString iconColor; // 原创字母徽标底色（不使用厂商商标）
    QChar iconLetter;
};

namespace ProviderPresets {

inline QVector<ProviderPreset> all()
{
    return {
        {QStringLiteral("custom"), QStringLiteral("自定义"),
         QStringLiteral("OpenAI Compatible"), QStringLiteral(""), {},
         QStringLiteral("#7B8794"), QChar('+')},
        {QStringLiteral("deepseek"), QStringLiteral("DeepSeek（深度求索）"),
         QStringLiteral("OpenAI Compatible"), QStringLiteral("https://api.deepseek.com/v1"),
         {QStringLiteral("deepseek-chat"), QStringLiteral("deepseek-reasoner")},
         QStringLiteral("#4D6BFE"), QChar('D')},
        {QStringLiteral("qwen"), QStringLiteral("阿里云通义千问（DashScope）"),
         QStringLiteral("OpenAI Compatible"),
         QStringLiteral("https://dashscope.aliyuncs.com/compatible-mode/v1"),
         {QStringLiteral("qwen-plus"), QStringLiteral("qwen-turbo"), QStringLiteral("qwen-max"),
          QStringLiteral("qwen3-235b-a22b")},
         QStringLiteral("#7C5CFC"), QChar('Q')},
        {QStringLiteral("openai"), QStringLiteral("OpenAI"),
         QStringLiteral("OpenAI Compatible"), QStringLiteral("https://api.openai.com/v1"),
         {QStringLiteral("gpt-4o-mini"), QStringLiteral("gpt-4o"),
          QStringLiteral("gpt-4.1-mini"), QStringLiteral("o4-mini")},
         QStringLiteral("#10A37F"), QChar('O')},
        {QStringLiteral("glm"), QStringLiteral("智谱 AI（GLM）"),
         QStringLiteral("OpenAI Compatible"), QStringLiteral("https://open.bigmodel.cn/api/paas/v4"),
         {QStringLiteral("glm-4-flash"), QStringLiteral("glm-4-plus"), QStringLiteral("glm-4.5")},
         QStringLiteral("#3B6EF6"), QChar('G')},
        {QStringLiteral("kimi"), QStringLiteral("月之暗面 Kimi（Moonshot）"),
         QStringLiteral("OpenAI Compatible"), QStringLiteral("https://api.moonshot.cn/v1"),
         {QStringLiteral("moonshot-v1-8k"), QStringLiteral("moonshot-v1-32k"),
          QStringLiteral("kimi-k2-0905-preview")},
         QStringLiteral("#2D3436"), QChar('K')},
        {QStringLiteral("siliconflow"), QStringLiteral("硅基流动（SiliconFlow）"),
         QStringLiteral("OpenAI Compatible"), QStringLiteral("https://api.siliconflow.cn/v1"),
         {QStringLiteral("Qwen/Qwen2.5-7B-Instruct"),
          QStringLiteral("deepseek-ai/DeepSeek-V3"),
          QStringLiteral("Pro/deepseek-ai/DeepSeek-R1")},
         QStringLiteral("#6C5CE7"), QChar('S')},
        {QStringLiteral("gemini"), QStringLiteral("Google Gemini"),
         QStringLiteral("OpenAI Compatible"),
         QStringLiteral("https://generativelanguage.googleapis.com/v1beta/openai"),
         {QStringLiteral("gemini-2.0-flash"), QStringLiteral("gemini-2.5-flash"),
          QStringLiteral("gemini-2.5-pro")},
         QStringLiteral("#4285F4"), QChar('G')},
        {QStringLiteral("grok"), QStringLiteral("xAI Grok"),
         QStringLiteral("OpenAI Compatible"), QStringLiteral("https://api.x.ai/v1"),
         {QStringLiteral("grok-3-mini"), QStringLiteral("grok-3"),
          QStringLiteral("grok-2-latest")},
         QStringLiteral("#202124"), QChar('X')},
        {QStringLiteral("openrouter"), QStringLiteral("OpenRouter"),
         QStringLiteral("OpenAI Compatible"), QStringLiteral("https://openrouter.ai/api/v1"),
         {QStringLiteral("deepseek/deepseek-chat"), QStringLiteral("openai/gpt-4o-mini"),
          QStringLiteral("anthropic/claude-3.5-sonnet"),
          QStringLiteral("google/gemini-2.0-flash-001")},
         QStringLiteral("#5B4B8A"), QChar('R')},
        {QStringLiteral("groq"), QStringLiteral("Groq"),
         QStringLiteral("OpenAI Compatible"), QStringLiteral("https://api.groq.com/openai/v1"),
         {QStringLiteral("llama-3.3-70b-versatile"),
          QStringLiteral("deepseek-r1-distill-llama-70b"),
          QStringLiteral("qwen-qwq-32b")},
         QStringLiteral("#F55036"), QChar('G')},
        {QStringLiteral("mistral"), QStringLiteral("Mistral AI"),
         QStringLiteral("OpenAI Compatible"), QStringLiteral("https://api.mistral.ai/v1"),
         {QStringLiteral("mistral-small-latest"), QStringLiteral("mistral-large-latest"),
          QStringLiteral("codestral-latest")},
         QStringLiteral("#FA500F"), QChar('M')},
        {QStringLiteral("together"), QStringLiteral("Together AI"),
         QStringLiteral("OpenAI Compatible"), QStringLiteral("https://api.together.xyz/v1"),
         {QStringLiteral("meta-llama/Llama-3.3-70B-Instruct-Turbo"),
          QStringLiteral("deepseek-ai/DeepSeek-V3")},
         QStringLiteral("#3B82F6"), QChar('T')},
        {QStringLiteral("fireworks"), QStringLiteral("Fireworks AI"),
         QStringLiteral("OpenAI Compatible"),
         QStringLiteral("https://api.fireworks.ai/inference/v1"),
         {QStringLiteral("accounts/fireworks/models/deepseek-v3"),
          QStringLiteral("accounts/fireworks/models/llama-v3p3-70b-instruct")},
         QStringLiteral("#E8453C"), QChar('F')},
        {QStringLiteral("doubao"), QStringLiteral("火山引擎豆包（Ark）"),
         QStringLiteral("OpenAI Compatible"),
         QStringLiteral("https://ark.cn-beijing.volces.com/api/v3"),
         {QStringLiteral("doubao-1-5-pro-32k-250115"),
          QStringLiteral("doubao-1-5-lite-32k-250115")},
         QStringLiteral("#3370FF"), QChar('D')},
        {QStringLiteral("qianfan"), QStringLiteral("百度千帆（Qianfan）"),
         QStringLiteral("OpenAI Compatible"), QStringLiteral("https://qianfan.baidubce.com/v2"),
         {QStringLiteral("ernie-4.0-8k-latest"), QStringLiteral("ernie-3.5-8k"),
          QStringLiteral("deepseek-v3")},
         QStringLiteral("#2932E1"), QChar('B')},
        {QStringLiteral("hunyuan"), QStringLiteral("腾讯混元（Hunyuan）"),
         QStringLiteral("OpenAI Compatible"),
         QStringLiteral("https://api.hunyuan.cloud.tencent.com/v1"),
         {QStringLiteral("hunyuan-turbo"), QStringLiteral("hunyuan-pro"),
          QStringLiteral("hunyuan-standard")},
         QStringLiteral("#0052D9"), QChar('H')},
        {QStringLiteral("minimax"), QStringLiteral("MiniMax"),
         QStringLiteral("OpenAI Compatible"), QStringLiteral("https://api.minimax.chat/v1"),
         {QStringLiteral("MiniMax-Text-01"), QStringLiteral("abab6.5s-chat")},
         QStringLiteral("#1F2329"), QChar('M')},
        {QStringLiteral("stepfun"), QStringLiteral("阶跃星辰（StepFun）"),
         QStringLiteral("OpenAI Compatible"), QStringLiteral("https://api.stepfun.com/v1"),
         {QStringLiteral("step-2-16k"), QStringLiteral("step-2-mini")},
         QStringLiteral("#5E6AD2"), QChar('S')},
        {QStringLiteral("spark"), QStringLiteral("讯飞星火（Spark）"),
         QStringLiteral("OpenAI Compatible"),
         QStringLiteral("https://spark-api-open.xf-yun.com/v1"),
         {QStringLiteral("generalv3.5"), QStringLiteral("4.0Ultra")},
         QStringLiteral("#E8632A"), QChar('S')},
        {QStringLiteral("sensenova"), QStringLiteral("商汤日日新（SenseNova）"),
         QStringLiteral("OpenAI Compatible"),
         QStringLiteral("https://api.sensenova.cn/compatible-mode/v1"),
         {QStringLiteral("sensenova-pro"), QStringLiteral("sensenova-turbo")},
         QStringLiteral("#00A9CE"), QChar('N')},
        {QStringLiteral("dsh"), QStringLiteral("DeepSeek Harness（DSH）"),
         QStringLiteral("OpenAI Compatible"), QStringLiteral("http://127.0.0.1:31812/v1"),
         {},
         QStringLiteral("#536DFE"), QChar('H')},
        {QStringLiteral("ollama"), QStringLiteral("本地 Ollama"),
         QStringLiteral("Local"), QStringLiteral("http://localhost:11434/v1"),
         {QStringLiteral("qwen2.5:7b"), QStringLiteral("llama3.2"),
          QStringLiteral("deepseek-r1:8b")},
         QStringLiteral("#5A6577"), QChar('L')},
        {QStringLiteral("lmstudio"), QStringLiteral("本地 LM Studio"),
         QStringLiteral("Local"), QStringLiteral("http://localhost:1234/v1"),
         {QStringLiteral("local-model")},
         QStringLiteral("#6B7280"), QChar('L')},
        {QStringLiteral("vllm"), QStringLiteral("本地 vLLM"),
         QStringLiteral("Local"), QStringLiteral("http://localhost:8000/v1"),
         {QStringLiteral("local-model")},
         QStringLiteral("#475569"), QChar('V')},
    };
}

// 按键查找（返回值拷贝，避免悬空指针）
inline ProviderPreset byKey(const QString &key)
{
    for (const ProviderPreset &p : all()) {
        if (p.key == key)
            return p;
    }
    return ProviderPreset();
}

// 按 Base URL 匹配预设（用于编辑已保存的 Provider）
inline QString keyByBaseUrl(const QString &baseUrl)
{
    const QString trimmed = baseUrl.trimmed();
    for (const ProviderPreset &p : all()) {
        if (!p.baseUrl.isEmpty() && p.baseUrl == trimmed)
            return p.key;
    }
    return QStringLiteral("custom");
}

// 生成原创圆角字母徽标图标，不复制任何厂商商标
inline QIcon icon(const QString &key)
{
    const ProviderPreset p = byKey(key);
    if (p.iconColor.isEmpty())
        return QIcon();

    constexpr int size = 32;
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);
    QPainter painter(&pix);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(p.iconColor));
    painter.drawRoundedRect(QRectF(1, 1, size - 2, size - 2), 9, 9);

    QFont font = painter.font();
    font.setPointSizeF(14);
    font.setBold(true);
    painter.setFont(font);
    painter.setPen(QPen(Qt::white));
    painter.drawText(QRectF(0, 0, size, size), Qt::AlignCenter, QString(p.iconLetter));
    return QIcon(pix);
}

} // namespace ProviderPresets
