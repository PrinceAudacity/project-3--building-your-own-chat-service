#include "server.h"

int chat_serv_sock_fd; // server socket

// GLOBAL SYNCHRONIZATION
int numReaders = 0;                            // # active readers
pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;      // protects numReaders
pthread_mutex_t rw_lock = PTHREAD_MUTEX_INITIALIZER;     // writer lock

// GLOBAL DATA
struct node *head = NULL;        // linked list of users
struct room *roomHead = NULL;    // linked list of rooms

// Message of the day
const char *server_MOTD =
    "Thanks for connecting to the BisonChat Server.\n\nchat>";

/* Forward declaration */
void sigintHandler(int sig_num);


/**************************************************************
 * MAIN SERVER ENTRY POINT
 **************************************************************/
int main(int argc, char **argv) {
    // Register SIGINT handler for clean shutdown
    signal(SIGINT, sigintHandler);

    // ------------------------------
    // Create default room (Lobby)
    // ------------------------------
    pthread_mutex_lock(&rw_lock);

    roomHead = insertRoom(roomHead, DEFAULT_ROOM);

    // Lobby exists, but users join Lobby in client_receive()
    pthread_mutex_unlock(&rw_lock);

    // ------------------------------
    // Create server socket
    // ------------------------------
    chat_serv_sock_fd = get_server_socket();

    if (start_server(chat_serv_sock_fd, BACKLOG) == -1) {
        printf("Error: could not start server\n");
        exit(1);
    }

    printf("Server Launched! Listening on PORT %d...\n", PORT);

    // ------------------------------
    // Main accept loop
    // ------------------------------
    while (1) {
        int new_client = accept_client(chat_serv_sock_fd);

        if (new_client != -1) {
            pthread_t t;
            pthread_create(&t, NULL, client_receive, (void *)&new_client);
            pthread_detach(t);
        }
    }

    close(chat_serv_sock_fd);
    return 0;
}


/**************************************************************
 * SOCKET SETUP FUNCTIONS
 **************************************************************/
int get_server_socket() {
    int opt = TRUE;
    int sockfd;
    struct sockaddr_in address;

    if ((sockfd = socket(AF_INET, SOCK_STREAM, 0)) == 0) {
        perror("socket failed");
        exit(EXIT_FAILURE);
    }

    if (setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR,
                   (char *)&opt, sizeof(opt)) < 0) {
        perror("setsockopt failed");
        exit(EXIT_FAILURE);
    }

    address.sin_family      = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port        = htons(PORT);

    if (bind(sockfd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("bind failed");
        exit(EXIT_FAILURE);
    }

    return sockfd;
}

int start_server(int serv_socket, int backlog) {
    int status = listen(serv_socket, backlog);

    if (status == -1) {
        perror("listen failed");
    }

    return status;
}

int accept_client(int serv_sock) {
    int reply_fd = -1;
    socklen_t sin_size = sizeof(struct sockaddr_storage);
    struct sockaddr_storage client_addr;

    reply_fd = accept(serv_sock,
                      (struct sockaddr *)&client_addr,
                      &sin_size);

    if (reply_fd == -1) {
        perror("accept failed");
    }

    return reply_fd;
}


/**************************************************************
 * SIGINT HANDLER
 * Triggered by CTRL+C — clean shutdown.
 **************************************************************/
void sigintHandler(int sig_num) {
    printf("\nSIGINT received — shutting down server...\n");

    pthread_mutex_lock(&rw_lock);

    printf("---- Closing active users ----\n");

    struct node *cur = head;

    while (cur) {
        printf("Closing connection for user %s (socket %d)\n",
               cur->username, cur->socket);

        // Remove user from all rooms before freeing
        struct RoomList *rl = cur->rooms;
        while (rl) {
            struct room *r = findRoom(roomHead, rl->roomname);
            if (r) removeUserFromRoom(r, cur);
            rl = rl->next;
        }

        close(cur->socket);
        cur = cur->next;
    }

    // Free user list (includes DM lists, room lists)
    freeUserList(head);
    head = NULL;

    // Free rooms (includes room member lists)
    freeRoomList(roomHead);
    roomHead = NULL;

    pthread_mutex_unlock(&rw_lock);

    // Close main server socket
    close(chat_serv_sock_fd);

    // Optional: destroy locks
    pthread_mutex_destroy(&mutex);
    pthread_mutex_destroy(&rw_lock);

    printf("Server shutdown complete.\n");
    exit(0);
}
