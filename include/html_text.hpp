#pragma once
#include <string>
#include <vector>

namespace brians::ipados {

struct HtmlRun {
    enum Style { Body, Heading, Bullet, Pre } style = Body;
    std::string text;
    std::string href; // set on links
    bool new_block = false;
};

struct HtmlDoc {
    std::string title;
    std::vector<HtmlRun> runs;
};

// Reader-style view of a page: headings, paragraphs, lists and links. No scripts, no CSS.
HtmlDoc read_html(const std::string& html);

} // namespace brians::ipados
