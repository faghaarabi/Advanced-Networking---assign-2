#include "net_utils.h"
#include "shell_utils.h"

#include <arpa/inet.h>
#include <errno.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <syslog.h>
#include <unistd.h>

static void handle_client(int client_fd, const struct sockaddr_in *caddr) {
    char ip[INET_ADDRSTRLEN] = {0};
    inet_ntop(AF_INET, &caddr->sin_addr, ip, sizeof(ip));
    int cport = (int)ntohs(caddr->sin_port);

    syslog(LOG_INFO, "worker=%d client connected %s:%d fd=%d", getpid(), ip, cport, client_fd);

    while (1) {
        char *cmd = NULL;
        uint32_t cmd_len = 0;

        int rr = recv_msg(client_fd, &cmd, &cmd_len);
        if (rr == 1) {
            syslog(LOG_INFO, "worker=%d client disconnected %s:%d fd=%d", getpid(), ip, cport, client_fd);
            break;
        }
        if (rr != 0) {
            syslog(LOG_ERR, "worker=%d recv_msg error rr=%d %s:%d fd=%d", getpid(), rr, ip, cport, client_fd);
            break;
        }

        while (cmd_len > 0 && (cmd[cmd_len - 1] == '\n' || cmd[cmd_len - 1] == '\r')) {
            cmd[cmd_len - 1] = '\0';
            cmd_len--;
        }

        syslog(LOG_INFO, "worker=%d recv cmd len=%u from %s:%d", getpid(), (unsigned)cmd_len, ip, cport);

        if (strcmp(cmd, "exit") == 0) {
            syslog(LOG_INFO, "worker=%d client sent exit %s:%d", getpid(), ip, cport);
            free(cmd);
            break;
        }

        char *resp = execute_command_line(cmd);
        free(cmd);

        if (!resp) {
            syslog(LOG_ERR, "worker=%d execute_command_line returned NULL %s:%d", getpid(), ip, cport);
            resp = strdup("Error: execute_command_line returned NULL\n");
            if (!resp) {
                syslog(LOG_ERR, "worker=%d strdup failed", getpid());
                break;
            }
        }

        uint32_t resp_len = (uint32_t)strlen(resp);
        if (resp_len > MAX_MSG_SIZE) {
            syslog(LOG_WARNING, "worker=%d truncating response %u -> %u bytes for %s:%d",
                   getpid(), (unsigned)resp_len, (unsigned)MAX_MSG_SIZE, ip, cport);
            resp[MAX_MSG_SIZE] = '\0';
            resp_len = MAX_MSG_SIZE;
        }

        syslog(LOG_INFO, "worker=%d send resp len=%u to %s:%d", getpid(), (unsigned)resp_len, ip, cport);

        if (send_msg(client_fd, resp, resp_len) != 0) {
            syslog(LOG_ERR, "worker=%d send_msg failed to %s:%d fd=%d", getpid(), ip, cport, client_fd);
            free(resp);
            break;
        }

        free(resp);
    }

    close(client_fd);
    syslog(LOG_INFO, "worker=%d closed client fd=%d", getpid(), client_fd);
}

int main(int argc, char **argv) {
    openlog("assign2_server", LOG_PID | LOG_CONS | LOG_PERROR, LOG_USER);
    if (argc < 2) {
        syslog(LOG_ERR, "usage: %s <port> [pool_size]", argv[0]);
        closelog();
        return 1;
    }

    int port = atoi(argv[1]);
    if (port <= 0 || port > 65535) {
        syslog(LOG_ERR, "invalid port: %s", argv[1]);
        closelog();
        return 1;
    }

    int pool_size = 2;
    if (argc >= 3) {
        pool_size = atoi(argv[2]);
        if (pool_size < 2) pool_size = 2;
        if (pool_size > 32) pool_size = 32;
    }

    int listen_fd = create_server_socket((uint16_t)port, 16);
    if (listen_fd < 0) {
        syslog(LOG_ERR, "create_server_socket failed: %s", strerror(errno));
        closelog();
        return 1;
    }

    syslog(LOG_INFO, "parent=%d starting server port=%d pool_size=%d listen_fd=%d",
           getpid(), port, pool_size, listen_fd);

    for (int i = 0; i < pool_size; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            syslog(LOG_ERR, "fork failed: %s", strerror(errno));
            close(listen_fd);
            closelog();
            return 1;
        }
        if (pid == 0) {
            syslog(LOG_INFO, "worker=%d started index=%d listen_fd=%d", getpid(), i, listen_fd);

            while (1) {
                struct sockaddr_in caddr;
                socklen_t clen = sizeof(caddr);
                int client_fd = accept(listen_fd, (struct sockaddr *)&caddr, &clen);
                if (client_fd < 0) {
                    if (errno == EINTR) continue;
                    syslog(LOG_ERR, "worker=%d accept failed: %s", getpid(), strerror(errno));
                    continue;
                }

                handle_client(client_fd, &caddr);
            }

            _exit(0);
        } else {
            syslog(LOG_INFO, "parent=%d forked worker pid=%d index=%d", getpid(), (int)pid, i);
        }
    }

    printf("Server listening on port %d with pool_size=%d\n", port, pool_size);
    fflush(stdout);

    while (1) pause();

    close(listen_fd);
    closelog();
    return 0;
}