
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <errno.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define MAX_CLIENTS 16

volatile sig_atomic_t stopped = 0;

void stop(int sig) {
    stopped = 1;
}

int nonblock(int fd) {
    int flags = fcntl(fd, F_GETFL);
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

int print_text(unsigned char *buf, int n) {
    for (int i = 0; i < n; i++)
        buf[i] = toupper(buf[i]);

    int sent = 0;

    while (sent < n) {
        int k = write(1, buf + sent, n - sent);

        if (k <= 0) return -1;

        sent += k;
    }

    return 0;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        printf("Укажите путь сокета\n");
        return 1;
    }

    signal(SIGINT, stop);
    signal(SIGTERM, stop);
    signal(SIGPIPE, SIG_IGN);

    int server = socket(AF_UNIX, SOCK_STREAM, 0);

    if (server < 0) {
        perror("socket");
        return 1;
    }

    struct sockaddr_un address = {0};
    address.sun_family = AF_UNIX;

    if (strlen(argv[1]) >= sizeof(address.sun_path)) {
        close(server);
        return 1;
    }

    strcpy(address.sun_path, argv[1]);

    if (bind(server, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("bind");
        close(server);
        return 1;
    }

    if (listen(server, 16) < 0 || nonblock(server) < 0) {
        perror("server");
        close(server);
        unlink(argv[1]);
        return 1;
    }

    struct pollfd fds[MAX_CLIENTS + 1];

    for (int i = 0; i <= MAX_CLIENTS; i++) {
        fds[i].fd = -1;
        fds[i].events = POLLIN;
    }

    fds[0].fd = server;

    unsigned char buf[4096];

    while (!stopped) {
        int ready = poll(fds, MAX_CLIENTS + 1, -1);

        if (ready < 0) {
            if (errno == EINTR) continue;
            perror("poll");
            break;
        }

        if (fds[0].revents & POLLIN) {
            int fd = accept(server, NULL, NULL);

            if (fd >= 0) {
                int i;

                for (i = 1; i <= MAX_CLIENTS; i++) {
                    if (fds[i].fd == -1)
                        break;
                }

                if (i <= MAX_CLIENTS && nonblock(fd) == 0) {
                    fds[i].fd = fd;
                    fds[i].revents = 0;
                } else {
                    close(fd);
                }
            }
        }

        for (int i = 1; i <= MAX_CLIENTS; i++) {
            if (fds[i].fd == -1 || !fds[i].revents)
                continue;

            int n = read(fds[i].fd, buf, sizeof(buf));

            if (n > 0) {
                if (print_text(buf, n) < 0)
                    stopped = 1;
            } else if (n == 0 ||
                       (errno != EAGAIN &&
                        errno != EWOULDBLOCK &&
                        errno != EINTR)) {
                close(fds[i].fd);
                fds[i].fd = -1;
            }
        }
    }

    for (int i = 0; i <= MAX_CLIENTS; i++) {
        if (fds[i].fd != -1)
            close(fds[i].fd);
    }

    unlink(argv[1]);

    return 0;
}
