#include "server.h"

extern int numReaders;
extern pthread_mutex_t rw_lock;
extern pthread_mutex_t mutex;

extern struct node *head;
extern struct room *roomHead;
extern const char *server_MOTD;

/**************************************************************
 * trimwhitespace()
 * ------------------------------------------------------------
 * Trims leading and trailing whitespace from a C-string.
 **************************************************************/
static char *trimwhitespace(char *str) {
    char *end;

    while (isspace((unsigned char)*str)) str++;
    if (*str == 0) return str;

    end = str + strlen(str) - 1;
    while (end > str && isspace((unsigned char)*end)) end--;

    end[1] = '\0';
    return str;
}

/**************************************************************
 * findUserBySocket()
 * ------------------------------------------------------------
 * Helper: locate a user node by its socket FD.
 **************************************************************/
static struct node* findUserBySocket(struct node *head, int socket) {
    struct node *cur = head;
    while (cur) {
        if (cur->socket == socket) return cur;
        cur = cur->next;
    }
    return NULL;
}

/**************************************************************
 * Reader-writer helper macros
 **************************************************************/
static void reader_enter(void) {
    pthread_mutex_lock(&mutex);
    numReaders++;
    if (numReaders == 1) {
        pthread_mutex_lock(&rw_lock);
    }
    pthread_mutex_unlock(&mutex);
}

static void reader_exit(void) {
    pthread_mutex_lock(&mutex);
    numReaders--;
    if (numReaders == 0) {
        pthread_mutex_unlock(&rw_lock);
    }
    pthread_mutex_unlock(&mutex);
}

/**************************************************************
 * client_receive()
 * ------------------------------------------------------------
 * Main thread routine for each connected client.
 * Handles:
 *   - login
 *   - room create/join/leave
 *   - users/rooms listing
 *   - DM connect/disconnect
 *   - broadcast / DM messaging
 *   - exit/logout
 **************************************************************/
