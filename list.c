#include "list.h"

/**************************************************************
 * USER LIST FUNCTIONS
 **************************************************************/

/**
 * insertFirstU()
 * ------------------------------------------------------------
 * Insert a newly connected user into the global user list.
 */
struct node* insertFirstU(struct node *head, int socket, char *username) {
    struct node *newNode = malloc(sizeof(struct node));
    if (!newNode) {
        perror("malloc failed for user node");
        return head;
    }

    strncpy(newNode->username, username, sizeof(newNode->username) - 1);
    newNode->username[sizeof(newNode->username) - 1] = '\0';

    newNode->socket = socket;

    newNode->rooms = NULL;   // No rooms yet
    newNode->dms   = NULL;   // No DM peers yet

    newNode->next = head;    // Insert at front
    return newNode;
}


/**
 * findU()
 * ------------------------------------------------------------
 * Linear search through the global user list by username.
 */
struct node* findU(struct node *head, char* username) {
    while (head) {
        if (strcmp(head->username, username) == 0)
            return head;
        head = head->next;
    }
    return NULL;
}


/**
 * removeUserBySocket()
 * ------------------------------------------------------------
 * Removes a user from the global user list.
 * Also removes the user from all rooms and all DM connections.
 */
struct node* removeUserBySocket(struct node *head, int socket) {
    struct node *cur = head;
    struct node *prev = NULL;

    while (cur) {
        if (cur->socket == socket) {

            /* Cleanup: remove user from every room's member list */
            // This requires list of rooms; cleanup happens in server layer
            // (server_client.c will call removeUserFromRoom() for each)

            /* Cleanup: remove DM references to this user from all users */
            struct node *walker = head;
            while (walker) {
                clearAllDMConnectionsFor(walker, cur);
                walker = walker->next;
            }

            /* Remove from global list */
            if (prev) prev->next = cur->next;
            else head = cur->next;

            /* Free user-owned lists */
            // free room memberships
            struct RoomList *rl = cur->rooms;
            while (rl) {
                struct RoomList *tmp = rl;
                rl = rl->next;
                free(tmp);
            }

            // free DM list
            struct DMList *dl = cur->dms;
            while (dl) {
                struct DMList *tmp = dl;
                dl = dl->next;
                free(tmp);
            }

            free(cur);
            return head;
        }

        prev = cur;
        cur = cur->next;
    }

    return head;
}


/**
 * freeUserList()
 * ------------------------------------------------------------
 * Frees all users and their associated room/DM lists.
 */
void freeUserList(struct node *head) {
    while (head) {
        struct node *tmp = head;

        // free rooms
        struct RoomList *rl = head->rooms;
        while (rl) {
            struct RoomList *next = rl->next;
            free(rl);
            rl = next;
        }

        // free DMs
        struct DMList *dl = head->dms;
        while (dl) {
            struct DMList *next = dl->next;
            free(dl);
            dl = next;
        }

        head = head->next;
        free(tmp);
    }
}



/**************************************************************
 * ROOM LIST FUNCTIONS
 **************************************************************/

/**
 * insertRoom()
 * ------------------------------------------------------------
 * Add a room if it does not already exist.
 */
struct room* insertRoom(struct room *head, const char *roomname) {
    struct room *cur = head;

    while (cur) {
        if (strcmp(cur->name, roomname) == 0)
            return head; // duplicate, do nothing
        cur = cur->next;
    }

    struct room *newRoom = malloc(sizeof(struct room));
    if (!newRoom) {
        perror("malloc failed for room");
        return head;
    }

    strncpy(newRoom->name, roomname, sizeof(newRoom->name) - 1);
    newRoom->name[sizeof(newRoom->name) - 1] = '\0';

    newRoom->members = NULL;
    newRoom->next = head;

    return newRoom;
}


/**
 * findRoom()
 * ------------------------------------------------------------
 * Lookup room by name.
 */
struct room* findRoom(struct room *head, const char *roomname) {
    while (head) {
        if (strcmp(head->name, roomname) == 0)
            return head;
        head = head->next;
    }
    return NULL;
}


/**
 * freeRoomList()
 * ------------------------------------------------------------
 * Free all rooms and their member lists.
 * (Members themselves are not freed; they belong to global user list)
 */
void freeRoomList(struct room *head) {
    while (head) {
        struct room *tmp = head;

        struct RoomMember *m = head->members;
        while (m) {
            struct RoomMember *next = m->next;
            free(m);
            m = next;
        }

        head = head->next;
        free(tmp);
    }
}



/**************************************************************
 * USER ROOM MEMBERSHIP HELPERS
 **************************************************************/

