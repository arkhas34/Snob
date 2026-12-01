typedef struct platform_win_guard platform_win_guard;

#ifdef _WIN32

/* Windows filesystem operations and executable path discovery.
 * Source: Snob-4/platform.c + windings.c.
 */
#include <stdlib.h>
#include <direct.h>
#include <io.h>
#include <errno.h>
#include <string.h>
#include "snob.h"
#include "snobpriv.h"

//Note: Does not handle drives or UNC's
char *snob_getcwd()
{
    char *cwd = _getcwd(NULL, 1);
    return cwd;
}

//Note: Does not handle drives or UNC's
int snob_chdir(const char *dir)
{
    if(dir == NULL || dir[0] == 0) {
        return SNOBERR_BADDIR;
    }
    if(_chdir(dir) == -1) {
        return SNOBERR_BADDIR;
    }
    return SNOBERR_OK;
}

int snob_isfile(const char *fname)
{
    return !_access(fname, 0);
}

//TODO: add a mode allowing reusing existing directories
int snob_mkdir(const char *dir)
{
    int err = _mkdir(dir);
    if(err == 0) {
        err = SNOBERR_OK;
    }
    else {
        err = SNOBERR_BADDIR; //file, directory, device?
    }
    return err;
}
        

//In Windows, extensions are case-insensitive
int snob_extcmp(const char *ext1, const char *ext2)
{
    return _stricmp(ext1, ext2);
}
//In Windows, filenames are case-insensitive
int snob_filenamecmp(const char *fname1, const char *fname2)
{
    return _stricmp(fname1, fname2);
}


static int isdots(const char *p)
{
	if(0==strcmp(p, ".")) {
		return 1;
	}
	if(0==strcmp(p, "..")) {
		return 1;
	}

	return 0;
}



const char fsearch_all[] = "*";


struct fsearch_t {
    long handle;
	struct _finddata_t fileinfo;
    //const char *dirbase;
    unsigned int attrib;
    int need_next;
};

int fsearch_init(fsearch_t **fsearch, const char *pattern, unsigned int dir)
{
    fsearch_t *fs = snob_malloc(sizeof(*fs));
    if(fs == NULL) {
        *fsearch = NULL;
        return SNOBERR_NOMEM;
    }
    fs->handle = _findfirst(pattern, &fs->fileinfo);
    if(fs->handle == -1) {
        snob_free(fs);
        *fsearch = NULL;
        return (errno==ENOENT)?SNOBERR_OK:SNOBERR_SEARCH;
    }
    fs->attrib = dir;
    fs->need_next = 0;
    *fsearch = fs;
    return SNOBERR_OK;
}

void fsearch_delete(fsearch_t *fsearch)
{
    if(fsearch != NULL) {
        _findclose(fsearch->handle);
        snob_free(fsearch);
    }
}

const char *fsearch_getname(fsearch_t *fsearch)
{
    if(fsearch == NULL) {
        return NULL;
    }

    for(;;) {
        if(fsearch->need_next) {
            if(0!=_findnext(fsearch->handle, &fsearch->fileinfo)) {
                return NULL; //no more matches
            }
        }
        fsearch->need_next = 1;
            
        if(!isdots(fsearch->fileinfo.name)) {
            unsigned int isdir = fsearch->fileinfo.attrib & _A_SUBDIR;
            if(isdir != 0) {
                isdir = FSEARCH_SUBDIR;
            }
            else {
                isdir = FSEARCH_FILE;
            }
            if((fsearch->attrib & isdir) != 0) {
                return fsearch->fileinfo.name;
            }
        }
    }
}

int fsearch_isdir(fsearch_t *fsearch)
{
    return fsearch->fileinfo.attrib & _A_SUBDIR;
}

#endif
