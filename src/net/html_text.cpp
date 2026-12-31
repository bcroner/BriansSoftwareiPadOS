#include "html_text.hpp"
#include <cctype>
#include <cstdlib>
#include <map>
#include <string>

namespace brians::ipados {

namespace {
std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

void put_utf8(std::string& out, unsigned long cp) {
    if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp < 0xE000)) cp = 0xFFFD;
    if (cp < 0x80) out += static_cast<char>(cp);
    else if (cp < 0x800) { out += static_cast<char>(0xC0 | cp >> 6); out += static_cast<char>(0x80 | (cp & 63)); }
    else if (cp < 0x10000) { out += static_cast<char>(0xE0 | cp >> 12); out += static_cast<char>(0x80 | (cp >> 6 & 63)); out += static_cast<char>(0x80 | (cp & 63)); }
    else { out += static_cast<char>(0xF0 | cp >> 18); out += static_cast<char>(0x80 | (cp >> 12 & 63)); out += static_cast<char>(0x80 | (cp >> 6 & 63)); out += static_cast<char>(0x80 | (cp & 63)); }
}

std::string decode(const std::string& s) {
    static const std::map<std::string, const char*> named = {
        {"amp", "&"}, {"lt", "<"}, {"gt", ">"}, {"quot", "\""}, {"apos", "'"}, {"nbsp", " "}, {"copy", "(c)"},
        {"mdash", "-"}, {"ndash", "-"}, {"hellip", "..."}, {"lsquo", "'"}, {"rsquo", "'"}, {"ldquo", "\""}, {"rdquo", "\""}};
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '&') { out += s[i]; continue; }
        const auto semi = s.find(';', i);
        if (semi == std::string::npos || semi - i > 10) { out += '&'; continue; }
        const std::string name = s.substr(i + 1, semi - i - 1);
        if (name.size() > 1 && name[0] == '#') {
            const bool hex = name[1] == 'x' || name[1] == 'X';
            put_utf8(out, std::strtoul(name.c_str() + (hex ? 2 : 1), nullptr, hex ? 16 : 10));
        } else if (auto it = named.find(name); it != named.end()) out += it->second;
        else { out += '&'; continue; }
        i = semi;
    }
    return out;
}

std::string attribute(const std::string& tag, const std::string& name) {
    const std::string low = lower(tag);
    for (std::size_t p = low.find(name); p != std::string::npos; p = low.find(name, p + 1)) {
        if (p == 0 || !std::isspace(static_cast<unsigned char>(low[p - 1]))) continue;
        std::size_t e = p + name.size();
        while (e < tag.size() && std::isspace(static_cast<unsigned char>(tag[e]))) ++e;
        if (e >= tag.size() || tag[e] != '=') continue;
        ++e;
        while (e < tag.size() && std::isspace(static_cast<unsigned char>(tag[e]))) ++e;
        if (e >= tag.size()) return {};
        if (tag[e] == '"' || tag[e] == '\'') {
            const auto q = tag.find(tag[e], e + 1);
            return decode(tag.substr(e + 1, q == std::string::npos ? q : q - e - 1));
        }
        const auto sp = tag.find_first_of(" \t\r\n", e);
        return decode(tag.substr(e, sp == std::string::npos ? sp : sp - e));
    }
    return {};
}
} // namespace

HtmlDoc read_html(const std::string& html) {
    HtmlDoc doc;
    std::string text, href;
    HtmlRun::Style style = HtmlRun::Body;
    bool block = true, in_title = false, space = false;
    const std::string low = lower(html);

    auto flush = [&] {
        if (!text.empty()) {
            doc.runs.push_back({style, decode(text), href, block});
            block = false;
        }
        text.clear();
    };
    auto brk = [&] { flush(); block = true; space = false; };

    for (std::size_t i = 0; i < html.size();) {
        if (html.compare(i, 4, "<!--") == 0) {
            const auto end = html.find("-->", i + 4);
            i = end == std::string::npos ? html.size() : end + 3;
            continue;
        }
        const bool tag_start = html[i] == '<' && i + 1 < html.size() &&
                               (std::isalpha(static_cast<unsigned char>(html[i + 1])) || html[i + 1] == '/' || html[i + 1] == '!' || html[i + 1] == '?');
        if (!tag_start) {
            const char c = html[i++];
            if (in_title) { doc.title += std::isspace(static_cast<unsigned char>(c)) ? ' ' : c; continue; }
            if (style == HtmlRun::Pre) {
                if (c == '\n') { if (text.empty()) text = " "; brk(); }
                else if (c != '\r') text += c;
                continue;
            }
            if (std::isspace(static_cast<unsigned char>(c))) { space = true; continue; }
            if (space && !(block && text.empty())) text += ' ';
            space = false;
            text += c;
            continue;
        }
        const auto close = html.find('>', i);
        const std::string tag = html.substr(i + 1, close == std::string::npos ? std::string::npos : close - i - 1);
        i = close == std::string::npos ? html.size() : close + 1;
        const bool end = !tag.empty() && tag[0] == '/';
        std::string name;
        for (std::size_t k = end ? 1 : 0; k < tag.size() && std::isalnum(static_cast<unsigned char>(tag[k])); ++k) name += static_cast<char>(std::tolower(static_cast<unsigned char>(tag[k])));

        if (!end && (name == "script" || name == "style" || name == "noscript" || name == "svg")) {
            const auto stop = low.find("</" + name, i);
            i = stop == std::string::npos ? html.size() : stop;
        } else if (name == "title") {
            in_title = !end;
        } else if (name == "a") {
            flush();
            href = end ? "" : attribute(tag, "href");
        } else if (name.size() == 2 && name[0] == 'h' && name[1] >= '1' && name[1] <= '6') {
            brk();
            style = end ? HtmlRun::Body : HtmlRun::Heading;
        } else if (name == "li") {
            brk();
            style = end ? HtmlRun::Body : HtmlRun::Bullet;
        } else if (name == "pre") {
            brk();
            style = end ? HtmlRun::Body : HtmlRun::Pre;
        } else if (name == "p" || name == "div" || name == "br" || name == "tr" || name == "ul" || name == "ol" || name == "table" ||
                   name == "section" || name == "article" || name == "header" || name == "footer" || name == "hr" || name == "blockquote" ||
                   name == "dt" || name == "dd" || name == "nav" || name == "form") {
            brk();
        } else if (name == "td" || name == "th") {
            space = true;
        }
    }
    flush();
    doc.title = decode(doc.title);
    return doc;
}

} // namespace brians::ipados
