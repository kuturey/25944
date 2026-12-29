
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <signal.h>
#include <errno.h>

struct termios old;
int terminal = 0;
volatile sig_atomic_t stopped = 0;

void restore(void) {
    if (terminal)
        tcsetattr(0, TCSANOW, &old);
}

void stop(int sig) {
    stopped = 1;
}

int send_text(int fd, char *buf, int n) {
    int sent = 0;

    while (sent < n) {
        int k = write(fd, buf + sent, n - sent);

        if (k < 0 && errno == EINTR && !stopped)
            continue;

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

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if (fd < 0) {
        perror("socket");
        return 1;
    }

    struct sockaddr_un address = {0};
    address.sun_family = AF_UNIX;

    if (strlen(argv[1]) >= sizeof(address.sun_path)) {
        close(fd);
        return 1;
    }

    strcpy(address.sun_path, argv[1]);

    if (connect(fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("connect");
        close(fd);
        return 1;
    }

    struct sigaction sa = {0};
    sa.sa_handler = stop;

    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);

    char buf[4096];

    if (isatty(0) && tcgetattr(0, &old) == 0) {
        struct termios t = old;

        t.c_lflag &= ~(ICANON | ECHO);
        t.c_cc[VMIN] = 1;
        t.c_cc[VTIME] = 0;

        if (tcsetattr(0, TCSANOW, &t) == 0) {
            terminal = 1;
            atexit(restore);
        }
    }

    if (!terminal) {
        int n;

        while (!stopped && (n = read(0, buf, sizeof(buf))) > 0) {
            if (send_text(fd, buf, n) < 0)
                break;
        }
    } else {
        int n = 0;
        int escape = 0;
        char c;

        while (!stopped && read(0, &c, 1) == 1) {
            if (escape == 1) {
                escape = (c == '[' || c == 'O') ? 2 : 0;
                continue;
            }

            if (escape == 2) {
                if (c >= '@' && c <= '~')
                    escape = 0;

                continue;
            }

            if (c == 27) {
                escape = 1;
                continue;
            }

            if (c == 4) {
                if (n > 0)
                    send_text(fd, buf, n);

                break;
            }

            if (c == 127 || c == 8) {
                if (n > 0) {
                    n--;
                    write(1, "\b \b", 3);
                }

                continue;
            }

            buf[n++] = c;
            write(1, &c, 1);

            if (c == '\n' || n == sizeof(buf)) {
                if (send_text(fd, buf, n) < 0)
                    break;

                n = 0;
            }
        }
    }

    close(fd);

    return 0;
}
