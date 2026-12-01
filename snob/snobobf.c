#include <stddef.h>
#include "snob.h"
#include "snobpriv.h"
//#include "pcre.h"
#include "snobnames.h"

// TODO: eliminate
static int snob_fileobf(const dirinfo_t *dirinfo, procdata_t *procdata)
{
    int err;
    err = snob_fileproc(dirinfo, procdata);
    return err;
}


static int snob_dirobf(dirinfo_t *dirinfo, void *data)
{
    procdata_t *procdata = data;
    const char *searchspec;
    fsearch_t *fsearch;
    const char *filename; //without directory path
    int err;
    const char *dstname;

    (void)dirinfo; //unused

    if(dirinfo->parent == NULL) {
        //top level dirs get their names from arguments
        searchspec = filespec_str(procdata->fsrc);
        dstname = filespec_str(procdata->fdst);
    }
    else {
        searchspec = filespec_join(procdata->fsrc, dirinfo->dirname);
        dstname = filespec_join(procdata->fdst, dirinfo->dirname);
    }
    if(searchspec == NULL || dstname == NULL) {
        //destruction of filespecs is well upstairs
        return SNOBERR_NOMEM;
    }

    snob_log0(procdata, SNOBEVENT_DIR_ENTER);
    searchspec = filespec_join(procdata->fsrc, fsearch_all);
    if(searchspec == NULL) {
        return SNOBERR_NOMEM;
    }
    err = fsearch_init(&fsearch, searchspec, FSEARCH_FILE);
    filespec_shrink(procdata->fsrc);  //don't need to search anymore
    
    if(err == SNOBERR_OK) {
        err = snob_mkdir(dstname);
    }


    //we are set up for the pair of directories corresponding to dirinfo
    if(err == SNOBERR_OK) {
        while((filename = fsearch_getname(fsearch)) != NULL) {
            //process the filename
            if(err == SNOBERR_OK) {
                const char *fname = filespec_join(procdata->fsrc, filename);
                if(fname == NULL) {
                    err = SNOBERR_NOMEM;
                }
                else {
                    dstname = filespec_join(procdata->fdst, filename);
                    if(dstname == NULL) {
                        err = SNOBERR_NOMEM;
                    }
                    else {
                        procdata->basename = filename;
                        err = snob_fileobf(dirinfo, procdata);
                    }
                    //remove current filename from filespecs
                    filespec_shrink(procdata->fdst);
                    filespec_shrink(procdata->fsrc);
                }
            }
        }
    }
    fsearch_delete(fsearch);
    
    return snob_seterr(err, procdata, dstname, 0, 0);
}

static int dir_leave(dirinfo_t *dirinfo, void *data)
{
    procdata_t *procdata = data;
	(void)dirinfo; /* unused but the signature must comply*/
    /*remove current dirname from filespecs*/
    snob_log0(procdata, SNOBEVENT_DIR_LEAVE);
    filespec_shrink(procdata->fdst);
    filespec_shrink(procdata->fsrc);
    return SNOBERR_OK;
}

int snob_obf(dirinfo_t *root, procdata_t *procdata)
{
    int err;
    snob_log0(procdata, SNOBEVENT_OBFUSCATE_START);
    err = snob_tree_iter(root, snob_dirobf, dir_leave, procdata);
    return err;
}
