#include "shell_utils.h"

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <ctype.h>

#define MAX_ARGS 64
#define MAX_CMD  1024


// Removes leading and ending space, \n, \r, \t
static void trim_in_place(char *s) {
    if (!s) return;
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '\t'))
        s[--n] = '\0';
    size_t i = 0;
    while (s[i] == ' ' || s[i] == '\t') i++;
    if (i > 0) memmove(s, s + i, strlen(s + i) + 1);
}

static bool contains_forbidden_chars(const char *s) {
    const char *forbidden = ";&|`$()";

    for (const char *p = s; *p; p++) {
        if (!isprint((unsigned char)*p))
            return true;
        if (strchr(forbidden, *p))
            return true;
    }
    return false;
}

static char *read_all_fd(int fd) {
    size_t cap = 2048;
    size_t len = 0;
    char *buf = (char *)malloc(cap);
    if (!buf) return NULL;

    while (1) {
        if (len + 1024 + 1 > cap) {
            cap *= 2;
            char *nb = (char *)realloc(buf, cap);
            if (!nb) { free(buf); return NULL; }
            buf = nb;
        }
        ssize_t r = read(fd, buf + len, 1024);
        if (r == 0) break;
        if (r < 0) {
            if (errno == EINTR) continue;
            break;
        }
        len += (size_t)r;
    }
    buf[len] = '\0';
    return buf;
}

static char *dup_printf(const char *fmt, const char *a) {
    size_t need = snprintf(NULL, 0, fmt, a);
    char *s = (char *)malloc(need + 1);
    if (!s) return NULL;
    snprintf(s, need + 1, fmt, a);
    return s;
}

/* path resolution:
 * - If cmd contains '/', use it as path
 * - Else try /bin/cmd then /usr/bin/cmd
 */
static char *resolve_exec_path(const char *cmd) {
    if (!cmd || cmd[0] == '\0') return NULL;
    if (strchr(cmd, '/')) return strdup(cmd);

    const char *dirs[] = { "/bin", "/usr/bin", NULL };
    for (int i = 0; dirs[i]; i++) {
        size_t need = strlen(dirs[i]) + 1 + strlen(cmd) + 1;
        char *path = (char *)malloc(need);
        if (!path) return NULL;
        snprintf(path, need, "%s/%s", dirs[i], cmd);
        if (access(path, X_OK) == 0) return path;
        free(path);
    }
    return NULL;
}

