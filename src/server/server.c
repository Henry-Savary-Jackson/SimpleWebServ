#include "server.h"
#include "auth.h"
#include "cc_array.h"
#include "cc_common.h"
#include "cc_deque.h"
#include "cc_hashtable.h"
#include "http.h"
#include "threadpool.h"
#include "utils.h"
#include <arpa/inet.h>
#include <asm-generic/errno-base.h>
#include <asm-generic/errno.h>
#include <bits/pthreadtypes.h>
#include <curl/curl.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <parser.h>
#include <pthread.h>
#include <reactor.h>
#include <sched.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <threads.h>
#include <time.h>
#include <unistd.h>

#define MAX_CONN 10000

thread_local Arena arena;
thread_local Connection connection;
thread_local Route *current_route = NULL;
thread_local RequestHandler *current_handler = NULL;
thread_local RequestFile current_file;
Arena glblArena;
Server server;
CORSArgs glblCORS = {false, "*"};

void *custom_alloc(size_t size)
{
    return arena_alloc(&arena, size);
}
void *custom_calloc(size_t blocks, size_t size)
{
    void *ptr = custom_alloc(blocks * size);
    memset(ptr, 0, blocks * size);
    return ptr;
}
void custom_free(void *ptr)
{
    arena_trim(&arena);
}
char *custom_strdup(char *str)
{
    return arena_strdup(&arena, str);
}

void *glbl_custom_alloc(size_t size)
{
    return arena_alloc(&glblArena, size);
};
void *glbl_custom_calloc(size_t blocks, size_t size)
{
    void *ptr = glbl_custom_alloc(blocks * size);
    memset(ptr, 0, blocks * size);
    return ptr;
};

void glbl_custom_free(void *ptr)
{
    arena_trim(&glblArena);
}
char *glbl_custom_strdup(char *str)
{
    return arena_strdup(&glblArena, str);
}

void initServer(Server *server, char *host, char *name, char *webroot, int maxWorkers)
{


    server->host = arena_strdup(&arena, host);
    server->name = arena_strdup(&arena, name);
    server->webroot = arena_strdup(&arena, webroot);

    server->port = -1;
    server->maxWorkers = maxWorkers;
    initThreadPool(&server->pool, maxWorkers);
    server->ipAddr = NULL;
    server->socketfd = socket(AF_INET, SOCK_STREAM, 0);
    memset(&server->sock, 0, sizeof(struct sockaddr_in));
    initRouter(&server->router);

    CC_HashTableConf conf;
    configureHTTPDictGlobal(&conf);
    cc_hashtable_new_conf(&conf, &sessionIDToCSRF);

    initServerFilterChain(server);
}

void initServerFilterChain(Server *server)
{
    initRequestFilterChain(&server->filterChain);
    CORSArgs *cors = glbl_custom_alloc(sizeof(CORSArgs));
    *cors = (CORSArgs){false, "*"};
    chainFilter(&server->filterChain, globalOptionsFilter, NULL);
    chainFilter(&server->filterChain, routingFilter, &server->router);
    chainFilter(&server->filterChain, handlerCORSFilter, NULL);
    chainFilter(&server->filterChain, optionsFilter, NULL);
    chainFilter(&server->filterChain, enterRouteFilter, NULL);
}

void addFileSystemHandlerServer(Server *server, FileSystemHandler *handler)
{
    addFileSystemHandler(&server->router, handler);
}

void freeServer(Server *server)
{
    if (server->socketfd)
    {
        close(server->socketfd);
    }
    arena_free(&arena);
}

void setServerAddress(Server *server, char *ipAddr, int port)
{
    server->port = port;
    server->ipAddr = arena_strdup(&arena, ipAddr);
    server->sock.sin_addr.s_addr = inet_addr(ipAddr);
    server->sock.sin_port = htons(port);
    server->sock.sin_family = AF_INET;
}

int setNonBlocking(int socketfd)
{
    return fcntl(socketfd, F_SETFL, O_NONBLOCK);
}

int bindSocket(Server *server)
{
    // initialize
    int reuseaddr = 1;
    if (setsockopt(server->socketfd, SOL_SOCKET, SO_REUSEADDR, &reuseaddr, sizeof(reuseaddr)))
    {
        perror("setsockopt failed");
        return -1;
    }

    if (setNonBlocking(server->socketfd))
    {
        perror("set non block failed");
        return -1;
    }

    int result = bind(server->socketfd, (struct sockaddr *)&server->sock, sizeof(server->sock));
    if (result)
    {
        if (errno == EADDRINUSE)
        {
            printf("Address already in use!\n");
        }
        printf("%d Failed to bind to port!\n", errno);
        return -1;
    }
    printf("PID: %d \nPort %d bound on address %s !\n", getpid(), server->port, server->ipAddr);
    return 0;
}
void callbackAccept(void *data)
{
    struct
    {
        int connfd;
        Server *server;
    } *args = data;
    shutdown(args->connfd, SHUT_WR);
    close(args->connfd);
    free(data);
}

