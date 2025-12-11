#ifndef LIST_H
#define LIST_H

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>

/**************************************************************
 * ROOM MEMBER STRUCT
 * ------------------------------------------------------------
 * A room contains a linked list of its members.
 * This avoids conflicting with the global user list's "next" pointer.
 **************************************************************/
struct node;  // forward declaration

struct RoomMember {
    struct node *user;
    struct RoomMember *next;
};


/**************************************************************
 * PER-USER ROOM MEMBERSHIP LIST
 * ------------------------------------------------------------
 * Each user maintains a list of rooms they belong to.
 **************************************************************/
struct RoomList {
    char roomname[30];
    struct RoomList *next;
};


/**************************************************************
 * PER-USER DIRECT MESSAGE CONNECTION LIST
 * ------------------------------------------------------------
 * Each user may have multiple DM peers simultaneously.
 **************************************************************/
struct DMList {
    struct node *peer;
    struct DMList *next;
};


/**************************************************************
 * USER STRUCT
 * ------------------------------------------------------------
 * Represents a connected client in the global user list.
 *
 * username  : user's display name
 * socket    : client socket FD
 * rooms     : linked list of rooms user belongs to
 * dms       : linked list of DM connections
 * next      : next user in the global user list
 **************************************************************/
struct node {
    char username[30];
    int socket;

    struct RoomList *rooms;   // Multi-room support
    struct DMList   *dms;     // Multiple DM peers

    struct node *next;        // global user list pointer
};


/**************************************************************
 * ROOM STRUCT
 * ------------------------------------------------------------
 * Represents a named chat room.
 * Contains a linked list of members (RoomMember).
 **************************************************************/
struct room {
    char name[30];
    struct RoomMember *members;
    struct room *next;
};


/**************************************************************
 * USER LIST FUNCTIONS
 **************************************************************/

struct node* insertFirstU(struct node *head, int socket, char *username);
struct node* findU(struct node *head, char* username);
struct node* removeUserBySocket(struct node *head, int socket);
void freeUserList(struct node *head);


/**************************************************************
 * ROOM LIST FUNCTIONS
 **************************************************************/

struct room* insertRoom(struct room *head, const char *roomname);
struct room* findRoom(struct room *head, const char *roomname);
void freeRoomList(struct room *head);


/**************************************************************
 * USER ROOM MEMBERSHIP HELPERS
 **************************************************************/

void addRoomToUser(struct node *user, const char *roomname);
void removeRoomFromUser(struct node *user, const char *roomname);
bool userIsInRoom(struct node *user, const char *roomname);


/**************************************************************
 * ROOM MEMBERSHIP HELPERS
 **************************************************************/

void addUserToRoom(struct room *room, struct node *user);
void removeUserFromRoom(struct room *room, struct node *user);


/**************************************************************
 * DIRECT MESSAGE LIST HELPERS
 **************************************************************/

void addDMConnection(struct node *user, struct node *peer);
void removeDMConnection(struct node *user, struct node *peer);
void clearAllDMConnectionsFor(struct node *user, struct node *target);

#endif
