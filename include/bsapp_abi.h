#pragma once
#include <stdint.h>

/*
 * The .bsapp plugin interface (C ABI, no C++ or ImGui needed).
 *
 * Export:
 *   const BsAppDescriptor* bsapp_get_descriptor(void);              required
 *   void bsapp_render_frame(float width, float height, float dt);   required to show anything
 *   void bsapp_attach_host(const BsAppHost* host);                  version 2: called once, before the first frame
 *
 * Coordinates are in points from the top left of the app's area. Colors are 0xRRGGBBAA.
 * The host pointer and its functions may be used only inside bsapp_render_frame.
 */

#ifdef __cplusplus
extern "C" {
#endif

#define BSAPP_ABI_VERSION 2
#define BSAPP_ABI_OLDEST_SUPPORTED 1

typedef struct BsAppDescriptor {
    uint32_t abi_version;
    const char* bundle_id;
    const char* display_name;
    const char* version;
    int supports_tablet_stage;
} BsAppDescriptor;

typedef struct BsAppHost {
    uint32_t struct_size;       /* sizeof(BsAppHost) in the host; later versions only add fields */
    const char* container_path; /* a private folder for this app's files */
    void (*fill_rect)(float x, float y, float w, float h, float radius, uint32_t rgba);
    void (*line)(float x0, float y0, float x1, float y1, float thickness, uint32_t rgba);
    void (*circle)(float cx, float cy, float r, uint32_t rgba);
    void (*text)(float x, float y, float size, uint32_t rgba, const char* utf8);
    float (*text_width)(float size, const char* utf8);
    /* Draws a button and returns 1 in the frame it is tapped. id must be unique in the app. */
    int (*button)(const char* id, float x, float y, float w, float h, const char* label, uint32_t rgba);
    /* Returns 1 while a finger or pen is down in the app's area; always sets the position. */
    int (*pointer)(float* x, float* y);
    /* Characters typed this frame while the app has focus, UTF-8. Backspace is \b, Enter is \n. */
    const char* (*typed_text)(void);
} BsAppHost;

typedef const BsAppDescriptor* (*BsAppGetDescriptorFn)(void);
typedef void (*BsAppRenderFrameFn)(float width, float height, float dt);
typedef void (*BsAppAttachHostFn)(const BsAppHost* host);

#ifdef __cplusplus
}
#endif