/**
 * addRoomToUser()
 * ------------------------------------------------------------
 * Add a room to a user's membership list if not already in it.
 */
void addRoomToUser(struct node *user, const char *roomname) {
    if (!user) return;

    struct RoomList *cur = user->rooms;
    while (cur) {
        if (strcmp(cur->roomname, roomname) == 0)
            return; // already in room
        cur = cur->next;
    }

    struct RoomList *newNode = malloc(sizeof(struct RoomList));
    if (!newNode) {
        perror("malloc RoomList");
        return;
    }

    strncpy(newNode->roomname, roomname, sizeof(newNode->roomname) - 1);
    newNode->roomname[sizeof(newNode->roomname) - 1] = '\0';

    newNode->next = user->rooms;
    user->rooms = newNode;
}


/**
 * removeRoomFromUser()
 * ------------------------------------------------------------
 * Removes a room from the user's membership list.
 */
void removeRoomFromUser(struct node *user, const char *roomname) {
    if (!user) return;

    struct RoomList *cur = user->rooms;
    struct RoomList *prev = NULL;

    while (cur) {
        if (strcmp(cur->roomname, roomname) == 0) {
            if (prev) prev->next = cur->next;
            else user->rooms = cur->next;
            free(cur);
            return;
        }
        prev = cur;
        cur = cur->next;
    }
}


/**
 * userIsInRoom()
 * ------------------------------------------------------------
 * Returns TRUE if the user belongs to the specified room.
 */
bool userIsInRoom(struct node *user, const char *roomname) {
    struct RoomList *rl = user->rooms;
    while (rl) {
        if (strcmp(rl->roomname, roomname) == 0)
            return true;
        rl = rl->next;
    }
    return false;
}



/**************************************************************
 * ROOM MEMBERSHIP HELPERS
 **************************************************************/

/**
 * addUserToRoom()
 * ------------------------------------------------------------
 * Add a user pointer to a room's membership list.
 */
void addUserToRoom(struct room *room, struct node *user) {
    if (!room || !user) return;

    struct RoomMember *cur = room->members;
    while (cur) {
        if (cur->user == user)
            return; // already a member
        cur = cur->next;
    }

    struct RoomMember *newMem = malloc(sizeof(struct RoomMember));
    if (!newMem) {
        perror("malloc RoomMember");
        return;
    }

    newMem->user = user;
    newMem->next = room->members;
    room->members = newMem;
}


/**
 * removeUserFromRoom()
 * ------------------------------------------------------------
 * Removes a user from a room's membership list.
 */
void removeUserFromRoom(struct room *room, struct node *user) {
    if (!room || !user) return;

    struct RoomMember *cur = room->members;
    struct RoomMember *prev = NULL;

    while (cur) {
        if (cur->user == user) {
            if (prev) prev->next = cur->next;
            else room->members = cur->next;
            free(cur);
            return;
        }
        prev = cur;
        cur = cur->next;
    }
}



/**************************************************************
 * DM CONNECTION HELPERS
 **************************************************************/

/**
 * addDMConnection()
 * ------------------------------------------------------------
 * Adds a DM peer to a user's DM list.
 */
void addDMConnection(struct node *user, struct node *peer) {
    if (!user || !peer || user == peer) return;

    struct DMList *cur = user->dms;
    while (cur) {
        if (cur->peer == peer)
            return; // already connected
        cur = cur->next;
    }

    struct DMList *newDM = malloc(sizeof(struct DMList));
    if (!newDM) {
        perror("malloc DMList");
        return;
    }

    newDM->peer = peer;
    newDM->next = user->dms;
    user->dms = newDM;
}


/**
 * removeDMConnection()
 * ------------------------------------------------------------
 * Remove a specific DM peer from a user.
 */
void removeDMConnection(struct node *user, struct node *peer) {
    if (!user) return;

    struct DMList *cur = user->dms;
    struct DMList *prev = NULL;

    while (cur) {
        if (cur->peer == peer) {
            if (prev) prev->next = cur->next;
            else user->dms = cur->next;
            free(cur);
            return;
        }
        prev = cur;
        cur = cur->next;
    }
}


/**
 * clearAllDMConnectionsFor()
 * ------------------------------------------------------------
 * Removes all DM references to a specific user.
 */
void clearAllDMConnectionsFor(struct node *user, struct node *target) {
    if (!user) return;

    struct DMList *cur = user->dms;
    struct DMList *prev = NULL;

    while (cur) {
        if (cur->peer == target) {
            if (prev) prev->next = cur->next;
            else user->dms = cur->next;

            struct DMList *tmp = cur;
            cur = cur->next;
            free(tmp);
            continue;
        }
        prev = cur;
        cur = cur->next;
    }
}