void *client_receive(void *ptr) {
    int client = *(int *)ptr;

    int received;
    char buffer[MAXBUFF], sbuffer[MAXBUFF], tmpbuf[MAXBUFF];
    char cmd[MAXBUFF];
    char username[32];
    char *arguments[80];
    int i;

    // Send MOTD
    send(client, server_MOTD, strlen(server_MOTD), 0);

    // Assign guest name & insert user
    snprintf(username, sizeof(username), "guest%d", client);

    pthread_mutex_lock(&rw_lock);
    head = insertFirstU(head, client, username);

    // Ensure default room exists
    roomHead = insertRoom(roomHead, DEFAULT_ROOM);
    struct room *lobby = findRoom(roomHead, DEFAULT_ROOM);

    struct node *me = findUserBySocket(head, client);
    if (me && lobby) {
        // Join Lobby both ways
        addRoomToUser(me, DEFAULT_ROOM);
        addUserToRoom(lobby, me);
    }
    pthread_mutex_unlock(&rw_lock);

    // Initial prompt
    sprintf(buffer, "chat>");
    send(client, buffer, strlen(buffer), 0);

    /**********************************************************
     * MAIN LOOP
     **********************************************************/
    while (1) {
        received = read(client, buffer, MAXBUFF - 1);
        if (received <= 0) {
            // Client disconnected
            pthread_mutex_lock(&rw_lock);
            struct node *me_disc = findUserBySocket(head, client);

            // Remove from all rooms
            if (me_disc) {
                struct RoomList *rl = me_disc->rooms;
                while (rl) {
                    struct room *r = findRoom(roomHead, rl->roomname);
                    if (r) {
                        removeUserFromRoom(r, me_disc);
                    }
                    rl = rl->next;
                }
            }

            head = removeUserBySocket(head, client);
            pthread_mutex_unlock(&rw_lock);
            close(client);
            pthread_exit(NULL);
        }

        buffer[received] = '\0';
        strcpy(cmd, buffer);
        strcpy(sbuffer, buffer);

        // ----------------- TOKENIZE -----------------
        arguments[0] = strtok(cmd, delimiters);
        i = 0;
        while (arguments[i] != NULL) {
            arguments[++i] = strtok(NULL, delimiters);
            if (arguments[i - 1] != NULL) {
                strcpy(arguments[i - 1],
                       trimwhitespace(arguments[i - 1]));
            }
        }

        if (arguments[0] == NULL) {
            sprintf(buffer, "chat>");
            send(client, buffer, strlen(buffer), 0);
            continue;
        }

        /******************************************************
         * COMMAND: create <room>
         ******************************************************/
        if (strcmp(arguments[0], "create") == 0) {
            if (!arguments[1]) {
                sprintf(buffer, "Usage: create <room>\nchat>");
                send(client, buffer, strlen(buffer), 0);
                continue;
            }

            pthread_mutex_lock(&rw_lock);
            roomHead = insertRoom(roomHead, arguments[1]);
            pthread_mutex_unlock(&rw_lock);

            sprintf(buffer, "Room \"%s\" created (or already exists).\nchat>",
                    arguments[1]);
            send(client, buffer, strlen(buffer), 0);
        }

        /******************************************************
         * COMMAND: join <room>
         ******************************************************/
        else if (strcmp(arguments[0], "join") == 0) {
            if (!arguments[1]) {
                sprintf(buffer, "Usage: join <room>\nchat>");
                send(client, buffer, strlen(buffer), 0);
                continue;
            }

            pthread_mutex_lock(&rw_lock);

            struct node *me_j = findUserBySocket(head, client);
            if (!me_j) {
                pthread_mutex_unlock(&rw_lock);
                sprintf(buffer, "Internal error: user not found.\nchat>");
                send(client, buffer, strlen(buffer), 0);
                continue;
            }

            // Ensure room exists, then join both sides
            roomHead = insertRoom(roomHead, arguments[1]);
            struct room *r = findRoom(roomHead, arguments[1]);

            if (r) {
                if (!userIsInRoom(me_j, r->name)) {
                    addRoomToUser(me_j, r->name);
                    addUserToRoom(r, me_j);
                    sprintf(buffer, "Joined room \"%s\".\nchat>", r->name);
                } else {
                    sprintf(buffer, "Already in room \"%s\".\nchat>", r->name);
                }
            } else {
                sprintf(buffer, "Could not create/join room.\nchat>");
            }

            pthread_mutex_unlock(&rw_lock);
            send(client, buffer, strlen(buffer), 0);
        }

        /******************************************************
         * COMMAND: leave <room>
         ******************************************************/
        else if (strcmp(arguments[0], "leave") == 0) {
            if (!arguments[1]) {
                sprintf(buffer, "Usage: leave <room>\nchat>");
                send(client, buffer, strlen(buffer), 0);
                continue;
            }

            pthread_mutex_lock(&rw_lock);
            struct node *me_l = findUserBySocket(head, client);
            struct room *r = findRoom(roomHead, arguments[1]);

            if (!me_l || !r) {
                sprintf(buffer, "No such room or user.\nchat>");
            } else if (!userIsInRoom(me_l, r->name)) {
                sprintf(buffer, "You are not in room \"%s\".\nchat>", r->name);
            } else {
                removeRoomFromUser(me_l, r->name);
                removeUserFromRoom(r, me_l);
                sprintf(buffer, "You have left room \"%s\".\nchat>", r->name);
            }

            pthread_mutex_unlock(&rw_lock);
            send(client, buffer, strlen(buffer), 0);
        }

        /******************************************************
         * COMMAND: rooms
         * List all rooms
         ******************************************************/
        else if (strcmp(arguments[0], "rooms") == 0) {
            reader_enter();

            struct room *cur = roomHead;
            buffer[0] = '\0';
            strcat(buffer, "Rooms:\n");
            while (cur) {
                strcat(buffer, " - ");
                strcat(buffer, cur->name);
                strcat(buffer, "\n");
                cur = cur->next;
            }

            reader_exit();
            strcat(buffer, "chat>");
            send(client, buffer, strlen(buffer), 0);
        }

        /******************************************************
         * COMMAND: users
         * List all users + their rooms
         ******************************************************/
        else if (strcmp(arguments[0], "users") == 0) {
            reader_enter();

            struct node *cur = head;
            buffer[0] = '\0';
            strcat(buffer, "Users:\n");
            while (cur) {
                strcat(buffer, " - ");
                strcat(buffer, cur->username);
                strcat(buffer, " [rooms: ");

                struct RoomList *rl = cur->rooms;
                if (!rl) {
                    strcat(buffer, "none");
                } else {
                    while (rl) {
                        strcat(buffer, rl->roomname);
                        if (rl->next) strcat(buffer, ", ");
                        rl = rl->next;
                    }
                }
                strcat(buffer, "]\n");
                cur = cur->next;
            }

            reader_exit();
            strcat(buffer, "chat>");
            send(client, buffer, strlen(buffer), 0);
        }

        /******************************************************
         * COMMAND: login <username>
         * Renames user, enforcing uniqueness.
         ******************************************************/
        else if (strcmp(arguments[0], "login") == 0) {
            if (!arguments[1]) {
                sprintf(buffer, "Usage: login <username>\nchat>");
                send(client, buffer, strlen(buffer), 0);
                continue;
            }

            pthread_mutex_lock(&rw_lock);
            struct node *me_lg = findUserBySocket(head, client);
            struct node *existing = findU(head, arguments[1]);

            if (existing && existing != me_lg) {
                sprintf(buffer, "Username '%s' already taken.\nchat>",
                        arguments[1]);
            } else if (me_lg) {
                strncpy(me_lg->username, arguments[1],
                        sizeof(me_lg->username) - 1);
                me_lg->username[sizeof(me_lg->username) - 1] = '\0';
                sprintf(buffer, "Logged in as %s\nchat>", me_lg->username);
            } else {
                sprintf(buffer, "Internal error: user not found.\nchat>");
            }

            pthread_mutex_unlock(&rw_lock);
            send(client, buffer, strlen(buffer), 0);
        }

        /******************************************************
         * COMMAND: connect <username>
         * Add DM connection
         ******************************************************/
        else if (strcmp(arguments[0], "connect") == 0) {
            if (!arguments[1]) {
                sprintf(buffer, "Usage: connect <username>\nchat>");
                send(client, buffer, strlen(buffer), 0);
                continue;
            }

            pthread_mutex_lock(&rw_lock);
            struct node *me_c = findUserBySocket(head, client);
            struct node *target = findU(head, arguments[1]);

            if (!me_c || !target) {
                sprintf(buffer, "User not found.\nchat>");
            } else if (me_c == target) {
                sprintf(buffer, "Cannot connect to yourself.\nchat>");
            } else {
                addDMConnection(me_c, target);
                sprintf(buffer, "You are now connected to %s.\nchat>",
                        target->username);
            }

            pthread_mutex_unlock(&rw_lock);
            send(client, buffer, strlen(buffer), 0);
        }

        /******************************************************
         * COMMAND: disconnect [username]
         * If username provided: drop that DM.
         * If no args: clear all DMs.
         ******************************************************/
        else if (strcmp(arguments[0], "disconnect") == 0) {
            pthread_mutex_lock(&rw_lock);
            struct node *me_dc = findUserBySocket(head, client);

            if (!me_dc) {
                pthread_mutex_unlock(&rw_lock);
                sprintf(buffer, "Internal error: user not found.\nchat>");
                send(client, buffer, strlen(buffer), 0);
                continue;
            }

            if (!arguments[1]) {
                // clear all DMs
                while (me_dc->dms) {
                    removeDMConnection(me_dc, me_dc->dms->peer);
                }
                sprintf(buffer, "All direct connections cleared.\nchat>");
            } else {
                struct node *target = findU(head, arguments[1]);
                if (!target) {
                    sprintf(buffer, "No such user '%s'.\nchat>", arguments[1]);
                } else {
                    removeDMConnection(me_dc, target);
                    sprintf(buffer, "Disconnected from %s.\nchat>",
                            target->username);
                }
            }

            pthread_mutex_unlock(&rw_lock);
            send(client, buffer, strlen(buffer), 0);
        }

        /******************************************************
         * COMMAND: help
         ******************************************************/
        else if (strcmp(arguments[0], "help") == 0) {
            sprintf(buffer,
                    "Commands:\n"
                    "  login <username>     - set your username\n"
                    "  create <room>        - create a chat room\n"
                    "  join <room>          - join a room\n"
                    "  leave <room>         - leave a room\n"
                    "  rooms                - list all rooms\n"
                    "  users                - list all users\n"
                    "  connect <username>   - start DM with user\n"
                    "  disconnect [user]    - end DM(s)\n"
                    "  exit / logout        - disconnect\n"
                    "Type message to chat in your rooms.\n"
                    "chat>");
            send(client, buffer, strlen(buffer), 0);
        }

        /******************************************************
         * COMMAND: exit / logout
         ******************************************************/
        else if (strcmp(arguments[0], "exit") == 0 ||
                 strcmp(arguments[0], "logout") == 0) {

            pthread_mutex_lock(&rw_lock);
            struct node *me_ex = findUserBySocket(head, client);

            // Remove from all rooms
            if (me_ex) {
                struct RoomList *rl = me_ex->rooms;
                while (rl) {
                    struct room *r = findRoom(roomHead, rl->roomname);
                    if (r) {
                        removeUserFromRoom(r, me_ex);
                    }
                    rl = rl->next;
                }
            }

            head = removeUserBySocket(head, client);
            pthread_mutex_unlock(&rw_lock);

            close(client);
            pthread_exit(NULL);
        }

        /******************************************************
         * DEFAULT: Chat message
         * If user has DM peers: send to all DMs only.
         * Otherwise: broadcast to all rooms the user is in.
         ******************************************************/
        else {
            // Strip trailing newline from sbuffer for cleaner prints
            char *msg = trimwhitespace(sbuffer);

            reader_enter();
            struct node *me_msg = findUserBySocket(head, client);

            if (!me_msg) {
                reader_exit();
                sprintf(buffer, "Internal error: user not found.\nchat>");
                send(client, buffer, strlen(buffer), 0);
                continue;
            }

            snprintf(tmpbuf, sizeof(tmpbuf),
                     "\n::%s> %s\nchat>",
                     me_msg->username, msg);

            // If DM mode (has peers), send only to DM peers
            if (me_msg->dms) {
                struct DMList *dl = me_msg->dms;
                while (dl) {
                    if (dl->peer && dl->peer->socket != client) {
                        send(dl->peer->socket, tmpbuf, strlen(tmpbuf), 0);
                    }
                    dl = dl->next;
                }
                reader_exit();
                continue;
            }

            // Otherwise, broadcast to all rooms user is in
            struct RoomList *rl = me_msg->rooms;
            while (rl) {
                struct room *r = findRoom(roomHead, rl->roomname);
                if (r) {
                    struct RoomMember *m = r->members;
                    while (m) {
                        if (m->user && m->user->socket != client) {
                            send(m->user->socket, tmpbuf, strlen(tmpbuf), 0);
                        }
                        m = m->next;
                    }
                }
                rl = rl->next;
            }

            reader_exit();
        }
    } // while
}
