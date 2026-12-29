
#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <signal.h>
#include <time.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <poll.h>

#define MESSAGES 200

char path[128];
int gate[2];

double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);

    return t.tv_sec + t.tv_nsec / 1000000000.0;
}

int start_client(char *text) 
{
    int pid = fork();

    if (pid != 0)
        return pid;

    close(gate[1]);

    char c;
    read(gate[0], &c, 1);
    close(gate[0]);

    int input[2];
    pipe(input);

    int client = fork();

    if (client == 0) 
    {
        close(input[1]);
        dup2(input[0], 0);
        close(input[0]);

        execl("./client", "./client", path, NULL);
        _exit(1);
    }

    close(input[0]);

    for (int i = 0; i < MESSAGES; i++) 
    {
        usleep(10000);

        if (write(input[1], text, strlen(text)) < 0)
            break;
    }

    close(input[1]);
    waitpid(client, NULL, 0);

    _exit(0);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    signal(SIGPIPE, SIG_IGN);

    if (system("gcc server.c -o server") != 0)
        return 1;

    if (system("gcc client.c -o client") != 0)
        return 1;

    char dir[] = "/tmp/uds-XXXXXX";

    if (!mkdtemp(dir))
        return 1;

    snprintf(path, sizeof(path), "%s/socket", dir);

    int output[2];
    int done[2];

    pipe(output);
    pipe(done);

    double start = now();

    int server = fork();

    if (server == 0) {
        close(output[0]);
        close(done[0]);
        close(done[1]);

        dup2(output[1], 1);
        close(output[1]);

        execl("./server", "./server", path, NULL);
        _exit(1);
    }

    close(output[1]);

    int logger = fork();

    if (logger == 0) {
        close(done[0]);

        FILE *file = fdopen(output[0], "r");
        char line[256];

        while (fgets(line, sizeof(line), file)) 
        {
            printf("[%5.2f с] Сервер: %s", now() - start, line);
            write(done[1], "!", 1);
        }

        fclose(file);
        close(done[1]);

        _exit(0);
    }

    close(output[0]);
    close(done[1]);

    struct stat st;

    for (int i = 0; i < 500; i++) 
    {
        if (stat(path, &st) == 0)
            break;

        usleep(10000);
    }

    usleep(10000);

    pipe(gate);

    int client1 = start_client("Odin\n");
    int client2 = start_client("Dva\n");

    close(gate[0]);
    close(gate[1]);

    waitpid(client1, NULL, 0);
    waitpid(client2, NULL, 0);

    int received = 0;

    while (received < MESSAGES * 2) 
    {
        struct pollfd p = {done[0], POLLIN, 0};

        if (poll(&p, 1, 5000) <= 0)
            break;

        char buf[128];
        int n = read(done[0], buf, sizeof(buf));

        if (n <= 0)
            break;

        received += n;
    }

    close(done[0]);

    kill(server, SIGTERM);

    waitpid(server, NULL, 0);
    waitpid(logger, NULL, 0);

    unlink(path);
    rmdir(dir);

    return received == MESSAGES * 2 ? 0 : 1;
}
