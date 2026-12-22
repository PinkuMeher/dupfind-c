/*
 * dupfind - find duplicate files, safely.
 *
 * Scans a directory tree, groups files that have the same size and the
 * same FNV-1a 64-bit hash, and reports how much space the extra copies
 * take. dupfind never deletes anything: it only reports, so you decide
 * what to remove.
 *
 * Usage: dupfind [directory] [--min-size <bytes|KB|MB|GB>]
 */

#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <dirent.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct {
    char *path;
    uint64_t size;
    uint64_t hash;
    bool hashed;
} Entry;

typedef struct {
    Entry *items;
    size_t count;
    size_t capacity;
} EntryList;

static void die(const char *message)
{
    fprintf(stderr, "dupfind: %s\n", message);
    exit(EXIT_FAILURE);
}

static char *xstrdup(const char *text)
{
    size_t length = strlen(text) + 1;
    char *copy = malloc(length);
    if (copy == NULL) {
        die("out of memory");
    }
    memcpy(copy, text, length);
    return copy;
}

static void list_push(EntryList *list, const char *path, uint64_t size)
{
    if (list->count == list->capacity) {
        size_t new_capacity = list->capacity == 0 ? 64 : list->capacity * 2;
        Entry *grown = realloc(list->items, new_capacity * sizeof *grown);
        if (grown == NULL) {
            die("out of memory");
        }
        list->items = grown;
        list->capacity = new_capacity;
    }
    list->items[list->count].path = xstrdup(path);
    list->items[list->count].size = size;
    list->items[list->count].hash = 0;
    list->items[list->count].hashed = false;
    list->count++;
}

/* Join "dir/name" without producing a double slash. Caller frees. */
static char *join_path(const char *dir, const char *name)
{
    size_t dir_len = strlen(dir);
    size_t name_len = strlen(name);
    bool slash = dir_len > 0 && dir[dir_len - 1] != '/';
    char *joined = malloc(dir_len + (slash ? 1 : 0) + name_len + 1);
    if (joined == NULL) {
        die("out of memory");
    }
    memcpy(joined, dir, dir_len);
    size_t at = dir_len;
    if (slash) {
        joined[at++] = '/';
    }
    memcpy(joined + at, name, name_len + 1);
    return joined;
}

/* Recursively collect regular files. Symlinks are not followed, and
 * ".git" directories are skipped so repositories scan cleanly. */
static void scan_directory(EntryList *list, const char *dir,
                           uint64_t min_size)
{
    DIR *handle = opendir(dir);
    if (handle == NULL) {
        fprintf(stderr, "dupfind: warning: cannot read directory %s\n", dir);
        return;
    }

    struct dirent *entry;
    while ((entry = readdir(handle)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 ||
            strcmp(entry->d_name, "..") == 0 ||
            strcmp(entry->d_name, ".git") == 0) {
            continue;
        }
        char *path = join_path(dir, entry->d_name);
        struct stat info;
        if (lstat(path, &info) != 0) {
            free(path);
            continue;
        }
        if (S_ISDIR(info.st_mode)) {
            scan_directory(list, path, min_size);
        } else if (S_ISREG(info.st_mode) &&
                   (uint64_t)info.st_size >= min_size &&
                   info.st_size > 0) {
            list_push(list, path, (uint64_t)info.st_size);
        }
        free(path);
    }
    closedir(handle);
}

/* FNV-1a 64-bit: tiny, fast, and good enough to spot identical copies. */
static bool hash_file(Entry *entry)
{
    FILE *file = fopen(entry->path, "rb");
    if (file == NULL) {
        return false;
    }
    uint64_t hash = UINT64_C(1469598103934665603);
    unsigned char buffer[8192];
    size_t read;
    while ((read = fread(buffer, 1, sizeof buffer, file)) > 0) {
        for (size_t i = 0; i < read; i++) {
            hash ^= buffer[i];
            hash *= UINT64_C(1099511628211);
        }
    }
    bool ok = ferror(file) == 0;
    fclose(file);
    if (ok) {
        entry->hash = hash;
        entry->hashed = true;
    }
    return ok;
}

static int compare_entries(const void *a, const void *b)
{
    const Entry *left = a;
    const Entry *right = b;
    if (left->size != right->size) {
        return left->size < right->size ? 1 : -1; /* Largest first. */
    }
    if (left->hash != right->hash) {
        return left->hash < right->hash ? -1 : 1;
    }
    return strcmp(left->path, right->path);
}

