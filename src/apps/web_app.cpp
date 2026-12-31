#include "apps.hpp"
#include "html_text.hpp"
#include <algorithm>
#include <chrono>
#include <utility>
#include <vector>
#include <string>
#include <memory>
#include <future>

namespace brians::ipados {

namespace {
class WebApp final : public App {
public:
    using App::App;

    void draw(ImVec2 size, bool) override {
        if (load_.valid() && load_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) show(load_.get());
        ImGui::BeginDisabled(at_ <= 0);
        if (ui::button("web:back", "<", {38, 0})) { --at_; go(history_[static_cast<std::size_t>(at_)], false); }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(at_ + 1 >= static_cast<int>(history_.size()));
        if (ui::button("web:forward", ">", {38, 0})) { ++at_; go(history_[static_cast<std::size_t>(at_)], false); }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-60);
        const bool enter = ui::input("web:address", address_, "Address, such as example.com", ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if ((ui::button("web:go", "Go", {-1, 0}, ui::Tone::Primary) || enter) && !address_.empty()) go(address_, true);

        if (load_.valid()) {
            ui::text_dim("Loading " + ui::elide(address_, size.x * 0.7f));
        } else if (!page_.error.empty()) {
            ui::heading("This page did not open", 22);
            ImGui::TextWrapped("%s", page_.error.c_str());
        } else if (words_.empty() && doc_.runs.empty()) {
            ui::heading("BriansWeb", 26);
            ui::text_dim("A reader for plain http:// pages, running on the BriansSoftwareNet stack. It shows text, headings, lists and links. "
                         "It has no HTTPS, images or scripts, so most large sites will not open.");
            if (ui::button("web:example", "Open example.com", {0, 0}, ui::Tone::Primary)) go("example.com", true);
        } else {
            if (!doc_.title.empty()) ui::heading(ui::elide(doc_.title, size.x * 0.85f), 18);
            if (page_.status >= 400) ui::text_dim("The server answered with error " + std::to_string(page_.status) + ".");
            if (page_.truncated) ui::text_dim("This page is longer than 1 MB; only the start is shown.");
            reader();
        }
    }

    bool open_document(const std::string& p) override {
        const auto t = svc.storage.documents().read(p);
        if (!t) return false;
        WebPage w;
        w.ok = true;
        w.url = "http://localhost/";
        w.content_type = "text/html";
        w.body = *t;
        show(std::move(w));
        address_ = p;
        return true;
    }

private:
    struct Word { ImVec2 pos; float size; ImU32 color; int link; std::string text; float width; };

    void go(const std::string& url, bool record) {
        address_ = url;
        record_ = record;
        load_ = svc.net.fetch(url);
    }

    void show(WebPage p) {
        page_ = std::move(p);
        words_.clear();
        doc_ = {};
        wrap_ = -1;
        if (!page_.url.empty()) address_ = page_.url;
        if (record_) {
            history_.resize(static_cast<std::size_t>(at_ + 1));
            history_.push_back(address_);
            at_ = static_cast<int>(history_.size()) - 1;
            record_ = false;
        }
        if (!page_.ok) return;
        if (page_.content_type.empty() || page_.content_type.find("html") != std::string::npos) doc_ = read_html(page_.body);
        else if (page_.content_type.starts_with("text/") || page_.content_type.find("json") != std::string::npos) {
            std::size_t i = 0;
            while (i < page_.body.size()) {
                const auto e = std::min(page_.body.find('\n', i), page_.body.size());
                doc_.runs.push_back({HtmlRun::Pre, page_.body.substr(i, e - i), "", true});
                i = e + 1;
            }
        } else {
            page_.error = "This is a " + page_.content_type + " file, which BriansWeb cannot show.";
        }
    }

