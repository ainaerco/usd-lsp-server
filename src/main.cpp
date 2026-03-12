#include "lsp.hpp"
#if defined(_WIN32) || defined(_WIN64)
#include <fcntl.h>
#include <io.h>
#endif

int main()
{
#if defined(_WIN32) || defined(_WIN64)
    /* LSP requires exact byte counts; text mode would change \\n -> \\r\\n and break
     * Content-Length. */
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    runLspStdio();
    return 0;
}
