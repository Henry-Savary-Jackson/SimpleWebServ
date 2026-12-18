#include "reactor.h"
#include "cc_common.h"
#include "cc_hashtable.h"
#include "cc_queue.h"
#include "http.h"
#include "parser.h"
#include "server.h"
#include "threadpool.h"
#include "utils.h"
#include <bits/pthreadtypes.h>
#include <fcntl.h>
#include <pthread.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>


int sendRequestToWorkerPool(Reactor *reactor, HTTPSocket *socket)
{

    pthread_mutex_lock(&socket->writeMutex);
    int ret = 0;
    while (socket->isWriting)
    {
        pthread_cond_wait(&socket->isWritingCondition, &socket->writeMutex);
    };
    socket->isWriting = true;
    // handle request
    enum cc_stat retcc = cc_queue_enqueue(socket->requestQueue, socket->currentRequest);
    socket->currentRequest = NULL;
    if (retcc != CC_OK)
    {
        // uh oh
        ret = -1;
        goto end;
    }
    socket->isWriting = false;
    pthread_cond_broadcast(&socket->isWritingCondition);

    pthread_mutex_unlock(&socket->writeMutex);

    acquireSocket(socket);
    submitTask(&server.pool, handleRequestInQueue, socket);

end:
    pthread_mutex_unlock(&socket->writeMutex);
    return ret;
}

enum http_instream_status scanNextRequest(Reactor *reactor, HTTPSocket *socket)
{
    enum http_instream_status status = RECV_SUCCESS;

    switch (socket->state)
    {
    case NO_DATA:
        socket->currentRequest = defaultAlloc.custom_alloc(sizeof(HTTPRequest));
        initHTTPRequest(socket->currentRequest, &socket->stream, &defaultAlloc);
        socket->state = FIRST_LINE;
    case FIRST_LINE:
        status = scanFirstLine(socket->currentRequest);
        if (status != RECV_SUCCESS)
        {
            break;
        }
        socket->state = READING_HEADERS;
    case READING_HEADERS:
        status = scanHeaders(socket->currentRequest);
        if (status != RECV_SUCCESS)
        {
            break;
        }
        int prepRet = prepareHTTPRequestMetadata(socket->currentRequest);
        if (prepRet)
        {
            return RECV_ERROR;
        }
        socket->state = READING_BODY;
    case READING_BODY:
        status = scanBody(socket->currentRequest);
        if (status != RECV_SUCCESS)
        {
            break;
        }
        printf("%s %d \n", socket->currentRequest->uri, socket->fd);
        fflush(stdout);
        int retDispatch = sendRequestToWorkerPool(reactor, socket);
        if (retDispatch)
        {
            status = RECV_ERROR;
        }
        socket->state = NO_DATA;
        break;
    default:
        break;
    }
    return status;
}

