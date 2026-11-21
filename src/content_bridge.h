#ifndef CTTR_CONTENT_BRIDGE_H
#define CTTR_CONTENT_BRIDGE_H

#include <windows.h>

/* Install an optional completed content pack over the original disc files. */
void cttr_content_init(void);
/* Entitlements supplied by a complete installed pack. */
int cttr_content_enabled(void);
int cttr_content_level_available(const char *name);
int cttr_content_vehicle_available(const char *name);
/* Returns zero when the original disc mapping should be used. */
int cttr_content_translate(const char *guest_path, WCHAR *host_path, DWORD capacity);

#endif
