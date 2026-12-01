Simple Name Obfuscator
www.macroexpressions.com/snob

Notes:

Installation:
Copy snob.exe (Windows) or snob (Linux), along with .snob files you plan to use, to
   a directory you like.
To uninstall, just remove the snob directory
You can have several Snob installation directories, e.g. with different fallback configurations.

Contents:
Self-explanatory on inspection.
The .snob files are realistic examples but feel free to modify them.
Caveat: dotc.snob and doth.snob are fallbacks for your C project(s), they are not
   necessarily what you want. You don't necessarily want fallbacks at all.

Portability:
The code is in standard C90, plus C99/C++ single-line comments.
Platforms supported out-of-the-box: WIN32 (x86) and Linux (x86-64)
Build instructions: just compile and link all sources. It would be good to keep PCRE
   in a library.

Performance:
It mainly comes from PCRE performance, and that can be tuned up
- More efficient, if more restrictive, regex for string=, which in turn...
- ... Allow use of stack instead of heap in regex matching, but be generous with stack size
- Provide simple LIFO allocation scheme via PCRE hooks
- Enable PCRE 'study' of regexes, perhaps selectively

Revision history:

Rev. 1.2 (2026)
Program:
- Corrected string with names treatment
- Switched to slower but more stable regex matching
- Fixed minor bugs and improved code quality
Configuration:
- Added optional configurations for C
- Added basic configuration for C++
Other:
- Updated documentation
- Changed license to MIT and released source code

Rev. 1.1 (2010)
Program:
- Added --preserve-lines command line option allowing
to replace multi-line comments with equivalent number
of empty lines
Configuration for C (c90base.snob)
- Added recognition of the L prefix (as in L"abcd")
- Added recognition of F,f,L,l suffixes (as in 1.F)

Rev. 1.0a (2008)
Program
- Fixed a crash on some source files with Unix-style EOL
and missing EOL in the last line

Rev. 1.0 (2004)
Original release