int read_handler(Reactor *reactor, HTTPSocket *socket)
{
    enum http_instream_status status = RECV_SUCCESS;

    pthread_mutex_lock(&socket->readMutex);

    while (socket->isReading)
    {
        pthread_cond_wait(&socket->isReadingCondition, &socket->readMutex);
    }
    acquireSocket(socket);

    socket->isReading = true;
    HTTPRequest *finalizedRequest = NULL;

    while (status != WAITING_FOR_DATA && status != RECV_ERROR)
    {
        status = scanNextRequest(reactor, socket);
        if (status == RECV_ERROR)
        {
            printf("RECV ERROR %d\n", socket->fd);
            fflush(stdout);
        }
    }
    if (status == RECV_ERROR)
    {
        int i = 0;
    }


    socket->isReading = false;
    pthread_cond_broadcast(&socket->isReadingCondition);

    pthread_mutex_unlock(&socket->readMutex);
    releaseSocket(socket);


    return 0;
}
int write_handler(Reactor *reactor, HTTPSocket *socket)
{

    enum http_outstream_status status = SEND_SUCCESS;
    pthread_mutex_lock(&socket->writeMutex);
    while (socket->isWriting)
    {
        pthread_cond_wait(&socket->isWritingCondition, &socket->writeMutex);
    }
    acquireSocket(socket);
    size_t offset = socket->stream.sendoffset;
    size_t size = socket->stream.outBuffer.size - offset;
    size_t nSent = 0;
    if (size > 0)
    {
        status = sendDataTCP(socket->fd, socket->stream.outBuffer.ptr + offset, size, &nSent);
        socket->stream.sendoffset += nSent;
    }

    socket->isWriting = false;
    pthread_cond_broadcast(&socket->isWritingCondition);

    pthread_mutex_unlock(&socket->writeMutex);
    releaseSocket(socket);

    return status == SEND_ERROR ? -1 : 0;
}
int accept_handler(Reactor *reactor, int serverfd)
{

    struct sockaddr_in cli;
    int len = sizeof(cli);
    int connfd = accept(serverfd, (struct sockaddr *)&cli, (socklen_t *)&len);
    if (connfd == -1)
    {
        perror("accept failed");
        return -1;
    }

    // struct timeval timeout;
    // timeout.tv_sec = TIMEOUT;
    // timeout.tv_usec = 0;
    // if (setsockopt(socketfd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof timeout))
    // {
    //     perror("setsockopt failed");
    //     return -1;
    // }

    setNonBlocking(connfd);

    struct epoll_event event;
    event.events = EPOLLOUT | EPOLLIN | EPOLLRDHUP | EPOLLET;
    event.data.fd = connfd;
    if (epoll_ctl(reactor->pollfd, EPOLL_CTL_ADD, connfd, &event))
    {
        perror("adding failed!");
        return -1;
    }
    HTTPSocket *socket = malloc(sizeof(HTTPSocket));
    initHTTPSocket(socket, connfd, reactor);
    enum cc_stat stat = cc_hashtable_add(reactor->fdToHTTPSocket, &socket->fd, socket);
    if (stat != CC_OK)
    {
        //uh oh
        return -1;
    }
    return 0;
}


void handleRequestInQueue(void *args)
{
    HTTPSocket *socket = args;
    pthread_mutex_lock(&socket->writeMutex);
    while (socket->isWriting)
    {
        pthread_cond_wait(&socket->isWritingCondition, &socket->writeMutex);
    }
    socket->isWriting = true;
    HTTPResponse response;
    HTTPRequest *request = NULL;

    resetHandlerThread(); // reset thread local vars
    if (!socket->keepAlive)
    {
        goto finish;
    }

    enum cc_stat stat_queue = cc_queue_poll(socket->requestQueue, (void **)&request);
    if (stat_queue != CC_OK)
    {
        goto finish;
    }

    char *connect = getHeader(request, CONNECTION_HEADER_NAME);
    socket->keepAlive = (bool)(connect && !strcmp(connect, "keep-alive"));
    initHTTPResponse(&response, request, &localAlloc);

    connection.connfd = socket->fd;
    enum http_handler_result fc_result = passRequestToFilterChain(&server.filterChain, request, &response);

    enum http_outstream_status status =
        sendResponse(&response); // send what you can, queue the rest to be written to when socket is available

finish:
    socket->isWriting = false;
    if (current_file.stream)
    {
        fclose(current_file.stream);
    }
    if (status != WAITING_FOR_SEND && status != SEND_SUCCESS)
    {
        int u = 0;
    }

    if (request)
    {

        freeHTTPRequest(request);
    }
    freeHTTPResponse(&response);

    arena_reset(&arena);

    pthread_mutex_unlock(&socket->writeMutex);
    releaseSocket(socket);
}

