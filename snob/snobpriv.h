#ifndef _SNOBPRIV_H_
#define _SNOBPRIV_H_
/* snob implementation details */

#include <stdio.h>
#include <string.h>

#define CONFNAME_PREFIX "dot"
#define CONFNAME_SUFFIX ".snob"
#define SNOB_MAPFILE "projmap.snob"

#define snob_realloc(ptr, size) realloc(ptr, size)
#define snob_malloc(size) malloc(size)
#define snob_free(ptr) free(ptr);

//#define PARENT_DIR ".."
#define LINE_SEPARATORS "\n\r"

#define DEFAULT_TABLES NULL

//config loading

typedef struct errinfo_t errinfo_t;
typedef struct namedata_t namedata_t;
typedef struct proc_t proc_t;
typedef struct extinfolist_t extinfolist_t;
typedef struct filespec_t filespec_t;
typedef struct snob_t snob_t;
typedef struct strlist_t strlist_t; //for keeping non-growing strings
//type for return value of conf file loader
typedef struct confload_t {
    proc_t *specific; //proc specific to this dir AND ext
    proc_t *common; //common to all dirs and exts 
    //int upcount; //count of dirs up from the current dir to where the conf is found
} confload_t;

//error information

struct errinfo_t {
    //TODO: add items as needed
    const char *errtext; //don't free it!
    unsigned long line; //in the offending file, if any
    int pos;
    int errcode;
    errinfo_t *next;
};



typedef struct procdata_t {
    FILE *logf;
    FILE *dst;
    filespec_t *fsrc;
    filespec_t *fdst;
    char *text;
    int start, end; //indices to text
    namedata_t *namedata; //data structure for obfuscation maintenance
    extinfolist_t *extinfolist;
    errinfo_t *errinfo;
    confload_t conf;
    int nested; //for include/use statements
    strlist_t *dirstack; //directory stack for include/use
    const char *basename; //need to pass base filename (without directory info)
} procdata_t;
procdata_t *procdata_init(const snob_t *snob);

#define SNOB_MAXNESTED 20

struct proc_t {
    int (*proc)(procdata_t *pd, const void *data);
    void *data;
    char *conf_keyword; //like "name=" See if we'll need it
    re_t *re;
    struct proc_t *next;
};

#define SNOBEXT_OWNPROCMEM 0x0001 //must kill dir_specific_proc list on destruction
struct extinfolist_t {
    char *ext; //filename extension
    struct extinfolist_t *next;
    unsigned int flags; //0[|SNOBEXT_OWNPROCMEM]
    //------- list of actions for the dir ---------
    proc_t *dir_specific_proc; //names MUST go first (but match last!)
    strlist_t *exceptions;
};


typedef struct dirinfo_t {
    //-------- links ----------
    struct dirinfo_t *parent;
    struct dirinfo_t *next;
    struct dirinfo_t *child; //first child
    //------- data for this dir ----------
    char *dirname; //TODO: perhaps, without path info
    //------- list of lists of ext-specific actions for the dir ---------
    extinfolist_t *extinfolist;
    //------- list common to all dirs -------------
    proc_t **common_proc; //must be indirected to be inherited by child nodes
}dirinfo_t;

struct snob_t {
    proc_t *common_proc; //what we do on ALL files WITH known extensions
    struct namedata_t *namedata;
    dirinfo_t root;
    //what else ?
};

//------------- known segment processing ----------------
//good for comment1 and comment
int snob_proc_comment(procdata_t *pd, const void *data);
//good for simple string and 'ignore' areas
int snob_proc_copy(procdata_t *pd, const void *data);
int snob_proc_name(procdata_t *pd, const void *data);
int snob_proc_fancy_str(procdata_t *pd, const void *data);
//------------- end of known segment processing ----------------

//------------- file loading -----------------------
int file2dict(dict_t **dict, const char *fname, int replacement);


struct namedata_t *snob_name_init(unsigned flags);
int snob_init(snob_t *snob, char *dirname);
int snob_learn(dirinfo_t *root, procdata_t *procdata);
int snob_obf(dirinfo_t *root, procdata_t *procdata);
void snob_delete(snob_t *snob);
void procdata_delete(procdata_t *procdata);

//reserved words from reserved.snob in a directory
int snob_conf_reserved(const dirinfo_t *dirinfo, procdata_t *procdata);


extern char *snob_getcwd(void);
extern int snob_chdir(const char *dir);
extern int snob_mkdir(const char *dir);

extern int snob_isfile(const char *fname);
extern int snob_extcmp(const char *ext1, const char *ext2); //compare file extensions
int snob_filenamecmp(const char *fname1, const char *fname2);
extern char *snob_strdup(const char *str);
//Prepend start-up directory to the confname
extern char *snob_get_default_conf(const char *confname);
extern char *snob_get_default_dir(void);
//also fills result->extinfolist


int snob_config_ext(dirinfo_t *dirinfo, const char *ext, procdata_t *procdata);
const char *snob_get_ext(const char *filename);
int snob_conf(const char *fname, struct procdata_t *procdata);

//a helper
proc_t *proc_merge(proc_t *target, proc_t *add);


