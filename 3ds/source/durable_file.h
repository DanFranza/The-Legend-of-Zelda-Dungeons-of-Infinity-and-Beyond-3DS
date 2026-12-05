#ifndef DOI_DURABLE_FILE_H
#define DOI_DURABLE_FILE_H
#include <stdbool.h>
#include <stddef.h>

typedef bool (*DurableValidator)(const void *data, size_t size, void *context);
/* Two checksummed, numbered generations are authoritative; path remains a
   legacy-format mirror. No replacing rename is needed to commit a generation. */
bool durable_write(const char *path, const void *data, size_t size, DurableValidator valid, void *context);
bool durable_read(const char *path, void *data, size_t capacity, size_t *size, DurableValidator valid, void *context);
/* A persisted tombstone prevents recovery from resurrecting a consumed save. */
bool durable_remove(const char *path);
bool durable_exists(const char *path);
/* Read immediately after durable_read/load: true if the canonical mirror
   was missing/corrupt/stale and a checked generation supplied the result. */
bool durable_last_recovered(void);
#endif
