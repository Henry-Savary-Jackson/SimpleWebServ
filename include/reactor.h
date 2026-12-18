
#include "cc_queue.h"
#include "http.h"
#include "server.h"
#include "cc_hashtable.h"
#include "utils.h"
#include <bits/pthreadtypes.h>
#include <stdatomic.h>

enum HTTPSocketState
{
    NO_DATA,
    FIRST_LINE,
    READING_HEADERS,
    READING_BODY,
    HANDLER_WORKING,
    WRITING_RESPONSE,
};
typedef struct {
    int pollfd;
    Server * server;
    CC_HashTable*fdToHTTPSocket;
} Reactor;


typedef struct
{
    int fd;
    enum HTTPSocketState state;
    HTTPStream stream;
    CC_Queue * requestQueue;

    bool isReading;
    pthread_mutex_t readMutex;
    pthread_cond_t isReadingCondition;

    bool isWriting;
    pthread_mutex_t writeMutex;
    pthread_cond_t isWritingCondition;

    HTTPRequest* currentRequest;

    bool keepAlive;

    Reactor* reactor;

    atomic_int refCount;

    Allocator* allocator;

} HTTPSocket;

int initReactor(Reactor* reactor, Server* server, int epollfd);
int initHTTPSocket(HTTPSocket* socket, int socketfd, Reactor* reactor, Allocator* allocator);

int read_handler(Reactor* reactor, HTTPSocket* socket);
int write_handler(Reactor* reactor, HTTPSocket* socket);
int accept_handler(Reactor* reactor, int serverfd);

void handleRequestInQueue(void* args);

int closeSocket(HTTPSocket* socket);

void *reactorEventCallback(void *arg);

void acquireSocket( HTTPSocket*socket);
void releaseSocket( HTTPSocket*socket);
