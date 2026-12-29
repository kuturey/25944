
#define _GNU_SOURCE

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <fcntl.h>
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

void on_io(int sig) {
}

int async_socket(int fd) {
    int flags = fcntl(fd, F_GETFL);

    if (fcntl(fd, F_SETOWN, getpid()) < 0)
        return -1;

    return fcntl(fd, F_SETFL, flags | O_NONBLOCK | O_ASYNC);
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
    signal(SIGIO, on_io);
    signal(SIGPIPE, SIG_IGN);

    sigset_t blocked, oldmask, waitmask;

    sigemptyset(&blocked);
    sigaddset(&blocked, SIGIO);
    sigaddset(&blocked, SIGINT);
    sigaddset(&blocked, SIGTERM);

    sigprocmask(SIG_BLOCK, &blocked, &oldmask);

    waitmask = oldmask;

    sigdelset(&waitmask, SIGIO);
    sigdelset(&waitmask, SIGINT);
    sigdelset(&waitmask, SIGTERM);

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

    if (listen(server, 16) < 0 || async_socket(server) < 0) {
        perror("server");
        close(server);
        unlink(argv[1]);
        return 1;
    }

    int clients[MAX_CLIENTS];

    for (int i = 0; i < MAX_CLIENTS; i++)
        clients[i] = -1;

    unsigned char buf[4096];

    while (!stopped) {
        int progress = 0;

        while (1) {
            int fd = accept(server, NULL, NULL);

            if (fd < 0) break;

            progress = 1;

            int i;

            for (i = 0; i < MAX_CLIENTS; i++) {
                if (clients[i] == -1)
                    break;
            }

            if (i < MAX_CLIENTS && async_socket(fd) == 0)
                clients[i] = fd;
            else
                close(fd);
        }

        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (clients[i] == -1)
                continue;

            int n = read(clients[i], buf, sizeof(buf));

            if (n > 0) {
                if (print_text(buf, n) < 0)
                    stopped = 1;

                progress = 1;
            } else if (n == 0 ||
                       (errno != EAGAIN &&
                        errno != EWOULDBLOCK &&
                        errno != EINTR)) {
                close(clients[i]);
                clients[i] = -1;
                progress = 1;
            }
        }

        if (!progress && !stopped) {
            sigsuspend(&waitmask);
        } else {
            sigprocmask(SIG_SETMASK, &waitmask, NULL);
            sigprocmask(SIG_BLOCK, &blocked, NULL);
        }
    }

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i] != -1)
            close(clients[i]);
    }

    close(server);
    unlink(argv[1]);

    sigprocmask(SIG_SETMASK, &oldmask, NULL);

    return 0;
}