void *fileEventCallBack(void *arg)
{
    struct
    {
        Reactor *reactor;
        struct epoll_event *event;
    } *args = arg;

    int socketfd = args->event->data.fd;
    HTTPSocket *socket;
    enum cc_stat ret = cc_hashtable_get(args->reactor->fdToHTTPSocket, &socketfd, (void **)&socket);
    if (ret != CC_OK)
    {
        // error
        return NULL;
    }
    if (args->event->events & EPOLLHUP)
    {
        pthread_mutex_lock(&socket->writeMutex);
        while (socket->isWriting)
        {
            pthread_cond_wait(&socket->isWritingCondition, &socket->writeMutex);
        }
        closeSocket(socket);
        pthread_mutex_unlock(&socket->writeMutex);
    }
    else if (args->event->events & EPOLLIN)
    {
        read_handler(args->reactor, socket);
    }
    else if (args->event->events & EPOLLOUT)
    {
        write_handler(args->reactor, socket);
    }
    arena_reset(&arena);
    return NULL;
}


void launch(Server *server)
{

    int listen_result = listen(server->socketfd, MAX_CONN);

    if (listen_result)
    {
        printf("Error listening!\n");
        return;
    }
    startThreadPool(&server->pool);
    int epollfd = epoll_create1(0);

    struct epoll_event event;
    event.events = EPOLLIN | EPOLLOUT | EPOLLET;
    event.data.fd = server->socketfd;

    if (epoll_ctl(epollfd, EPOLL_CTL_ADD, server->socketfd, &event) == -1)
    {
        perror("epoll_ctl: server_fd");
        return;
    }

    struct epoll_event events[MAX_EVENTS];

    Reactor reactor;
    initReactor(&reactor, server, epollfd);

    while (true)
    {
        int nevents = epoll_wait(epollfd, events, MAX_EVENTS, 0);
        if (nevents < 0)
        {
            switch (errno)
            {
            case EINTR:
                continue;
            default:
                break;
            }
        }
        for (int i = 0; i < nevents; i++)
        {
            if ((events[i].events & EPOLLIN) && events[i].data.fd == server->socketfd)
            {
                accept_handler(&reactor, server->socketfd);
                continue;
            }

            pthread_t *thread = glbl_custom_alloc(sizeof(pthread_t));
            struct
            {
                Reactor *reactor;
                struct epoll_event *event;
            } *arg = glbl_custom_alloc(sizeof(reactor) + sizeof(struct epoll_event *));
            arg->event = &events[i];
            arg->reactor = &reactor;
            pthread_create(thread, NULL, fileEventCallBack, arg);
        }
    }
}

// use for route matching
enum http_method getIntendedHTTPMethod(HTTPRequest *request)
{
    enum http_method method_match = request->method;
    if (request->method == OPTIONS)
    {
        char *request_method_header = getHeader(request, REQUEST_CORS_METHOD_HEADER_NAME);
        if (request_method_header == NULL)
        {
            // the header is not found, failed to match route then
            return UNKNOWN_METHOD;
        }
        method_match = HTTP_METHOD(request_method_header);
    }
    return method_match;
}

int checkHTTPMethod(Route *route, enum http_method method)
{
    if (method == OPTIONS)
    {
        return 0;
    }
    return route->handlers[method].filterChain.size > 0 ? 0 : -1;
}

enum http_handler_result routingFilter(HTTPRequest *request, HTTPResponse *response, void *currentFilter)
{
    RequestFilter *filter = currentFilter;
    Router *router = filter->args;

    current_route = NULL;
    current_handler = NULL;
    int resultMatch = longestPrefixMatch(router, request, &current_route, &current_handler);

    switch (resultMatch)
    {
    case -1:
        makeNotFound(response, "No request handler found!");
        return HTTP_ERROR;
    case -2:
        makeMethodNotSupported(response, "Method not supported for endpoint!");
        setAllowHeader(response, current_route);
        return HTTP_ERROR;
    default:
        break;
    }
    assert(current_route != NULL);
    assert(current_handler != NULL);


    enum http_handler_result result_rest = doNextFilter(filter, request, response);
    if (result_rest != SUCCESSFUL)
    {
        return result_rest;
    }
    return result_rest;
}

enum http_handler_result enterRouteFilter(HTTPRequest *request, HTTPResponse *response, void *currentFilter)
{
    assert(current_route != NULL);
    if (current_route == NULL)
    {
        makeNotFound(response, "Route is null!");
        return HTTP_ERROR;
    }
    return handleRequestRouter(current_route, request, response);
}


void resetHandlerThread()
{
    if (curl)
    {
        curl_free(curl);
    }
    curl = curl_easy_init();
    memset(&current_user, 0, sizeof(current_user));
    current_route = NULL;
    current_handler = NULL;
    memset(&current_file, 0, sizeof(current_file));
}


void shutDownServer(Server *server)
{
    shutDownThreadPool(&server->pool);
    freeServer(server);
}
