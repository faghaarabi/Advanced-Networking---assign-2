#include "net_utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <syslog.h>

static void trim_newline(char *s) {
    if (!s) return;
    size_t n = strlen(s);
    while (n > 0 && (s[n-1] == '\n' || s[n-1] == '\r')) {
        s[n-1] = '\0';
        n--;
    }
}

int main(int argc, char **argv) {
    openlog("assign2_server", LOG_PID | LOG_CONS | LOG_PERROR, LOG_USER);

    if (argc < 3) {
        syslog(LOG_ERR, "usage: %s <server_ip> <port>", argv[0]);
        closelog();
        return 1;
    }

    const char *ip = argv[1];
    int port = atoi(argv[2]);
    if (port <= 0 || port > 65535) {
        syslog(LOG_ERR, "invalid port: %s", argv[2]);
        closelog();
        return 1;
    }

    int sock = connect_to_server(ip, (uint16_t)port);
    if (sock < 0) {
        syslog(LOG_ERR, "connect_to_server failed for %s:%d", ip, port);
        closelog();
        return 1;
    }

    syslog(LOG_INFO, "connected to %s:%d sock=%d", ip, port, sock);

    printf("Connected to %s:%d\n", ip, port);
    printf("Type commands. Type 'exit' to quit.\n");

    char line[1024];

    while (1) {
        printf("> ");
        fflush(stdout);

        if (!fgets(line, sizeof(line), stdin)) {
            syslog(LOG_INFO, "EOF from stdin");
            printf("\nEOF. Closing.\n");
            break;
        }

        trim_newline(line);

        if (line[0] == '\0') continue;

        uint32_t len = (uint32_t)strlen(line);
        if (len > MAX_MSG_SIZE) {
            printf("Command too long (max %d).\n", MAX_MSG_SIZE);
            syslog(LOG_WARNING, "command too long len=%u", len);
            continue;
        }

        syslog(LOG_INFO, "sending command len=%u", len);

        if (send_msg(sock, line, len) != 0) {
            syslog(LOG_ERR, "send_msg failed");
            printf("Send failed.\n");
            break;
        }

        if (strcmp(line, "exit") == 0) {
            syslog(LOG_INFO, "exit command sent");
            break;
        }

        char *resp = NULL;
        uint32_t resp_len = 0;

        int rr = recv_msg(sock, &resp, &resp_len);
        if (rr == 1) {
            syslog(LOG_INFO, "server disconnected");
            printf("Server disconnected.\n");
            break;
        }

        if (rr != 0) {
            syslog(LOG_ERR, "recv_msg failed rr=%d", rr);
            printf("Receive failed.\n");
            break;
        }

        syslog(LOG_INFO, "received response len=%u", resp_len);

        printf("%s\n", resp);
        free(resp);
    }

    close(sock);
    syslog(LOG_INFO, "client socket closed");
    closelog();
    return 0;
}