char *execute_command_line(const char *cmdline) {
    if (!cmdline) return strdup("Error: null command\n");

    char cmd[MAX_CMD];
    snprintf(cmd, sizeof(cmd), "%s", cmdline);
    trim_in_place(cmd);

    if (cmd[0] == '\0') return strdup("Error: empty command\n");
    if (strlen(cmd) >= MAX_CMD - 1) return strdup("Error: command too long\n");

    if (contains_forbidden_chars(cmd)) {
        return strdup("Error: forbidden characters detected (; & | ` $ ( ))\n");
    }

    /* Tokenize */
    char *saveptr = NULL;
    char *tokens[MAX_ARGS];
    int tokc = 0;

    char *work = strdup(cmd);
    if (!work) return strdup("Error: out of memory\n");

    char *t = strtok_r(work, " \t", &saveptr);
    while (t && tokc < MAX_ARGS - 1) {
        tokens[tokc++] = t;
        t = strtok_r(NULL, " \t", &saveptr);
    }
    tokens[tokc] = NULL;

    if (tokc == 0) { free(work); return strdup("Error: empty command\n"); }

    /* Parse redirections and build argv */
    const char *infile = NULL;
    const char *outfile = NULL;
    const char *errfile = NULL;

    char *argv[MAX_ARGS];
    int argc = 0;

    for (int i = 0; i < tokc; i++) {
        const char *x = tokens[i];

        if (strcmp(x, "<") == 0) {
            if (i + 1 >= tokc) { free(work); return strdup("Error: missing input file after <\n"); }
            infile = tokens[++i];
            continue;
        }
        if (strcmp(x, ">") == 0) {
            if (i + 1 >= tokc) { free(work); return strdup("Error: missing output file after >\n"); }
            outfile = tokens[++i];
            continue;
        }
        if (strcmp(x, "2>") == 0) {
            if (i + 1 >= tokc) { free(work); return strdup("Error: missing error file after 2>\n"); }
            errfile = tokens[++i];
            continue;
        }

        /* Also allow attached forms like 2>err.txt or >out.txt or <in.txt */
        if (strncmp(x, "2>", 2) == 0) {
            if (strlen(x) <= 2) { free(work); return strdup("Error: missing error file after 2>\n"); }
            errfile = x + 2;
            continue;
        }
        if (x[0] == '>') {
            if (strlen(x) <= 1) { free(work); return strdup("Error: missing output file after >\n"); }
            outfile = x + 1;
            continue;
        }
        if (x[0] == '<') {
            if (strlen(x) <= 1) { free(work); return strdup("Error: missing input file after <\n"); }
            infile = x + 1;
            continue;
        }

        argv[argc++] = tokens[i];
        if (argc >= MAX_ARGS - 1) break;
    }
    argv[argc] = NULL;

    if (argc == 0) {
        free(work);
        return strdup("Error: no executable provided\n");
    }

    char *exec_path = resolve_exec_path(argv[0]);
    if (!exec_path) {
        char *msg = dup_printf("Error: command not found: %s\n", argv[0]);
        free(work);
        return msg ? msg : strdup("Error: command not found\n");
    }

    int out_pipe[2] = { -1, -1 };
    int err_pipe[2] = { -1, -1 };

    bool capture_out = (outfile == NULL);
    bool capture_err = (errfile == NULL);

    if (capture_out && pipe(out_pipe) < 0) {
        free(exec_path); free(work);
        return strdup("Error: pipe failed for stdout\n");
    }
    if (capture_err && pipe(err_pipe) < 0) {
        if (capture_out) { close(out_pipe[0]); close(out_pipe[1]); }
        free(exec_path); free(work);
        return strdup("Error: pipe failed for stderr\n");
    }

    pid_t pid = fork();
    if (pid < 0) {
        if (capture_out) { close(out_pipe[0]); close(out_pipe[1]); }
        if (capture_err) { close(err_pipe[0]); close(err_pipe[1]); }
        free(exec_path); free(work);
        return strdup("Error: fork failed\n");
    }

    if (pid == 0) {
        /* Worker process: set up redirection and execve */
        if (capture_out) close(out_pipe[0]);
        if (capture_err) close(err_pipe[0]);

        /* IMPORTANT: wire stderr to pipe early so perror() is captured */
        if (!errfile) {
            if (dup2(err_pipe[1], STDERR_FILENO) < 0) _exit(127);
            close(err_pipe[1]);
        }

        /* stdin */
        if (infile) {
            int fd = open(infile, O_RDONLY);
            if (fd < 0) { perror("open <"); _exit(127); }
            if (dup2(fd, STDIN_FILENO) < 0) { perror("dup2 <"); _exit(127); }
            close(fd);
        }

        /* stdout */
        if (outfile) {
            int fd = open(outfile, O_CREAT | O_WRONLY | O_TRUNC, 0644);
            if (fd < 0) { perror("open >"); _exit(127); }
            if (dup2(fd, STDOUT_FILENO) < 0) { perror("dup2 >"); _exit(127); }
            close(fd);
        } else {
            if (dup2(out_pipe[1], STDOUT_FILENO) < 0) { perror("dup2 stdout"); _exit(127); }
            close(out_pipe[1]);
        }

        /* stderr to file (only if requested) */
        if (errfile) {
            int fd = open(errfile, O_CREAT | O_WRONLY | O_TRUNC, 0644);
            if (fd < 0) { perror("open 2>"); _exit(127); }
            if (dup2(fd, STDERR_FILENO) < 0) { perror("dup2 2>"); _exit(127); }
            close(fd);
        }

        extern char **environ;
        execve(exec_path, argv, environ);

        perror("execve");
        _exit(127);
    }

    /* Parent: close write ends, read results, wait child */
    if (capture_out) close(out_pipe[1]);
    if (capture_err) close(err_pipe[1]);

    char *out_text = NULL;
    char *err_text = NULL;

    if (capture_out) {
        out_text = read_all_fd(out_pipe[0]);
        close(out_pipe[0]);
    } else {
        out_text = strdup("(stdout redirected to file)\n");
    }

    if (capture_err) {
        err_text = read_all_fd(err_pipe[0]);
        close(err_pipe[0]);
    } else {
        err_text = strdup("(stderr redirected to file)\n");
    }

    int status = 0;
    (void)waitpid(pid, &status, 0);

    if (!out_text) out_text = strdup("");
    if (!err_text) err_text = strdup("");

    const char *h1 = "[STDOUT]\n";
    const char *h2 = "\n[STDERR]\n";

    size_t total = strlen(h1) + strlen(out_text) + strlen(h2) + strlen(err_text) + 1;
    char *resp = (char *)malloc(total);
    if (!resp) resp = strdup("Error: out of memory building response\n");
    else {
        snprintf(resp, total, "%s%s%s%s", h1, out_text, h2, err_text);
    }

    free(out_text);
    free(err_text);
    free(exec_path);
    free(work);
    return resp;
}