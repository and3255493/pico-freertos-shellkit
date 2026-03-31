#include "cli.h"

#if PICO_CLI_BACKEND == 1
void cli_letter_shell_start(void);
#endif

#if PICO_CLI_BACKEND != 0

void cli_start(void)
{
#if PICO_CLI_BACKEND == 1
    cli_letter_shell_start();
#endif
}

#endif
