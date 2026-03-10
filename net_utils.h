#ifndef NET_UTILS_H
#define NET_UTILS_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>


#define MAX_MSG_SIZE 4096   // max command or response payload

ssize_t read_n(int fd, void *buf, size_t n);
ssize_t write_n(int fd, const void *buf, size_t n);

/*
 *   send_msg: 4-byte uint32_t length (network order) + payload bytes
 *   recv_msg: reads length, allocates buffer (N+1), null-terminates, returns pointer
 */
int send_msg(int sockfd, const char *data, uint32_t len);
int recv_msg(int sockfd, char **out_data, uint32_t *out_len);

/* Socket helpers */
int create_server_socket(uint16_t port, int backlog);
int connect_to_server(const char *ip, uint16_t port);

#endif
