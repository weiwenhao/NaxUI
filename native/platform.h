// Platform/backend capability contract shared by native builds.

#ifndef NAXUI_PLATFORM_H
#define NAXUI_PLATFORM_H

#ifdef __cplusplus
extern "C" {
#endif

const char *nu_backend_name(void);
int nu_backend_runtime_verified(void);

#ifdef __cplusplus
}
#endif

#endif
