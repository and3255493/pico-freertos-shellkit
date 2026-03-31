// Expose the underlying Shell instance for modules that need
// to temporarily switch active shell (e.g. remote telnet shell).
#ifndef CLI_LETTER_SHELL_H
#define CLI_LETTER_SHELL_H

#include "shell.h"

Shell *cli_letter_shell_instance(void);

#endif