void proclist_delete(proc_t *proc);
void extinfolist_delete(const extinfolist_t *extinfo);
extinfolist_t *check_conf(const dirinfo_t *dirinfo, const char *ext);
int extinfo_add_exception(extinfolist_t *extinfo, const char *fname);
int extinfo_is_exception(const extinfolist_t *extinfo, const char *fname);

extern char *getArgv0(void);

//obf
int snob_fileproc(const dirinfo_t *dirinfo, procdata_t *procdata);
//API name collector for obf
int snob_fileproc0(const dirinfo_t *dirinfo, procdata_t *procdata, const char *api_fname);

//iter
//A useful iterator over directory data (memory image)
typedef int nodefunc_t(dirinfo_t *node, void *data);
int snob_tree_iter(dirinfo_t *dirinfo, nodefunc_t *funcBefore, nodefunc_t *funcAfter, void *data);

typedef enum {spec_local, spec_relative, spec_global, spec_malformed} spec_t;
spec_t snob_islocalspec(const char *fname, int *brk, char *wcard);


//file search wrappers
#define FSEARCH_SUBDIR 0x01
#define FSEARCH_FILE   0x02
#define FSEARCH_FOLLOW_FILE_LINK 0x04 //for API/header scanning only
typedef struct fsearch_t fsearch_t; //the struct itself is private
int fsearch_init(fsearch_t **fsearch, const char *pattern, unsigned int dir); //flags: FSEARCH_SUBDIR | FSEARCH_FILE [| FSEARCH_FOLLOW_FILE_LINK]
void fsearch_delete(fsearch_t *fsearch);
const char *fsearch_getname(fsearch_t *fsearch);
int fsearch_isdir(fsearch_t *fsearch);

extern const char fsearch_all[];

void filespec_delete(filespec_t *fspec);
const char *filespec_str(const filespec_t *fspec);
const char *filespec_join(filespec_t *fspec, const char *fname);
void filespec_shrink(filespec_t *fspec);
filespec_t *filespec_init(const char *fname);
//size_t filespec_pos(const filespec_t *fspec);
filespec_t *filespec_copy(const filespec_t *fspec);

//api files
int snob_apifiles(dirinfo_t *dirinfo, procdata_t *procdata);
int snob_APIlearn(dirinfo_t *root, procdata_t *procdata); //the whole dir tree

//string list helpers
strlist_t *strlist_init(const char *str, strlist_t *hook);
const char *strlist_str(const strlist_t *strlist);
strlist_t *strlist_pop(strlist_t *s);


//name map
int snob_map(procdata_t *procdata);
int name_map(const namedata_t *namedata, int (*outfunc)(const char *obfname, const char *orgname, void *data), void *data);

#define NELEM(array) (sizeof(array)/sizeof(array[0]))

int snob_seterr(int err, procdata_t *procdata, const char *str, ulong line, int pos);
void snob_error(int err, const procdata_t *procdata);
void errinfo_delete(errinfo_t *e);

//private error codes
#define SNOBERR_OK 0        //do not change
#define SNOBERR_NOMEM (-1) //out of memory
#define SNOBERR_BADDIR (-2) //cannot change to this dir
#define SNOBERR_BADCONF (-3) //cannot open or read config file
#define SNOBERR_DSTFILE (-4) //cannot open or write to destination file
#define SNOBERR_REGEXP (-5) //regexp error
//#define SNOBERR_BADSRCFILE (-6) //src file error
#define SNOBERR_SEARCH (-7) //bad file search pattern
#define SNOBERR_MAXNESTED (-8) //include/use statements too nested
#define SNOBERR_FILEREAD (-9) //include/use statements too nested

#define SNOBERR_INTERNAL (-128) //internal err; should never happen

//verbosity stuff
void snob_log0(const procdata_t *procdata, int event);
#define SNOBEVENT_CONF_FOUND       0
#define SNOBEVENT_CONF_NOTFOUND    1
#define SNOBEVENT_FINDCONF 2

#define SNOBEVENT_DIR_ENTER        3
#define SNOBEVENT_DIR_LEAVE        4
#define SNOBEVENT_CONFLEARN_START  5
#define SNOBEVENT_CONFLEARN_FINISH 6
#define SNOBEVENT_APILEARN_START   7
#define SNOBEVENT_APILEARN_FINISH  8
#define SNOBEVENT_OBFUSCATE_START  9
#define SNOBEVENT_OBFUSCATE_FINISH 10

#define SNOBEVENT_SKIPFILE 11
#define SNOBEVENT_COPYFILE 12
#define SNOBEVENT_PROCESSFILE 13
#define SNOBEVENT_APIFILE 14
#define SNOBEVENT_MAPFILE 15
#define SNOBEVENT_RESERVED_WORDS 16

//names option flags
#define SNOBNAM_ADD 0x0001 //do not do anything; just add //TODO:(same can be achieved by obf func = NULL
#define SNOBNAM_PRESERVE 0x0002 //this name is not to be obfuscated
#define SNOBNAM_OWNOBFDATA 0x0004 //namedata destructor owns (and deletes) obfdata

//flags for command-line options
extern unsigned snob_flags;
#define FLAG_PRESERVE_LINES 0x00000001U
#endif //_SNOBPRIV_H_

