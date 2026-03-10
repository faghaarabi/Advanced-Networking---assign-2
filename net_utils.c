#include "net_utils.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <syslog.h>
#include <unistd.h>

ssize_t read_n(int fd, void *buf, size_t n) {
    size_t total = 0;
    char *p = (char *)buf;

    while (total < n) {
        ssize_t r = read(fd, p + total, n - total);
        if (r == 0) return (ssize_t)total;
        if (r < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        total += (size_t)r;
    }
    return (ssize_t)total;
}

ssize_t write_n(int fd, const void *buf, size_t n) {
    size_t total = 0;
    const char *p = (const char *)buf;

    while (total < n) {
        ssize_t w = write(fd, p + total, n - total);
        if (w < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        total += (size_t)w;
    }
    return (ssize_t)total;
}

int send_msg(int sockfd, const char *data, uint32_t len) {
    if (!data && len > 0) {
        syslog(LOG_ERR, "send_msg invalid args sockfd=%d len=%u", sockfd, (unsigned)len);
        return -1;
    }
    if (len > MAX_MSG_SIZE) {
        syslog(LOG_ERR, "send_msg len too large sockfd=%d len=%u", sockfd, (unsigned)len);
        return -1;
    }

    uint32_t net_len = htonl(len);
    if (write_n(sockfd, &net_len, sizeof(net_len)) != (ssize_t)sizeof(net_len)) {
        syslog(LOG_ERR, "send_msg failed writing len sockfd=%d err=%s", sockfd, strerror(errno));
        return -1;
    }

    if (len > 0) {
        if (write_n(sockfd, data, len) != (ssize_t)len) {
            syslog(LOG_ERR, "send_msg failed writing body sockfd=%d len=%u err=%s",
                   sockfd, (unsigned)len, strerror(errno));
            return -1;
        }
    }

    return 0;
}

int recv_msg(int sockfd, char **out_data, uint32_t *out_len) {
    if (!out_data || !out_len) {
        syslog(LOG_ERR, "recv_msg invalid args sockfd=%d", sockfd);
        return -1;
    }
    *out_data = NULL;
    *out_len = 0;

    uint32_t net_len = 0;
    ssize_t r = read_n(sockfd, &net_len, sizeof(net_len));
    if (r == 0) return 1;
    if (r != (ssize_t)sizeof(net_len)) {
        syslog(LOG_ERR, "recv_msg failed reading len sockfd=%d r=%zd err=%s", sockfd, r, strerror(errno));
        return -1;
    }

    uint32_t len = ntohl(net_len);
    if (len > MAX_MSG_SIZE) {
        syslog(LOG_ERR, "recv_msg len too large sockfd=%d len=%u", sockfd, (unsigned)len);
        return -1;
    }

    char *buf = (char *)malloc((size_t)len + 1);
    if (!buf) {
        syslog(LOG_ERR, "recv_msg malloc failed sockfd=%d len=%u", sockfd, (unsigned)len);
        return -1;
    }

    if (len > 0) {
        ssize_t rr = read_n(sockfd, buf, len);
        if (rr != (ssize_t)len) {
            syslog(LOG_ERR, "recv_msg failed reading body sockfd=%d want=%u got=%zd err=%s",
                   sockfd, (unsigned)len, rr, strerror(errno));
            free(buf);
            return -1;
        }
    }

    buf[len] = '\0';
    *out_data = buf;
    *out_len = len;
    return 0;
}

int create_server_socket(uint16_t port, int backlog) {
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) {
        syslog(LOG_ERR, "create_server_socket socket failed err=%s", strerror(errno));
        return -1;
    }

    int yes = 1;
    (void)setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);

    if (bind(s, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        syslog(LOG_ERR, "create_server_socket bind failed port=%u err=%s", (unsigned)port, strerror(errno));
        close(s);
        return -1;
    }

    if (listen(s, backlog) < 0) {
        syslog(LOG_ERR, "create_server_socket listen failed backlog=%d err=%s", backlog, strerror(errno));
        close(s);
        return -1;
    }

    return s;
}

int connect_to_server(const char *ip, uint16_t port) {
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) {
        syslog(LOG_ERR, "connect_to_server socket failed err=%s", strerror(errno));
        return -1;
    }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);

    if (inet_pton(AF_INET, ip, &addr.sin_addr) != 1) {
        syslog(LOG_ERR, "connect_to_server inet_pton failed ip=%s", ip ? ip : "(null)");
        close(s);
        return -1;
    }

    if (connect(s, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        syslog(LOG_ERR, "connect_to_server connect failed %s:%u err=%s",
               ip, (unsigned)port, strerror(errno));
        close(s);
        return -1;
    }

    return s;
}