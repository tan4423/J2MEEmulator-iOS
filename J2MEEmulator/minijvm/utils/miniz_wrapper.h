#ifndef __TINY_JVM_MINIZ_WRAPPER_H__
#define __TINY_JVM_MINIZ_WRAPPER_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "bytebuf.h"
#include "arraylist.h"
#include "utf8_string.h"
#if defined(__APPLE__) || defined(__linux__)
#include <sys/stat.h>
#endif

s32 zip_loadfile(char const *jarpath, char const *filename, ByteBuf *buf);

// Bounded read-only classpath cache, never used by mutable ZIP APIs.
s32 zip_classpath_loadfile(const char *jarpath, const char *filename, ByteBuf *buf);
// Optional outcome: 0 normal/fallback/error, 1 verified byte hit,
// 2 verified negative lookup hit. Identical load result and ownership.
s32 zip_classpath_loadfile_profiled(const char *jarpath, const char *filename, ByteBuf *buf, int *hit_kind);
#if defined(__APPLE__) || defined(__linux__)
// Same-call metadata from classpath directory classification; the reader
// still checks archive identity after extraction/cache copy.
s32 zip_classpath_loadfile_stat(const char *jarpath, const char *filename, ByteBuf *buf, int *hit_kind, const struct stat *initial);
#endif
s32 zip_classpath_get_file_index(const char *jarpath,const char *filename);
s64 zip_classpath_get_file_unzip_size(const char *jarpath,const char *filename);
void zip_classpath_cache_trim(void);
void zip_classpath_cache_invalidate(const char *jarpath);
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
/* Experimental raw entry persistence: only the isolated desktop fixture.
 * Return positive entry count on success, -1 for unavailable/invalid. */
int zip_classpath_cache_pack_save(const char *jarpath, const char *packpath);
int zip_classpath_cache_pack_load(const char *jarpath, const char *packpath);
#endif
// Bounded native staging, Java allocation after releasing the cache lock.
s32 zip_classpath_loadfile_alloc(const char *jarpath, const char *filename,
                                void *(*allocate)(s32, void *), void *context,
                                int *hit_kind, u32 *hit_bytes);

s32 zip_loadfile_to_mem(char const *jarpath, char const *filename, c8 *buf, s64 bufsize);

/* Resolve and extract from a single reader into a caller-owned destination.
 * allocate(size, context) is called only for a valid, representable entry.
 * Return nonzero on failure; caller owns any destination it allocated. */
s32 zip_loadfile_alloc(const char *jarpath, const char *filename,
                       void *(*allocate)(s32 size, void *context), void *context);

s64 zip_get_file_unzip_size(char const *jarpath, char const *filename);

s32 zip_get_file_index(char const *jarpath, char const *filename);

s32 zip_savefile(char const *jarpath, char const *filename, ByteBuf *buf);

s32 zip_savefile_mem(char const *jarpath, char const *filename, char const *buf, int size);

ArrayList *zip_get_filenames(char *jarpath);

void zip_destroy_filenames_list(ArrayList *list);

s32 zip_filecount(char *jarpath);

s32 zip_is_directory(char *jarpath, int index);

s32 zip_compress(char *data, int size, ByteBuf *zip_data);

s32 zip_extract(char *zip_data, int size, ByteBuf *data);

s32 gzip_compress(char *data, int size, ByteBuf *gzip_data);

s32 gzip_extract(char *gzip_data, int size, ByteBuf *data);

#ifdef __cplusplus
}
#endif

#endif
