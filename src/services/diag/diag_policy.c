#include "diag_policy.h"

#ifndef PICO_CLI_BACKEND
#define PICO_CLI_BACKEND 0
#endif

#if PICO_CLI_BACKEND != 0
#include "shell_auth.h"
#endif

int diag_policy_console_allowed(void)
{
#if PICO_CLI_BACKEND != 0
    return shell_auth_diag_console_allowed();
#else
    return 1;
#endif
}
