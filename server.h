/* ============================
 * System Header Files
 * ============================
 * These provide access to:
 *   - standard C library
 *   - POSIX networking (sockets, TCP/IP)
 *   - file descriptors
 *   - multithreading (pthread)
 *   - signals and process control
 * ============================
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>         // read(), write(), close()
#include <sys/types.h>
#include <sys/socket.h>     // socket(), bind(), listen(), accept()
#include <netinet/in.h>     // sockaddr_in
#include <arpa/inet.h>      // inet_ntoa(), htons()
#include <fcntl.h>          // file descriptor controls
#include <sys/stat.h>
#include <signal.h>         // signal(), SIGINT
#include <sys/wait.h>
#include <netdb.h>
#include <ctype.h>
#include <pthread.h>        // threads, mutexes

/* ============================
 * Local Header Files
 * ============================
 * "list.h" defines:
 *   - user list structures
 *   - room list structures
 *   - operations for inserting/removing/searching
 * ============================
 */
#include "list.h"

/* ============================
 * CONSTANTS & DEFINITIONS
 * ============================
 */

#define MAX_READERS 25   // Maximum number of simultaneous reader threads
#define TRUE   1
#define FALSE  0

#define PORT 8888        // Server port for TCP connections
#define delimiters " "   // Token delimiter for command parsing
#define max_clients 30   // Max number of connected clients
#define DEFAULT_ROOM "Lobby" // Initial global chat room

#define MAXBUFF 2096     // Maximum message buffer size
#define BACKLOG 2        // Number of pending connections in listen() queue

/* ============================
 * GLOBAL SYNCHRONIZATION STATE
 * ============================
 * These are defined in server.c but referenced from other files.
 * They implement a classic Readers–Writers synchronization pattern:
 *
 *   - numReaders : current count of threads reading shared structures
 *   - mutex      : protects numReaders counter
 *   - rw_lock    : write lock for user list & room list
 *
 * They allow:
 *   - multiple concurrent readers
 *   - single exclusive writer
 *
 * This prevents race conditions when:
 *   - clients join rooms
 *   - users are added/removed
 *   - rooms are created/destroyed
 */

extern int numReaders;               // number of active readers
extern pthread_mutex_t mutex;        // protects numReaders
extern pthread_mutex_t rw_lock;      // write lock for user/room modifications

/* ============================
 * GLOBAL STATE DECLARATIONS
 * ============================
 */

extern struct node *head;            // Head of user linked list
extern struct room *roomHead;        // Head of room linked list

extern const char *server_MOTD;      // Message-of-the-day shown to clients

/* ============================
 * FUNCTION PROTOTYPES
 * ============================
 * Declared here so other .c files can:
 *   - start server socket
 *   - accept clients
 *   - spawn per-client threads
 *   - catch SIGINT (CTRL+C)
 */

int get_server_socket();                      // create unbound TCP socket
int start_server(int serv_socket, int backlog); // call listen()
int accept_client(int serv_sock);             // accept incoming TCP session

void sigintHandler(int sig_num);              // graceful shutdown handler
void *client_receive(void *ptr);              // per-client thread handler

