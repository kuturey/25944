
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc != 2) {
        printf("Укажите путь сокета\n");
        return 1;
    }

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

    if (listen(server, 1) < 0) {
        perror("listen");
        close(server);
        unlink(argv[1]);
        return 1;
    }

    int client = accept(server, NULL, NULL);

    if (client < 0) {
        perror("accept");
        close(server);
        unlink(argv[1]);
        return 1;
    }

    unsigned char buf[4096];
    int n;

    while ((n = read(client, buf, sizeof(buf))) > 0) {
        for (int i = 0; i < n; i++)
            buf[i] = toupper(buf[i]);

        int sent = 0;

        while (sent < n) {
            int k = write(1, buf + sent, n - sent);

            if (k <= 0) break;

            sent += k;
        }

        if (sent < n) break;
    }

    close(client);
    close(server);
    unlink(argv[1]);

    return 0;
}
