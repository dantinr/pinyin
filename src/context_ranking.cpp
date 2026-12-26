#include "pinyin/lexicon.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>

namespace pinyin {
std::uint64_t ranking_day() noexcept {
    using namespace std::chrono;
    const auto hours_since_epoch = duration_cast<hours>(system_clock::now().time_since_epoch()).count();
    return hours_since_epoch > 0 ? static_cast<std::uint64_t>(hours_since_epoch / 24) : 0;
}
double RecentUse::at(std::uint64_t today) const noexcept {
    if (count <= 0) return 0;
    if (today <= day) return count;
    return count * std::exp2(-static_cast<double>(today - day) / 7.0);
}
void RecentUse::merge(RecentUse other) noexcept {
    const auto latest = std::max(day, other.day);
    count = at(latest) + other.at(latest);
    day = latest;
}

// Keep only a contiguous suffix. A separator, Latin text or punctuation ends
// the context. Bound the work even if a long sentence has already been selected.
std::string_view preceding_han(std::string_view text) noexcept {
    std::size_t start = text.size();
    for (int i = 0; i < 4 && start; ++i) {
        auto pos = start - 1;
        while (pos && (text[pos] & 0xc0) == 0x80 && start - pos < 4) --pos;
        const auto size = start - pos;
        if (size != 3 && size != 4) break;
        const auto lead = static_cast<unsigned char>(text[pos]);
        if ((size == 3 && (lead < 0xe0 || lead >= 0xf0)) || (size == 4 && (lead < 0xf0 || lead > 0xf4))) break;
        auto code = static_cast<unsigned>(text[pos] & (size == 3 ? 0x0f : 0x07));
        for (auto part = pos + 1; part < start; ++part) code = (code << 6) | (text[part] & 0x3f);
        if (!((code >= 0x3400 && code <= 0x4dbf) || (code >= 0x4e00 && code <= 0x9fff) ||
              (code >= 0x20000 && code <= 0x323af))) break;
        start = pos;
    }
    return text.substr(start);
}

namespace {
bool ends_with(std::string_view text, std::string_view suffix) {
    return text.size() >= suffix.size() && text.substr(text.size() - suffix.size()) == suffix;
}
}
bool common_pair(std::string_view preceding, std::string_view word) {
    // Conservative cold-start collocations. They can only reorder matching
    // dictionary words; they never insert text or create learning records.
    static const std::map<std::string_view, std::vector<std::string_view>> pairs{
        {"成都", {"四川", "前往", "飞往", "去", "抵达", "到达", "来到", "返回"}},
        {"程度", {"完成", "严重", "影响", "受损", "了解", "熟练", "重要", "满意", "参与", "一定", "不同", "很大"}},
        {"实时", {"数据", "在线", "开启", "提供", "获取"}},
        {"实施", {"正式", "开始", "组织", "计划", "分步", "具体", "落地", "逐步", "全面", "负责"}},
        {"试试", {"我想", "不妨", "可以", "想要", "再来", "让我", "要不", "你来", "值得"}},
        {"事实", {"尊重", "客观", "查明", "弄清", "面对", "符合", "歪曲", "基本", "这是"}},
        {"时事", {"关注", "国际", "政治"}}, {"实事", {"办好", "办点", "多做"}},
        {"智能", {"人工", "机器", "自动", "语音", "家居", "更加"}},
        {"职能", {"组织", "部门", "机构", "管理", "工作", "履行", "行政", "主要"}},
        {"时间", {"开始", "结束", "截止", "创建", "更新", "等待", "工作", "当前", "具体", "到达"}},
        {"实践", {"付诸", "社会", "理论与", "亲身", "教学", "最佳"}},
        {"事件", {"突发", "重大", "触发", "监听", "安全", "历史", "处理"}},
        {"恢复", {"备份", "数据", "系统", "重新", "尽快", "逐渐", "灾难"}},
        {"回复", {"收到", "等待", "邮件", "消息", "及时", "请尽快"}},
        {"接口", {"调用", "请求", "开放", "开发", "网络", "数据", "标准", "编程"}},
        {"借口", {"寻找", "找个", "一个", "编个", "各种"}},
        {"权利", {"合法", "公民", "享有", "维护", "基本", "自身"}},
        {"权力", {"行政", "行使", "滥用", "国家", "公共", "掌握"}},
        {"接收", {"数据", "消息", "文件", "信号", "邮件", "发送和"}},
        {"接受", {"愿意", "难以", "无法", "乐于", "欣然", "被迫"}},
        {"指导", {"专业", "技术", "给予", "提供", "现场", "正确"}},
        {"知道", {"已经", "早就", "我想", "想要", "不想", "没人"}},
        {"城市", {"一线", "沿海", "中心", "旅游", "所在", "国际化"}},
        {"诚实", {"做人", "为人", "保持", "非常", "要做个"}},
        {"历时", {"工程", "整个项目", "共计", "项目共"}}, {"历史", {"中国", "世界", "悠久", "了解", "浏览"}},
        {"技术", {"核心", "信息", "开发", "关键", "先进", "专业"}},
        {"权限", {"访问", "管理", "用户", "管理员", "申请", "授予", "读写"}}
    };
    const auto hit = pairs.find(word);
    return hit != pairs.end() && std::any_of(hit->second.begin(), hit->second.end(),
        [&](auto left) { return ends_with(preceding, left); });
}

unsigned Lexicon::context_score(std::string_view preceding, const Entry& word, const UserDictionary& users) const {
    if (preceding.empty() || word.pronunciation.find(' ') == std::string::npos) return 0;
    unsigned score = common_pair(preceding, word.text) ? 3u : 0u;
    const auto suffix = ' ' + word.pronunciation;
    // Known compounds (e.g. 人工智能) supply associations even on a fresh
    // install. Check the full reading instead of guessing a polyphonic suffix.
    while (!preceding.empty()) {
        const auto phrase = std::string(preceding) + word.text;
        const auto found = word_readings_.find(phrase);
        if (found != word_readings_.end()) {
            for (const auto& reading : found->second) {
                if (!ends_with(reading, suffix)) continue;
                const auto feedback = feedback_for(reading, phrase);
                if (feedback.preference == WordPreference::hidden || feedback.preference == WordPreference::demoted) continue;
                const auto selected = users.find({reading,phrase});
                if (selected != users.end() && selected->second >= 2) return 4;
                score = std::max(score, 2u);
            }
        }
        preceding.remove_prefix(static_cast<unsigned char>(preceding.front()) < 0xf0 ? 3 : 4);
    }
    return score;
}
}
