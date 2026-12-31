#include "bsapp_abi.h"
#include "calculator_core.hpp"
#include <algorithm>
#include <string>

static const BsAppDescriptor kDesc = {
    BSAPP_ABI_VERSION,
    "org.brianssoftware.calculator.bsapp",
    "Calculator",
    "2.0.0",
    1
};

static const BsAppHost* g_host = nullptr;
static CalculatorCore g_calc;

extern "C" const BsAppDescriptor* bsapp_get_descriptor(void) {
    return &kDesc;
}

extern "C" void bsapp_attach_host(const BsAppHost* host) {
    g_host = host;
}

extern "C" void bsapp_render_frame(float width, float height, float dt) {
    (void)dt;
    if (!g_host) return;
    const float w = std::min(width, 460.0f), x0 = (width - w) / 2, gap = 8;
    const float read_h = std::min(110.0f, height * 0.22f);
    g_host->fill_rect(x0, 0, w, read_h, 12, 0x12161FFF);
    const std::string shown = g_calc.display();
    float size = read_h * 0.5f;
    while (size > 14 && g_host->text_width(size, shown.c_str()) > w - 32) size *= 0.9f;
    g_host->text(x0 + w - 16 - g_host->text_width(size, shown.c_str()), (read_h - size) / 2, size, 0xF2F5FAFF, shown.c_str());

    struct Key { const char* label; char press; };
    static const Key keys[5][4] = {
        {{"C", 'C'}, {"+/-", 'n'}, {"%", '%'}, {"/", '/'}},
        {{"7", '7'}, {"8", '8'}, {"9", '9'}, {"x", '*'}},
        {{"4", '4'}, {"5", '5'}, {"6", '6'}, {"-", '-'}},
        {{"1", '1'}, {"2", '2'}, {"3", '3'}, {"+", '+'}},
        {{"0", '0'}, {".", '.'}, {"Del", '\b'}, {"=", '='}}};
    const float kw = (w - 3 * gap) / 4, kh = (height - read_h - 6 * gap) / 5;
    for (int r = 0; r < 5; ++r) {
        for (int c = 0; c < 4; ++c) {
            const Key& k = keys[r][c];
            uint32_t color = 0x3C4354FF;
            if (c == 3) color = k.press == g_calc.pending() && k.press ? 0xFFC46BFF : 0xF0902AFF;
            else if (r == 0) color = 0x5D667AFF;
            const char id[2] = {k.press == '\b' ? 'd' : k.press, 0};
            const float x = x0 + static_cast<float>(c) * (kw + gap), y = read_h + gap + static_cast<float>(r) * (kh + gap);
            if (g_host->button(id, x, y, kw, kh, k.label, color)) g_calc.press(k.press);
        }
    }
    for (const char* t = g_host->typed_text(); *t; ++t) {
        const char c = *t == '\n' ? '=' : *t == 'x' ? '*' : *t == 'c' ? 'C' : *t;
        if ((c >= '0' && c <= '9') || c == '.' || c == '+' || c == '-' || c == '*' || c == '/' || c == '=' || c == '%' || c == '\b' || c == 'C') g_calc.press(c);
    }
}
