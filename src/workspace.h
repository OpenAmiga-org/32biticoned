#ifndef WORKSPACE_H
#define WORKSPACE_H

/* Helpers shared by workspace.cpp and explorer.cpp. */

#include <intuition/intuition.h>
#include <dos/dos.h>

int Ask(struct Window *win, const char *text, const char *gadgets, APTR arg);
BPTR QuietLock(const char *path);
BOOL FullName(const char *path, char *out, int32 size);
BOOL Exists(const char *path);
BOOL WriteSafely(const char *path, const void *data, int32 len);
BOOL ReplaceFile(const char *tmp, const char *path);
BOOL DeleteTree(const char *path, int depth);   /* a drawer and all in it */
void FreeThumbs(BOOL all);      /* the explorer's images (thumbs.cpp) */
void ThumbsSharedChanged();     /* a shared layer's file was written */

#endif
