/* Configuration retrieval per file extension */
#include <stdlib.h>
#include <assert.h>
#include "snob.h"
#include "snobpriv.h"

static const char conf_prefix[] = CONFNAME_PREFIX;
static const char conf_suffix[] = CONFNAME_SUFFIX;

//Invent the filename for configuration;
//make sure it can be freed
static char *ext2conf(const char *ext)
{
    size_t len;
    char *fname;

    if(ext == NULL) {
        return NULL;
    }
    if(ext[0]=='.') {
        ++ext;
    }
    len = strlen(ext);
    fname = snob_malloc(sizeof(conf_prefix) + sizeof(conf_suffix) + len + 1);
    if(fname != NULL) {
        strcpy(fname, conf_prefix);
        strcat(fname, ext);
        strcat(fname, conf_suffix);
    }
    return fname;
}

//Check if the extension conf has been established in dirinfo
extinfolist_t *check_conf(const dirinfo_t *dirinfo, const char *ext)
{
    const extinfolist_t *list;
    for(list = dirinfo->extinfolist; list != NULL; list = list->next) {
        if(snob_extcmp(list->ext, ext) == 0) {
            return (extinfolist_t *)list; //cast const
        }
    }
    return NULL; //extension config not found in this dir
}

static extinfolist_t *extinfolist_create(const char *ext, extinfolist_t *next)
{
    extinfolist_t *e = snob_malloc(sizeof(*e));
    if(e != NULL) {
        e->exceptions = NULL;
        e->ext = snob_strdup(ext);
        if(e->ext == NULL) {
            snob_free(e);
            e = NULL;
        }
        else {
            e->next = next;
            e->flags = 0;
        }
    }
    return e;
}

static int extinfolist_add(dirinfo_t *dirinfo, const char *ext, confload_t *confload, unsigned int flags)
{
    //when linking, check that there is a conf to link in the first place
    extinfolist_t *extinfolist = extinfolist_create(ext, dirinfo->extinfolist);

    if(extinfolist == NULL) {
        if(confload->specific != NULL) {
            if((flags & SNOBEXT_OWNPROCMEM) != 0) {
                proclist_delete(confload->specific);
                //free all proc. list memory because the pointer will have no anchor 
                confload->specific = NULL;
            }
            /* But: common proclist is killed at the top.
               This is safe since we do not continue after an error.
            */
        }
        return SNOBERR_NOMEM;
    }

    //link specific proc
    extinfolist->dir_specific_proc = confload->specific;
    extinfolist->flags = flags;
    dirinfo->extinfolist = extinfolist;
    return SNOBERR_OK;
}

//TODO: Rewrite!!!
//Search for and load config file in the cwd (assumed matching with dirinfo) and up
//fill the pointer to the found or newly filled extinfolist
static int find_conf(dirinfo_t *dirinfo, procdata_t *procdata, const char *ext)
{
    int err = SNOBERR_OK;
    //errinfo_t *errinfo = &procdata->errinfo;
    confload_t *confload = &procdata->conf;
    dirinfo_t *orgdir = dirinfo; //original dir we came here with 
    char *fname = ext2conf(ext); //the filename we'll be looking for in this dir and up
    const char *pname; //pathname of the file fname
    filespec_t *fspec; //for browsing UP the directory tree
    int upcount = 0;
    extinfolist_t *e = NULL;
    int found = 0;

    confload->common = NULL;
    confload->specific = NULL; //meaning: no config found

    if(fname == NULL) {
        return SNOBERR_NOMEM;
    }

    procdata->basename = ext; //just for snob_log0
    snob_log0(procdata, SNOBEVENT_FINDCONF);
    procdata->basename = fname; //now it's correct

    assert(procdata->dirstack == NULL);
    fspec = filespec_copy(procdata->fsrc);
    if(fspec == NULL) {
        return SNOBERR_NOMEM;
    }

    procdata->nested = 0; //to control nestedness

    while(dirinfo != NULL) {
        //first, check if we already have the configuration
        e = check_conf(dirinfo, ext);
        if(e != NULL) {
            //in this case, common had been loaded, too
            confload->specific = e->dir_specific_proc;
            break; //found a loaded config
        }
        
        //we don't have a conf yet, check if there is a conf file there
        procdata->dirstack = strlist_init(filespec_str(fspec), NULL);
        if(procdata->dirstack == NULL) {
            err = SNOBERR_NOMEM;
        }
        else {
            pname = filespec_join(fspec, fname);
            if(pname == NULL) {
                err = SNOBERR_NOMEM;
            }
            else {
                if(snob_isfile(pname)) {
                    //found a config file
                    snob_log0(procdata, SNOBEVENT_CONF_FOUND);
                    err = snob_conf(pname, procdata);
                    found = 1;
                }
            }
            filespec_shrink(fspec); //remove filename from the path
            procdata->dirstack = strlist_pop(procdata->dirstack);
        }
        assert(procdata->dirstack == NULL);
        if(err != SNOBERR_OK || found) {
            break;
        }

        //If we got here, we need to shrink out the dirname, too
        filespec_shrink(fspec);

        upcount++;

        if(dirinfo->parent == NULL) {
            //we reached the top and found no config: get the default
            char *default_conf = snob_get_default_conf(fname);
            if(default_conf == NULL) {
                err = SNOBERR_NOMEM;
            }
            else {
                if(snob_isfile(default_conf)) {
                    char *default_dir = snob_get_default_dir();
                    if(default_dir == NULL) {
                        err = SNOBERR_NOMEM;
                    }
                    else {
                        procdata->dirstack = strlist_init(default_dir, NULL);
                        if(procdata->dirstack == NULL) {
                            err = SNOBERR_NOMEM;
                        }
                        else {
                            //snob_log(procdata, SNOBEVENT_CONF_FOUND, ext);
                            snob_log0(procdata, SNOBEVENT_CONF_FOUND);
                            err = snob_conf(default_conf, procdata);
                            procdata->dirstack = strlist_pop(procdata->dirstack);
                            assert(procdata->dirstack == NULL);
                        }
                        snob_free(default_dir);
                    }
                }
                else {
                    //there is no config for this type of file whatsoever
                    /* This may include .snob config files themselves,
                    intermediate files such as .obj.
                    Do not copy them by not including them.
                    */
                    snob_log0(procdata, SNOBEVENT_CONF_NOTFOUND);
                }
                snob_free(default_conf);
            }
            //it is important NOT to break so that snob_conf() error == 0 is seen
            if(err != SNOBERR_OK) {
                break;
            }
        }

        dirinfo = dirinfo->parent;
        assert(err == SNOBERR_OK);
    }
    
    assert(procdata->dirstack == NULL);
    //clean up
    filespec_delete(fspec);
    snob_free(fname);
    
    if(err == SNOBERR_OK) {
        unsigned int flags = SNOBEXT_OWNPROCMEM;
        if(dirinfo != NULL) {
            //we broke out of the while loop: config found
            if(e == NULL) {
                //newly added config
                err = extinfolist_add(dirinfo, ext, confload, flags);
            }
            flags = 0; //for orgdir, we borrow the proc list, whether new or not
        }
        //whether or not we found a config, add an entry to avoid repeated searches
        if(err == SNOBERR_OK /*&& upcount != 0*/) { //upcount is checked so that we don't add twice
            //link common proc once
            /* TODO:
            Same things may be added to common_proc. Look into it and eliminate if so
            */
            *orgdir->common_proc = proc_merge(*orgdir->common_proc, confload->common);
            
            err = extinfolist_add(orgdir, ext, confload, flags);
        }
    }

    return snob_seterr(err, procdata, ext, 0, 0);
}