    // Lays the page out once per width; drawing then touches only what is on screen.
    void layout(float width) {
        wrap_ = width;
        words_.clear();
        links_.clear();
        float x = 0, y = 0, line = 0, indent = 0;
        ImFont* font = ImGui::GetFont();
        for (const auto& r : doc_.runs) {
            const float size = r.style == HtmlRun::Heading ? 23.0f : r.style == HtmlRun::Pre ? 14.5f : 17.0f;
            const float h = size * 1.4f;
            if (r.new_block) {
                y += line + (r.style == HtmlRun::Pre ? 0.0f : 9.0f);
                line = 0;
                indent = r.style == HtmlRun::Bullet ? 22.0f : 0.0f;
                x = indent;
                if (indent > 0) words_.push_back({{6, y}, size, ui::pal().text, -1, "-", 8});
            }
            int link = -1;
            if (!r.href.empty()) {
                links_.push_back(r.href);
                link = static_cast<int>(links_.size()) - 1;
            }
            std::size_t i = 0;
            while (i < r.text.size()) {
                std::size_t e = r.text.find(' ', i);
                e = e == std::string::npos ? r.text.size() : e + 1;
                std::string w = r.text.substr(i, e - i);
                i = e;
                float ww = font->CalcTextSizeA(size, 1e6f, 0, w.c_str()).x;
                if (x + ww > width && x > indent) { x = indent; y += line; line = 0; }
                // A single word wider than the page is cut into pieces.
                while (ww > width - indent && w.size() > 1) {
                    std::size_t cut = w.size() / 2;
                    while (cut > 1 && (static_cast<unsigned char>(w[cut]) & 0xC0) == 0x80) --cut;
                    while (cut > 1 && font->CalcTextSizeA(size, 1e6f, 0, w.substr(0, cut).c_str()).x > width - indent) {
                        cut /= 2;
                        while (cut > 1 && (static_cast<unsigned char>(w[cut]) & 0xC0) == 0x80) --cut;
                    }
                    const std::string piece = w.substr(0, cut);
                    words_.push_back({{x, y}, size, link >= 0 ? ui::pal().accent : ui::pal().text, link, piece, font->CalcTextSizeA(size, 1e6f, 0, piece.c_str()).x});
                    y += h;
                    w = w.substr(cut);
                    ww = font->CalcTextSizeA(size, 1e6f, 0, w.c_str()).x;
                }
                words_.push_back({{x, y}, size, link >= 0 ? ui::pal().accent : ui::pal().text, link, w, ww});
                x += ww;
                line = std::max(line, h);
            }
        }
        height_ = y + line + 20;
    }

    void reader() {
        ImGui::BeginChild("page");
        const float width = ImGui::GetContentRegionAvail().x - 8;
        if (width != wrap_ || theme_ != ui::pal().text) { theme_ = ui::pal().text; layout(width); }
        const ImVec2 o = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("text", {width, std::max(height_, 1.0f)});
        const bool hover = ImGui::IsItemHovered();
        const bool tap = ImGui::IsItemDeactivated() && ImGui::GetMouseDragDelta(0).x == 0 && ImGui::GetMouseDragDelta(0).y == 0;
        const ImVec2 m{ImGui::GetIO().MousePos.x - o.x, ImGui::GetIO().MousePos.y - o.y};
        const float top = ImGui::GetScrollY() - 40, bottom = top + ImGui::GetWindowHeight() + 80;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        int over = -1;
        for (const auto& w : words_) {
            if (w.pos.y < top) continue;
            if (w.pos.y > bottom) break;
            const ImVec2 p{o.x + w.pos.x, o.y + w.pos.y};
            dl->AddText(ImGui::GetFont(), w.size, p, w.color, w.text.c_str());
            if (w.link < 0) continue;
            dl->AddLine({p.x, p.y + w.size + 1}, {p.x + w.width, p.y + w.size + 1}, w.color);
            if (hover && m.x >= w.pos.x && m.x < w.pos.x + w.width && m.y >= w.pos.y && m.y < w.pos.y + w.size * 1.3f) over = w.link;
        }
        if (over >= 0) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        std::string next;
        if (over >= 0 && tap) {
            Url base;
            if (parse_url(page_.url, base)) next = resolve_link(base, links_[static_cast<std::size_t>(over)]);
        }
        ImGui::EndChild();
        if (!next.empty()) go(next, true);
    }

    std::string address_;
    std::vector<std::string> history_, links_;
    int at_ = -1;
    bool record_ = false;
    std::future<WebPage> load_;
    WebPage page_;
    HtmlDoc doc_;
    std::vector<Word> words_;
    float wrap_ = -1, height_ = 0;
    ImU32 theme_ = 0;
};
} // namespace

std::unique_ptr<App> make_web(AppServices& s) { return std::make_unique<WebApp>(s); }

} // namespace brians::ipados
