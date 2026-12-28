#ifdef NDEBUG
#error Must build with -UNDEBUG
#endif
#if defined(_WIN32)
#include <io.h>
#include <stdlib.h>
#define fsync _commit
#define unsetenv(name) _putenv_s((name), "")
#define setenv(name, value, overwrite) ((overwrite) || !getenv(name) ? _putenv_s((name), (value)) : 0)
#endif
