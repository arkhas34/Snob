/* Configuration retrieval per file extension */
#include <stdlib.h>
//#include <assert.h>
#include "snob.h"
#include "snobpriv.h"
//#include "snobiter.h"
#include "snobnames.h"


int snob_init(snob_t *snob, char *dirname)
{
    snob->common_proc = NULL;
    snob->namedata = snob_name_init(SNOBNAM_ADD);
    snob->root.parent = NULL;
    snob->root.child = NULL;
    snob->root.dirname = dirname;
    snob->root.extinfolist = NULL;
    snob->root.next = NULL;
    snob->root.common_proc = &snob->common_proc;
    return (snob->namedata == NULL)?SNOBERR_NOMEM:SNOBERR_OK;
}

//make a child to be the first child of dir
static dirinfo_t *snob_dirchild(dirinfo_t *dir, const char *dirname)
{
    dirinfo_t *child = snob_malloc(sizeof(*child) + strlen(dirname)+1);
    if(child != NULL) {
        child->parent = dir;
        child->next = dir->child;
        dir->child = child;
        child->common_proc = dir->common_proc;
        child->dirname = (char *)(child+1);
        strcpy(child->dirname, dirname);
        child->extinfolist = NULL;
        child->child = NULL;
    }
    return child;
}


//A useful iterator over directory data (memory image)
typedef enum {down, up} dir_t;
int snob_tree_iter(dirinfo_t *dirinfo, nodefunc_t *funcBefore, nodefunc_t *funcAfter, void *data)
{
	dir_t dir = down; //direction
    int err = SNOBERR_OK;
	for(;;) {
		if (dir == down) {
			//first visit to dirinfo
            if(funcBefore != NULL) {
			    err = funcBefore(dirinfo, data);
                if(err != SNOBERR_OK) {
                    break;
                }
            }
			if(dirinfo->child) {
				dirinfo = dirinfo->child;
			}
			else {
				dir = up;
			}
		}
		else { //up
			dirinfo_t *temp = dirinfo; //this gobblediguk is needed if funcAfter deletes the node
            if(dirinfo->next) {
				dirinfo = dirinfo->next;
				dir = down;
            }
            else {
                dirinfo = dirinfo->parent;
            }
            if(funcAfter != NULL) {
			    err = funcAfter(temp, data);
                if(err != SNOBERR_OK) {
                    break;
                }
            }
			if(dirinfo == NULL) {
				break; //all done
			}
		}
	}
    return err;
}
    
//---------------- destruction stuff -------------------
//A dumb version good as an after-func
static int dirinfo_delete(dirinfo_t *dirinfo, void *data)
{
    (void)data; //unused

    //DO NOT free dirinfo->dirname! it's hardwired at creation
    if(dirinfo->extinfolist != NULL) {
        extinfolist_delete(dirinfo->extinfolist);
    }
    //Do not! snob_free(dirinfo->dirname); -- it's a part of dirinfo alloc!
    if(dirinfo->parent != NULL) {
        //explanation: dirinfo root is not allocated separately; it's a part of snob
        snob_free(dirinfo);
    }
    return SNOBERR_OK; //tree iter requirement
}

static void dirinfo_root_delete(dirinfo_t *root)
{
    snob_tree_iter(root, NULL, dirinfo_delete, NULL);
}

void snob_delete(snob_t *snob)
{
    proclist_delete(snob->common_proc);
    name_delete(snob->namedata);
    dirinfo_root_delete(&snob->root);
    //do not delete self; it's an autoamtic var
    memset(snob, 0, sizeof(*snob)); //for the heck of it
}
    
//------------------ config reading ------------------
//fixes the path on entry to a directory
static const char *pathfix(const dirinfo_t *dirinfo, procdata_t *procdata)
{
    const char *fspec = NULL;
    if(dirinfo->parent == NULL) {
        filespec_delete(procdata->fsrc); //previous discovery-pass path, if any
        procdata->fsrc = filespec_init(dirinfo->dirname); //root dir: just set up 
        if(procdata->fsrc != NULL) {
            fspec = filespec_str(procdata->fsrc); 
            snob_log0(procdata, SNOBEVENT_CONFLEARN_START);
        }
    }
    else {
        fspec = filespec_join(procdata->fsrc, dirinfo->dirname); //enter the dir
    }
    return fspec;
}

// An entry callback for directory iteration
static int learnBefore(dirinfo_t *dirinfo, void *data)
{
    procdata_t *procdata = data;
    fsearch_t *fsearch;
    int err;
    const char *fname;
    const char *fspec = pathfix(dirinfo, procdata);
    
    snob_log0(procdata, SNOBEVENT_DIR_ENTER);
    if(fspec != NULL) {
        fspec = filespec_join(procdata->fsrc, fsearch_all);
    }
    if(fspec == NULL) {
        err = SNOBERR_NOMEM;
    }
    else {
        err = fsearch_init(&fsearch, fspec, FSEARCH_SUBDIR|FSEARCH_FILE);
        filespec_shrink(procdata->fsrc); //remove search pattern from dir spec
    }
    if(err == SNOBERR_OK) {
        while((fname = fsearch_getname(fsearch)) != NULL) {
            if(err == SNOBERR_OK) {
                //for subdirs, create child directories; for files, acquire configs
                if(fsearch_isdir(fsearch)) {
			        dirinfo_t *dir = snob_dirchild(dirinfo, fname);
                    if(dir == NULL) {
                        err = SNOBERR_NOMEM;
                    }
                }
                else {
                    const char *ext = snob_get_ext(fname);
                    err = snob_config_ext(dirinfo, ext, procdata);
                    //TODO: Add API files/Names config
                }
            }
        }
        fsearch_delete(fsearch);
    }
    if(err == SNOBERR_OK) {
        err = snob_conf_reserved(dirinfo, procdata);
    }

    return err;
}

static int learnAfter(dirinfo_t *dirinfo, void *data)
{
    procdata_t *procdata = data;
	(void)dirinfo;
    snob_log0(procdata, SNOBEVENT_DIR_LEAVE);
    filespec_shrink(procdata->fsrc); //leave the directory //TODO: may go out of sync in case of err!=0. Anyone cares?
    return SNOBERR_OK;
}

int snob_learn(dirinfo_t *root, procdata_t *procdata)
{
    int err;
    err = snob_tree_iter(root, learnBefore, learnAfter, procdata);
    snob_log0(procdata, SNOBEVENT_CONFLEARN_FINISH);
    return err;
}

//---------------------------------------
static int apiBefore(dirinfo_t *dirinfo, void *data)
{
    procdata_t *procdata = data;
    if(NULL == pathfix(dirinfo, procdata)) {
        return SNOBERR_NOMEM;
    }
    snob_log0(procdata, SNOBEVENT_DIR_ENTER);
    return snob_apifiles(dirinfo, procdata);
}

int snob_APIlearn(dirinfo_t *root, procdata_t *procdata)
{
    int err;
    snob_log0(procdata, SNOBEVENT_APILEARN_START);
    procdata->namedata->flags |= SNOBNAM_PRESERVE;
    err = snob_tree_iter(root, apiBefore, learnAfter, procdata);
    procdata->namedata->flags &= ~SNOBNAM_PRESERVE;
    snob_log0(procdata, SNOBEVENT_APILEARN_FINISH);
    return err;
}

