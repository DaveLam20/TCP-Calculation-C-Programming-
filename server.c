#include <arpa/inet.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define PORT 8080
#define BUF_SIZE 1024
#define MAX_CLIENTS 4

static int active_clients = 0;
static pthread_mutex_t clients_mutex = PTHREAD_MUTEX_INITIALIZER;

static void trim_newline(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r')) {
        s[n - 1] = '\0';
        n--;
    }
}

static int calculate_expr(const char *expr, long *out) {
    // Supports: 12+34, 12-34, 12*34, 12/34 (no spaces)
    long a = 0, b = 0;
    char op = 0;

    if (sscanf(expr, "%ld%c%ld", &a, &op, &b) != 3) return -1;

    switch (op) {
        case '+': *out = a + b; return 0;
        case '-': *out = a - b; return 0;
        case '*': *out = a * b; return 0;
        case '/':
            if (b == 0) return -2;
            *out = a / b;
            return 0;
        default:
            return -1;
    }
}

static void *client_thread(void *arg) {
    int client_fd = *(int *)arg;
    free(arg);

    char buf[BUF_SIZE];

    for (;;) {
        memset(buf, 0, sizeof(buf));
        ssize_t n = recv(client_fd, buf, sizeof(buf) - 1, 0);
        if (n <= 0) break;

        trim_newline(buf);

        if (strcmp(buf, "quit") == 0) {
            const char *bye = "Bye!\n";
            send(client_fd, bye, strlen(bye), 0);
            break;
        }

        long ans;
        int rc = calculate_expr(buf, &ans);

        char reply[BUF_SIZE];
        if (rc == 0) {
            snprintf(reply, sizeof(reply), "Result = %ld\n", ans);
        } else if (rc == -2) {
            snprintf(reply, sizeof(reply), "Error: divide by zero\n");
        } else {
            snprintf(reply, sizeof(reply), "Error: invalid format. Use like 1+1 or 12*3\n");
        }

        send(client_fd, reply, strlen(reply), 0);
    }

    close(client_fd);

    pthread_mutex_lock(&clients_mutex);
    active_clients--;
    pthread_mutex_unlock(&clients_mutex);

    return NULL;
}

int main(void) {
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("socket");
        return 1;
    }

    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(PORT);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(server_fd);
        return 1;
    }

    if (listen(server_fd, 16) < 0) {
        perror("listen");
        close(server_fd);
        return 1;
    }

    printf("Server listening on port %d (max %d clients)...\n", PORT, MAX_CLIENTS);

    for (;;) {
        struct sockaddr_in caddr;
        socklen_t clen = sizeof(caddr);
        int client_fd = accept(server_fd, (struct sockaddr *)&caddr, &clen);
        if (client_fd < 0) {
            perror("accept");
            continue;
        }

        pthread_mutex_lock(&clients_mutex);
        if (active_clients >= MAX_CLIENTS) {
            pthread_mutex_unlock(&clients_mutex);
            const char *msg = "Server busy: max clients reached. Try again later.\n";
            send(client_fd, msg, strlen(msg), 0);
            close(client_fd);
            continue;
        }
        active_clients++;
        pthread_mutex_unlock(&clients_mutex);

        char ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &caddr.sin_addr, ip, sizeof(ip));
        printf("Client connected: %s:%d (active=%d)\n",
               ip, ntohs(caddr.sin_port), active_clients);

        pthread_t tid;
        int *pfd = malloc(sizeof(int));
        if (!pfd) {
            close(client_fd);
            continue;
        }
        *pfd = client_fd;

        if (pthread_create(&tid, NULL, client_thread, pfd) != 0) {
            perror("pthread_create");
            free(pfd);
            close(client_fd);

            pthread_mutex_lock(&clients_mutex);
            active_clients--;
            pthread_mutex_unlock(&clients_mutex);
            continue;
        }

        pthread_detach(tid); // no need to join
    }

    close(server_fd);
    return 0;
}

