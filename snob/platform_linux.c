typedef struct platform_linux_guard platform_linux_guard;

#ifdef __linux__

/* Linux filesystem operations and executable path discovery.
 * API matches platform_win.c, including filename lifetime and no-match behavior.
 */
#define _POSIX_C_SOURCE 200809L
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <dirent.h>
#include <fnmatch.h>
#include <sys/stat.h>
#include <fcntl.h>
#include "snob.h"
#include "snobpriv.h"

char *snob_getcwd(void)
{
    /* GNU/POSIX extension; the returned buffer is malloc'd. */
    return getcwd(NULL, 0);
}

int snob_chdir(const char *dir)
{
    if(dir == NULL || dir[0] == 0 || chdir(dir) != 0)
        return SNOBERR_BADDIR;
    return SNOBERR_OK;
}

int snob_isfile(const char *fname)
{
    /* Match the original _access() semantics: existence, not regular-file type. */
    return access(fname, F_OK) == 0;
}

int snob_mkdir(const char *dir)
{
    return mkdir(dir, 0777) == 0 ? SNOBERR_OK : SNOBERR_BADDIR;
}

int snob_extcmp(const char *ext1, const char *ext2)
{
    return strcmp(ext1, ext2);
}

int snob_filenamecmp(const char *fname1, const char *fname2)
{
    return strcmp(fname1, fname2);
}

const char fsearch_all[] = "*";

struct fsearch_t {
    DIR *handle;
    char *pattern;
    unsigned int attrib;
    int current_isdir;
};

int fsearch_init(fsearch_t **out, const char *pattern, unsigned int dir)
{
    fsearch_t *fs;
    const char *last_slash;
    char *dirname;
    size_t prefix_len;
    if(out == NULL || pattern == NULL)
        return SNOBERR_SEARCH;
    *out = NULL;

    last_slash = strrchr(pattern, '/');
    if(last_slash != NULL) {
        prefix_len = (size_t)(last_slash - pattern);
        /* A leading '/' is a root directory, not an empty directory. */
        dirname = snob_malloc(prefix_len ? prefix_len + 1 : 2);
        if(dirname == NULL) return SNOBERR_NOMEM;
        if(prefix_len) {
            memcpy(dirname, pattern, prefix_len);
            dirname[prefix_len] = 0;
        } else {
            strcpy(dirname, "/");
        }
    } else {
        dirname = snob_strdup(".");
        if(dirname == NULL) return SNOBERR_NOMEM;
    }
    fs = snob_malloc(sizeof(*fs));
    if(fs == NULL) {
        snob_free(dirname);
        return SNOBERR_NOMEM;
    }
    fs->pattern = snob_strdup(last_slash ? last_slash + 1 : pattern);
    fs->handle = NULL;
    fs->attrib = dir;
    fs->current_isdir = 0;
    if(fs->pattern == NULL) {
        snob_free(dirname);
        snob_free(fs);
        return SNOBERR_NOMEM;
    }
    fs->handle = opendir(dirname);
    snob_free(dirname);
    if(fs->handle == NULL) {
        int saved_errno = errno;
        snob_free(fs->pattern);
        snob_free(fs);
        /* _findfirst() reports ENOENT for an empty search. */
        return (saved_errno == ENOENT || saved_errno == ENOTDIR)
            ? SNOBERR_OK : SNOBERR_SEARCH;
    }
    *out = fs;
    return SNOBERR_OK;
}

const char *fsearch_getname(fsearch_t *fs)
{
    struct dirent *entry;
    if(fs == NULL || fs->handle == NULL) return NULL;
    while((entry = readdir(fs->handle)) != NULL) {
        struct stat st;
        int isdir;
        if(strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;
        if(fnmatch(fs->pattern, entry->d_name, 0) != 0)
            continue;
        /* Enumerate project trees without following links.  API/header
         * scavenging may additionally follow links to regular files,
         * never directory links (which could introduce cycles).
         */
        if(fstatat(dirfd(fs->handle), entry->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0)
            continue;
        if(S_ISLNK(st.st_mode)) {
            if((fs->attrib & FSEARCH_FOLLOW_FILE_LINK) == 0 ||
               (fs->attrib & FSEARCH_FILE) == 0)
                continue;
            if(fstatat(dirfd(fs->handle), entry->d_name, &st, 0) != 0 ||
               !S_ISREG(st.st_mode))
                continue; /* dangling/circular link, or linked directory */
        }
        isdir = S_ISDIR(st.st_mode);
        if(!isdir && !S_ISREG(st.st_mode))
            continue;
        if((fs->attrib & (isdir ? FSEARCH_SUBDIR : FSEARCH_FILE)) == 0)
            continue;
        fs->current_isdir = isdir;
        return entry->d_name;
    }
    return NULL;
}

int fsearch_isdir(fsearch_t *fs)
{
    return fs != NULL && fs->current_isdir;
}

void fsearch_delete(fsearch_t *fs)
{
    if(fs != NULL) {
        if(fs->handle != NULL) closedir(fs->handle);
        snob_free(fs->pattern);
        snob_free(fs);
    }
}

char *getArgv0(void)
{
    size_t capacity = 256;
    char *buffer = NULL;
    for(;;) {
        char *grown;
        ssize_t count;
        if(capacity > (size_t)-1 / 2) {
            snob_free(buffer);
            return NULL;
        }
        grown = snob_realloc(buffer, capacity);
        if(grown == NULL) {
            snob_free(buffer);
            return NULL;
        }
        buffer = grown;
        count = readlink("/proc/self/exe", buffer, capacity - 1);
        if(count < 0) {
            snob_free(buffer);
            return NULL;
        }
        if((size_t)count < capacity - 1) {
            buffer[count] = '\0';
            return buffer;
        }
        capacity *= 2;
    }
}

#endif //__linux__
