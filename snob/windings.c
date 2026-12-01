typedef struct windings_guard windings_guard;

#ifdef _WIN32

/* Windows API calls which REQUIRE language extensions */
/* The extensions must be enabled for this one file */
#include <windows.h>
#include "snob.h"
#include "snobpriv.h"

//returns a pointer that, if not NULL, is successful and MUST be free'd
// because CMD.EXE doesn't do it right
char *getArgv0()
{
#define CHUNK_SIZE MAX_PATH
    LPSTR src = NULL;
    LPSTR dst;
    size_t len;
    HMODULE hm = GetModuleHandle(NULL);
    DWORD dwNameLength;
    for(src = NULL, len = 0; ;src = dst)  {
        len += CHUNK_SIZE;
        dst = (LPSTR)snob_realloc(src, len);
        if(dst == NULL) {
            if(src) snob_free(src);
            return NULL;
        }
        dwNameLength = GetModuleFileNameA(hm, dst, (DWORD)len);
        if(dwNameLength == 0) {
            //an error occurred
            snob_free(dst);
            return NULL;
        }
        if(dwNameLength < len) {
            //we got it!
            return dst;
        }
    }
#undef CHUNK_SIZE
}

#endif //_WIN32
