#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BSAPP_ABI_VERSION 1

typedef struct BsAppDescriptor {
    uint32_t abi_version;
    const char* bundle_id;
    const char* display_name;
    const char* version;
    int supports_tablet_stage;
} BsAppDescriptor;

typedef const BsAppDescriptor* (*BsAppGetDescriptorFn)(void);
typedef void (*BsAppRenderFrameFn)(float width, float height, float dt);

#ifdef __cplusplus
}
#endif
