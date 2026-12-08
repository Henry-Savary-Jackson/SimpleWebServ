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
#include <asm-generic/errno.h>
#include <curl/curl.h>
#include <errno.h>
#include <math.h>
#include <parser.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <threads.h>
#include <time.h>
#include <unistd.h>

#define MAX_CONN 5

thread_local Arena arena;
thread_local Connection connection;
thread_local Route *current_route = NULL;
thread_local RequestHandler * current_handler = NULL;
thread_local RequestFile current_file;
Arena glblArena;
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

void initServer(Server **server_p, char *host, char *name, char *webroot, int maxWorkers)
{

    Server *server = malloc(sizeof(Server));
    *server_p = server;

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

int bindSocket(Server *server)
{
    // initialize
    int reuseaddr = 1;
    if (setsockopt(server->socketfd, SOL_SOCKET, SO_REUSEADDR, &reuseaddr, sizeof(reuseaddr)))
    {
        perror("setsockopt failed");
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
    handleConnection(args->connfd, args->server);
    shutdown(args->connfd, SHUT_WR);
    close(args->connfd);
    free(data);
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
    while (true)
    {
        struct sockaddr_in cli;

        int len = sizeof(cli);

        int connfd = accept(server->socketfd, (struct sockaddr *)&cli, (socklen_t *)&len);

        if (connfd < 0)
        {
            if (errno && errno != EINTR)
            {
                printf("\npid:%d Server accept failed!\n", getpid());
                return;
            }
            continue;
        }
        struct timeval timeout;
        timeout.tv_sec = TIMEOUT;
        timeout.tv_usec = 0;

        if (setsockopt(connfd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof timeout))
        {
            perror("setsockopt failed");
            return;
        }


        // link thread pool server nad socket fd to new thread
        typedef struct
        {
            int connfd;
            Server *server;
        } callback_args;
        callback_args *args = malloc(sizeof(callback_args));
        args->connfd = connfd;
        args->server = server;
        submitTask(&server->pool, callbackAccept, args);
    }
}

// use for route matching
enum http_method getIntendedHTTPMethod(HTTPRequest* request){
    enum http_method method_match  = request->method;
    if (request->method == OPTIONS)
    {
        char * request_method_header = getHeader(request,REQUEST_CORS_METHOD_HEADER_NAME );
        if (request_method_header == NULL){
            // the header is not found, failed to match route then
            return UNKNOWN_METHOD;
        }
        method_match = HTTP_METHOD(request_method_header);
    }
    return method_match;
}

int checkHTTPMethod(Route *route, enum http_method method)
{
    if (method == OPTIONS){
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

enum http_handler_result prepareRequest(HTTPRequest *request, HTTPResponse *response, Server *server)
{
    int result = scanFirstLine(request);
    if (result == -1)
    {
        makeBadRequest(response, "Failed to read first line!");
        return FIRST_LINE_ERROR;
    }

    result = scanHeaders(request);

    if (result == -1)
    {
        makeBadRequest(response, "Failed to read headers!");
        return HEADER_ERROR;
    }

    setRequest(response, request);

    result = prepareHTTPRequestMetadata(request, response);
    if (result < 0)
    {
        makeBadRequest(response, "Failed to parse metadata!");
        return METADATA_ERROR;
    }

    result = transferCodingFilter(request, response, NULL);
    if (result < 0)
    {
        makeBadRequest(response, "Failed to scan body!");
        return SCAN_BODY_ERROR;
    }

    result = encodingFilter(request, response, NULL);
    if (result < 0)
    {
        makeBadRequest(response, "Failed to decompress body!");
        return SCAN_BODY_ERROR;
    }

    return SUCCESSFUL;
}

void resetHandlerThread() {
    if (curl){
        curl_free(curl);
        curl = curl_easy_init();
    }
    memset(&current_user, 0, sizeof(current_user));
    current_route = NULL;
    current_handler = NULL;
    memset(&current_file, 0, sizeof(current_file));
}




void handleConnection(int connfd, Server *server)
{
    bool keepAlive = true;
    connection.connfd = connfd;
    while (keepAlive)
    {
        // reset current user
        resetHandlerThread();
        assert(curl);

        HTTPRequest request;
        initHTTPRequest(&request);

        HTTPResponse response;
        initHTTPResponse(&response);

        HTTPStream inStream;
        initHTTPStream(&inStream, connfd);
        request.inputStream = &inStream;


        enum http_handler_result handler_result = prepareRequest(&request, &response, server);
        if (handler_result != SUCCESSFUL)
        {
            keepAlive = false;
            goto send_resp;
        }

        enum http_handler_result fc_result = passRequestToFilterChain(&server->filterChain, &request, &response);

    send_resp:
        sendResponse(&response, connfd);
    free_code:
        if (current_file.stream){
            fclose(current_file.stream);
        }
        freeHTTPRequest(&request);
        freeHTTPResponse(&response);
        arena_reset(&arena);
    }
}


void shutDownServer(Server *server)
{
    shutDownThreadPool(&server->pool);
    freeServer(server);
}
