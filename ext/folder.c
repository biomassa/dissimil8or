#include "ext.h"

/* Paths in the active folder on the card. */

#define DRIVE                 "1:"
#define DRIVE_BYTES           2u

static u32 active_name(char *out)
{
    const char *folder = (const char *)ACTIVE_FOLDER_NAME;
    u32 length = 0;
    while (length < ACTIVE_FOLDER_BYTES - 1 && folder[length]) { out[length] = folder[length]; ++length; }
    out[length] = 0;
    return length;
}

static int name_valid(const u8 *name, u32 bytes)
{
    if (!bytes || bytes >= ZONE_NAME_BYTES || (name[0] == '.' && (bytes == 1 || (bytes == 2 && name[1] == '.')))) return 0;
    for (u32 i = 0; i < bytes; ++i)
        if (name[i] < ' ' || name[i] == '/' || name[i] == '\\' || name[i] == ':') return 0;
    return 1;
}

static u32 join(char *path, u32 length, const u8 *name, u32 bytes)
{
    path[length] = '/';
    memcpy(path + length + 1, name, bytes);
    path[length + 1 + bytes] = 0;
    return length + 1 + bytes;
}

/* A file of the active folder: where takes are written and the saved preset
 * looks for its samples. */
u32 folder_path(char *path, const u8 *name, u32 bytes)
{
    memcpy(path, DRIVE "/", DRIVE_BYTES + 1);
    u32 length = active_name(path + DRIVE_BYTES + 1);
    if (!length || !name_valid(name, bytes)) return 0;
    join(path, DRIVE_BYTES + 1 + length, name, bytes);
    return 1;
}
