#include <arpa/inet.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define PORT 8080
#define BUF_SIZE 1024
#define LOG_FILE "log_file.txt"

static void trim_newline(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r')) {
        s[n - 1] = '\0';
        n--;
    }
}

int main(void) {
    FILE *logfp = fopen(LOG_FILE, "a");
    if (!logfp) {
        perror("fopen log_file");
        return 1;
    }

    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        perror("socket");
        fclose(logfp);
        return 1;
    }

    struct sockaddr_in serv;
    memset(&serv, 0, sizeof(serv));
    serv.sin_family = AF_INET;
    serv.sin_port = htons(PORT);

    if (inet_pton(AF_INET, "127.0.0.1", &serv.sin_addr) <= 0) {
        fprintf(stderr, "Invalid server IP\n");
        close(sock);
        fclose(logfp);
        return 1;
    }

    if (connect(sock, (struct sockaddr *)&serv, sizeof(serv)) < 0) {
        perror("connect");
        close(sock);
        fclose(logfp);
        return 1;
    }

    printf("Connected.\n");
    printf("Type commands: ADD(2,3) or MUL(4,5). Type 'quit' to exit.\n");

    char sendbuf[BUF_SIZE];
    char recvbuf[BUF_SIZE];
    char line[BUF_SIZE + 2]; // safe for "\n" + "\0"

    while (1) {
        printf("> ");
        if (!fgets(sendbuf, sizeof(sendbuf), stdin)) break;
        trim_newline(sendbuf);

        // log request
        fprintf(logfp, "%s\n", sendbuf);
        fflush(logfp);

        // send request with newline
        snprintf(line, sizeof(line), "%s\n", sendbuf);
        if (send(sock, line, strlen(line), 0) < 0) {
            perror("send");
            break;
        }

        // receive reply
        memset(recvbuf, 0, sizeof(recvbuf));
        ssize_t n = recv(sock, recvbuf, sizeof(recvbuf) - 1, 0);
        if (n <= 0) {
            printf("Server disconnected.\n");
            break;
        }

        // show reply + log reply
        printf("%s", recvbuf);
        fprintf(logfp, "%s", recvbuf);
        fflush(logfp);

        if (strcmp(sendbuf, "quit") == 0) break;
    }

    close(sock);
    fclose(logfp);
    return 0;
}