void *reactorEventCallback(void *arg)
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

    pthread_t self = pthread_self();
    if (args->event->events & EPOLLIN)
    {
        // printf("%zu READ \n", self);
        // fflush(stdout);
        read_handler(args->reactor, socket);
    }
    if (args->event->events & (EPOLLRDHUP))
    {
        printf("PEER RESET: %d \n", socket->fd);
        fflush(stdout);
        pthread_mutex_lock(&socket->writeMutex);
        while (socket->isWriting)
        {
            pthread_cond_wait(&socket->isWritingCondition, &socket->writeMutex);
        }
        acquireSocket(socket);
        closeSocket(socket);
        pthread_mutex_unlock(&socket->writeMutex);
        releaseSocket(socket);
        // releaseSocket(socket);
    }
    else if (args->event->events & EPOLLOUT)
    {
        // printf("%zu WRITE \n", self);
        // fflush(stdout);
        write_handler(args->reactor, socket);
    }

    // releaseSocket(socket);
    arena_reset(&arena);
    return NULL;
}

int initHTTPSocket(HTTPSocket *socket, int socketfd, Reactor *reactor)
{
    socket->fd = socketfd;
    socket->currentRequest = NULL;
    socket->isReading = false;
    socket->reactor = reactor;
    socket->keepAlive = true;
    socket->isWriting = false;
    pthread_mutex_init(&socket->readMutex, NULL);
    pthread_mutex_init(&socket->readMutex, NULL);
    pthread_cond_init(&socket->isReadingCondition, NULL);
    pthread_cond_init(&socket->isWritingCondition, NULL);
    initHTTPStream(&socket->stream, socketfd);
    socket->state = NO_DATA;
    CC_QueueConf conf;
    cc_queue_conf_init(&conf);
    conf.mem_alloc = glbl_custom_alloc;
    conf.mem_calloc = glbl_custom_calloc;
    conf.mem_free = glbl_custom_free;
    socket->refCount = 0;
    enum cc_stat stat = cc_queue_new_conf(&conf, &socket->requestQueue);
    if (stat != CC_OK)
    {
        return -1;
    }
    return 0;
}

int closeSocket(HTTPSocket *socket)
{
    struct epoll_event event;
    event.events = EPOLLIN | EPOLLOUT | EPOLLRDHUP;
    epoll_ctl(socket->reactor->pollfd, EPOLL_CTL_DEL, socket->fd, &event);
    cc_hashtable_remove(socket->reactor->fdToHTTPSocket, &socket->fd, NULL);
    cc_queue_destroy(socket->requestQueue);
    shutdown(socket->fd, SHUT_WR); // send fin
    socket->keepAlive = false;
    close(socket->fd);
    return 0;
}


int initReactor(Reactor *reactor, Server *server, int epollfd)
{
    reactor->server = server;
    reactor->pollfd = epollfd;
    CC_HashTableConf conf;
    cc_hashtable_conf_init(&conf);
    conf.key_length = sizeof(int);
    conf.mem_alloc = glbl_custom_alloc;
    conf.mem_calloc = glbl_custom_calloc;
    conf.mem_free = glbl_custom_free;
    enum cc_stat stat = cc_hashtable_new_conf(&conf, &reactor->fdToHTTPSocket);
    if (stat != CC_OK)
    {
        return -1;
    }
    return 0;
}


void acquireSocket(HTTPSocket *socket)
{
    // pthread_mutex_lock(&socket->readMutex);

    // while (socket->isReading)
    // {
    //     pthread_cond_wait(&socket->isReadingCondition, &socket->readMutex);
    // }
    // socket->isReading = true;
    socket->refCount ++;

    // socket->isReading = false;

    // pthread_mutex_unlock(&socket->readMutex);

}

void releaseSocket(HTTPSocket *socket)
{
    pthread_mutex_t *mut = &socket->readMutex;
    pthread_mutex_lock(mut);

    while (socket->isReading)
    {
        pthread_cond_wait(&socket->isReadingCondition, mut);
    }
    socket->isReading = true;
    socket->refCount--;

    if (socket->refCount <= 0 && !socket->keepAlive && socket->stream.sendoffset >= socket->stream.outBuffer.size)
    {
        free((void *)socket);
    }
    else
    {
        socket->isReading = false;
        pthread_mutex_unlock(mut);
    }
}