static void print_size(uint64_t bytes)
{
    static const char *units[] = {"B", "KB", "MB", "GB", "TB"};
    double value = (double)bytes;
    size_t unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        unit++;
    }
    if (unit == 0) {
        printf("%" PRIu64 " B", bytes);
    } else {
        printf("%.1f %s", value, units[unit]);
    }
}

static bool parse_size(const char *text, uint64_t *out)
{
    char *end = NULL;
    double value = strtod(text, &end);
    if (end == text || value < 0) {
        return false;
    }
    uint64_t multiplier = 1;
    if (end != NULL && *end != '\0') {
        char suffix[3] = {0, 0, 0};
        suffix[0] = (char)toupper((unsigned char)end[0]);
        suffix[1] = (char)toupper((unsigned char)end[1]);
        if (strcmp(suffix, "KB") == 0 || strcmp(suffix, "K") == 0) {
            multiplier = UINT64_C(1024);
        } else if (strcmp(suffix, "MB") == 0 || strcmp(suffix, "M") == 0) {
            multiplier = UINT64_C(1024) * 1024;
        } else if (strcmp(suffix, "GB") == 0 || strcmp(suffix, "G") == 0) {
            multiplier = UINT64_C(1024) * 1024 * 1024;
        } else if (strcmp(suffix, "B") != 0) {
            return false;
        }
    }
    *out = (uint64_t)(value * (double)multiplier);
    return true;
}

static void print_usage(FILE *out)
{
    fprintf(out,
            "dupfind - find duplicate files (report only, never deletes)\n"
            "\n"
            "Usage:\n"
            "  dupfind [directory] [--min-size <size>]\n"
            "\n"
            "Examples:\n"
            "  dupfind ~/Downloads\n"
            "  dupfind . --min-size 1MB\n"
            "\n"
            "Files are grouped by size first, then confirmed with an\n"
            "FNV-1a hash, so only same-sized files are ever read.\n");
}

int main(int argc, char **argv)
{
    const char *root = ".";
    uint64_t min_size = 1;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(stdout);
            return EXIT_SUCCESS;
        } else if (strcmp(argv[i], "--min-size") == 0 && i + 1 < argc) {
            if (!parse_size(argv[++i], &min_size)) {
                fprintf(stderr, "dupfind: invalid size, try 500KB or 2MB\n");
                return EXIT_FAILURE;
            }
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "dupfind: unknown option \"%s\"\n", argv[i]);
            return EXIT_FAILURE;
        } else {
            root = argv[i];
        }
    }

    struct stat root_info;
    if (stat(root, &root_info) != 0 || !S_ISDIR(root_info.st_mode)) {
        fprintf(stderr, "dupfind: \"%s\" is not a readable directory\n", root);
        return EXIT_FAILURE;
    }

    EntryList list = {0};
    scan_directory(&list, root, min_size);

    /* Only files that share a size with another file can be duplicates,
     * so sort by size and hash just those candidates. */
    qsort(list.items, list.count, sizeof(Entry), compare_entries);
    for (size_t i = 0; i < list.count;) {
        size_t j = i + 1;
        while (j < list.count && list.items[j].size == list.items[i].size) {
            j++;
        }
        if (j - i > 1) {
            for (size_t k = i; k < j; k++) {
                hash_file(&list.items[k]);
            }
        }
        i = j;
    }
    qsort(list.items, list.count, sizeof(Entry), compare_entries);

    size_t groups = 0;
    uint64_t reclaimable = 0;
    for (size_t i = 0; i < list.count;) {
        size_t j = i + 1;
        while (j < list.count && list.items[j].size == list.items[i].size &&
               list.items[j].hashed && list.items[i].hashed &&
               list.items[j].hash == list.items[i].hash) {
            j++;
        }
        if (list.items[i].hashed && j - i > 1) {
            groups++;
            reclaimable += list.items[i].size * (uint64_t)(j - i - 1);
            printf("\nDuplicate group (%zu copies, ", j - i);
            print_size(list.items[i].size);
            printf(" each):\n");
            for (size_t k = i; k < j; k++) {
                printf("  %s\n", list.items[k].path);
            }
        }
        i = j;
    }

    printf("\nScanned %zu files in %s. ", list.count, root);
    if (groups == 0) {
        printf("No duplicates found.\n");
    } else {
        printf("Found %zu duplicate group%s; extra copies take ", groups,
               groups == 1 ? "" : "s");
        print_size(reclaimable);
        printf(".\nNothing was deleted - review the groups above and "
               "remove copies yourself.\n");
    }

    for (size_t i = 0; i < list.count; i++) {
        free(list.items[i].path);
    }
    free(list.items);
    return EXIT_SUCCESS;
}