//----------- public interface ------------------
//Checks if configuration file is already read and processed
//Reads it if not
int snob_config_ext(dirinfo_t *dirinfo, const char *ext, procdata_t *procdata)
{
    int err = SNOBERR_OK;
    confload_t *confload = &procdata->conf;

    //for speed, quickly check if the conf is already here
    procdata->extinfolist = check_conf(dirinfo, ext);
    if(procdata->extinfolist != NULL) {
        return SNOBERR_OK;
    }

    //no luck; find the right conf
    err = find_conf(dirinfo, procdata, ext);
    
    confload->common = *dirinfo->common_proc;

    return err;
}

//-----------------------------------------------
struct strlist_t {
    struct strlist_t *next;
    char *string;
};

strlist_t *strlist_init(const char *str, strlist_t *hook)
{
    size_t len = strlen(str);
    strlist_t *s = snob_malloc(sizeof(*s) + len+1);
    if(s != NULL) {
        s->string = (char *)(s+1);
        strcpy(s->string, str);
        s->next = hook;
    }
    return s;
}

const char *strlist_str(const strlist_t *strlist)
{
    return strlist->string;
}

static void strlist_delete(strlist_t *s)
{
    strlist_t *t;
    while(s != NULL) {
        t = s;
        s = s->next;
        snob_free(t);
    }
}
        
strlist_t *strlist_pop(strlist_t *s)
{
    strlist_t *t;
    if(s != NULL) {
        t = s;
        s = s->next;
        snob_free(t);
    }
    return s;
}
//----------------------------------------------------

//simple list implementation
int extinfo_add_exception(extinfolist_t *extinfo, const char *fname)
{
    strlist_t *str = strlist_init(fname, extinfo->exceptions);
    if(str == NULL) {
        return SNOBERR_NOMEM;
    }
    extinfo->exceptions = str;
    return SNOBERR_OK;
}

int extinfo_is_exception(const extinfolist_t *extinfo, const char *fname)
{
    strlist_t *str;
    for(str = extinfo->exceptions; str != NULL; str = str->next) {
        if(0 == snob_filenamecmp(str->string, fname)) {
            return 1; //found;
        }
    }
    return 0;
}




//--------------- deletion stuff ---------------
static void extinfo_delete(const extinfolist_t *extinfo)
{
    strlist_delete(extinfo->exceptions);
    if(extinfo->ext != NULL) {
        snob_free(extinfo->ext);
    }
    if(extinfo->dir_specific_proc != NULL && (extinfo->flags & SNOBEXT_OWNPROCMEM) != 0) {
        proclist_delete(extinfo->dir_specific_proc);
    }
}

void extinfolist_delete(const extinfolist_t *extinfo)
{
    while(extinfo != NULL) {
        extinfolist_t *temp = extinfo->next;
        extinfo_delete(extinfo);
        extinfo = temp;
    }
}

