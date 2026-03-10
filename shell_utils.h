#ifndef SHELL_UTILS_H
#define SHELL_UTILS_H

/* Executes a command line with basic redirections < > 2>
 * Returns a newly malloc'd response string (caller frees).
 */
char *execute_command_line(const char *cmdline);

#endif
