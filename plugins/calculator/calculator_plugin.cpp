#include "bsapp_abi.h"

static const BsAppDescriptor kDesc = {
    BSAPP_ABI_VERSION,
    "org.brianssoftware.calculator.bsapp",
    "Calculator (.bsapp)",
    "1.0.0",
    1
};

extern "C" const BsAppDescriptor* bsapp_get_descriptor(void) {
    return &kDesc;
}

extern "C" void bsapp_render_frame(float width, float height, float dt) {
    (void)width;
    (void)height;
    (void)dt;
}
