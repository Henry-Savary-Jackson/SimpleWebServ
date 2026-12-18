#include "arena.h"
#include "cc_deque.h"
#include "cc_hashtable.h"
#include "memory/cc_dynamic_pool.h"
#include "server.h"
#include <asm-generic/errno-base.h>
#include <asm-generic/errno.h>
#include <assert.h>
#include <errno.h>
#include <http.h>
#include <pthread.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <utils.h>


const int HTTP_OK = 200;
const int HTTP_NO_CONTENT = 204;
const int HTTP_PARTIAL_CONTENT = 206;
const int HTTP_MOVED = 301;
const int HTTP_NOT_MODIFIED = 304;
const int HTTP_BAD_REQUEST = 400;
const int HTTP_UNAUTHORIZED = 401;
const int HTTP_FORBIDDEN = 403;
const int HTTP_NOT_FOUND = 404;
const int HTTP_METHOD_UNSUPPORTED = 405;
const int HTTP_NOT_ACCEPTED = 406;
const int HTTP_CONTENT_LENGTH_REQUIRED = 411;
const int HTTP_UNSUPPORTED_MEDIA_TYPE = 415;
const int HTTP_RANGE_NOT_SATISFIABLE = 416;
const int HTTP_SERVER_ERROR = 500;

const char *HTTP_OK_PHRASE = "OK";
const char *HTTP_NO_CONTENT_PHRASE = "No Content";
const char *HTTP_PARTIAL_CONTENT_PHRASE = "Partial Content";
const char *HTTP_MOVED_PHRASE = "Moved Permanently";
const char *HTTP_NOT_MODIFIED_PHRASE = "Not Modified";
const char *HTTP_BAD_REQUEST_PHRASE = "Bad Request";
const char *HTTP_UNAUTHORIZED_PHRASE = "Unauthorized";
const char *HTTP_FORBIDDEN_PHRASE = "Forbidden";
const char *HTTP_NOT_FOUND_PHRASE = "Not Found";
const char *HTTP_METHOD_UNSUPPORTED_PHRASE = "Method Not Allowed";
const char *HTTP_NOT_ACCEPTED_PHRASE = "Not Acceptable";
const char *HTTP_CONTENT_LENGTH_REQUIRED_PHRASE = "Length Required";
const char *HTTP_UNSUPPORTED_MEDIA_TYPE_PHRASE = "Unsupported Media Type";
const char *HTTP_RANGE_NOT_SATISFIABLE_PHRASE = "Range Not Satisfiable";
const char *HTTP_SERVER_ERROR_PHRASE = "Internal Server Error";

CC_HashTable *code_to_phrase;
const char *HTTP_LINE_END_TOK = "\r\n";
const int HTTP_LINE_END_TOK_SIZE = strlen("\r\n");

const char *http_method_arr[HTTP_NUM_SUPPORTED_METHODS + 1] = {HTTP_METHOD_GET,
                                                               HTTP_METHOD_POST,
                                                               HTTP_METHOD_PUT,
                                                               HTTP_METHOD_DELETE,
                                                               HTTP_METHOD_HEAD,
                                                               HTTP_METHOD_OPTIONS,
                                                               METHOD_UNKNOWN_STR};
const char *http_encoding_arr[HTTP_NUM_SUPPORTED_ENCODINGS + 2] = {
    GZIP_HEADER_VALUE,
    ZLIB_HEADER_VALUE,
    IDENTITY_HEADER_VALUE,
    CHUNKED_HEADER_VALUE,
    WILDCARD_HEADER_VALUE,
    ENCODING_UNKNOWN_STR,
};


const char *http_content_type_arr[HTTP_NUM_SUPPORTED_CONTENT_TYPE + 1] = {
    MULTIPART_FORMDATA_VALUE,
    TEXT_HTML_VALUE,
    TEXT_PLAIN_VALUE,
};

void initHTTPStream(HTTPStream *stream, int connfd, Allocator* allocator)
{
    stream->connfd = connfd;
    stream->tokenIndex = 0;
    stream->allocator = allocator;
    initGrowingBufferAlloc(&stream->inBuffer, HTTP_STREAM_INIT_BUFFER , allocator );
    initGrowingBufferAlloc(&stream->outBuffer, HTTP_STREAM_INIT_BUFFER, allocator);
    stream->consumedoffset = 0;
    stream->sendoffset = 0;
    stream->readHead = 0;

    stream->currentChunk = NULL;
    stream->currentChunkSize = 0;
    stream->chunkState = CHUNK_SIZE;
    // init mutex
}
enum http_instream_status consumeUntilLineFeed(HTTPStream *stream)
{

    bool carriageReturn = false;
    while (stream->readHead < stream->inBuffer.size)
    {
        char currentChar = stream->inBuffer.ptr[stream->readHead];
        stream->readHead++;

        stream->tokenIndex = (currentChar == HTTP_LINE_END_TOK[stream->tokenIndex]) ? stream->tokenIndex + 1 : 0;
        if (stream->tokenIndex >= HTTP_LINE_END_TOK_SIZE)
        {
            // set to be null terminated, so that sscanf and strlen works
            stream->inBuffer.ptr[stream->readHead - HTTP_LINE_END_TOK_SIZE] = 0;
            stream->tokenIndex = 0;
            return LF_REACHED;
        }

        if (carriageReturn)
        {
            stream->inBuffer.ptr[stream->readHead - HTTP_LINE_END_TOK_SIZE] = ' ';
        }
        // replace lone CR with space according to RFC 9112

        carriageReturn = !carriageReturn && currentChar == '\r'; // detect lone carriage return
    }
    return EOF_REACHED;
}
enum http_instream_status readLine(HTTPStream *stream, int *lineLength, char **output)
{
    do
    {
        if (stream->readHead < stream->inBuffer.size)
        {
            continue;
        }
        enum http_instream_status recvStat = receiveData(stream);
        if (recvStat != RECV_SUCCESS)
        {
            return recvStat;
        }
    } while (consumeUntilLineFeed(stream) != LF_REACHED);

    *lineLength = stream->readHead - stream->consumedoffset - HTTP_LINE_END_TOK_SIZE;
    *output = stream->inBuffer.ptr + stream->consumedoffset;
    stream->consumedoffset = stream->readHead;
    return *lineLength > 0 ? LF_REACHED : EMPTY_LINE;
}

void consumeUntilEOF(HTTPStream *stream, char *dest, int *nWritten)
{
    *nWritten = stream->inBuffer.size - stream->consumedoffset;
    assert(nWritten >= 0);
    memcpy(dest, stream->inBuffer.ptr + stream->consumedoffset, *nWritten);
    stream->consumedoffset = stream->inBuffer.size;
}

enum http_instream_status consumeBody(HTTPStream *stream, char **out, int contentLength)
{

    enum http_instream_status status;
    while (stream->inBuffer.size - stream->consumedoffset < contentLength)
    {
        // if the error code is simply the handling of a signal, then just
        enum http_instream_status status = receiveData(stream);
        if (status != RECV_SUCCESS)
        {
            return status;
        }
        // continue
    }
    *out = stream->inBuffer.ptr + stream->consumedoffset;
    stream->consumedoffset += contentLength;
    stream->readHead = stream->consumedoffset;
    return RECV_SUCCESS;
}

enum http_instream_status receiveData(HTTPStream *stream)
{

    int nWritten = 0;
    size_t max_recv = stream->inBuffer.capacity - stream->inBuffer.size;
    int oldReadOffset = stream->inBuffer.size;
    while ((nWritten = (int)recv(stream->connfd, stream->inBuffer.ptr + oldReadOffset, max_recv, 0)) <= 0)
    {

        if (errno == EWOULDBLOCK || errno == EAGAIN)
        {
            return WAITING_FOR_DATA;
            // cant do in swithc due to duplicate values on my system but potentiall different on others
        }
        if (nWritten == 0)
        {
            printf("Orderly shutdown:%d", stream->connfd);
            fflush(stdout);
            return RECV_ERROR;
        }
        switch (errno)
        {
        case EINTR:
            continue;
        default:
            // some other except aside fron intterupt from signal handling
            perror("recv error");
            return RECV_ERROR;
        }
    }

    appendGrowingBuffer(&stream->inBuffer, NULL, nWritten);

    return RECV_SUCCESS;
}

void configureHTTPDict(CC_HashTableConf *conf, Allocator *alloc)
{
    cc_hashtable_conf_init(conf);
    conf->key_length = KEY_LENGTH_VARIABLE;
    conf->hash = STRING_HASH;
    conf->key_compare = CC_CMP_STRING;
    conf->mem_alloc = alloc->custom_alloc;
    conf->mem_calloc = alloc->custom_calloc;
    conf->mem_free = alloc->custom_free;
}

int initHTTPRequest(HTTPRequest *request, HTTPStream *stream, Allocator *allocator)
{
    request->method = GET;
    request->uri = NULL;
    request->version = NULL;
    request->contentLength = 0;
    request->allocator = allocator;
    initGrowingBufferAlloc(&request->bodyBuffer, 1024, allocator);
    request->transferEncoding = IDENTITY_ENCODING;
    request->contentEncoding = IDENTITY_ENCODING;
    request->inputStream = stream;
    initPath(&request->uriPath, allocator);

    CC_HashTableConf htConf;
    configureHTTPDict(&htConf, allocator);

    enum cc_stat result = cc_hashtable_new_conf(&htConf, &request->headers);
    if (result != CC_OK)
    {
        return -1;
    }
    enum cc_stat resultParams = cc_hashtable_new_conf(&htConf, &request->urlParams);
    if (resultParams != CC_OK)
    {
        return -1;
    }
    enum cc_stat resultCookies = cc_hashtable_new_conf(&htConf, &request->cookies);
    if (resultParams != CC_OK)
    {
        return -1;
    }

    return 0;
}

void freeHTTPRequest(HTTPRequest *request)
{
    freeGrowingBuffer(&request->bodyBuffer);
    cc_hashtable_destroy_cb(request->cookies, request->allocator->custom_free);
    cc_hashtable_destroy_cb(request->urlParams, request->allocator->custom_free);
    cc_hashtable_destroy_cb(request->headers, request->allocator->custom_free);
    freePath(&request->uriPath);
    free(request);
}

int initHTTPResponse(HTTPResponse *response, HTTPRequest *request, Allocator *allocator)
{
    response->contentLength = 0;
    response->allocator = allocator;
    response->statusCode = HTTP_OK;
    response->body = NULL;
    response->headers = NULL;
    response->request = request;
    response->contentEncoding = IDENTITY_ENCODING;
    response->transferEncoding = IDENTITY_ENCODING;
    response->contentType = NULL;
    response->containsBody = true;
    response->version = "1.1";
    response->stream = request->inputStream;
    response->sentIndex = 0;

    CC_HashTableConf htConf;
    configureHTTPDict(&htConf, allocator);

    enum cc_stat result = cc_hashtable_new_conf(&htConf, &response->headers);
    if (result != CC_OK)
    {
        return -1;
    }
    enum cc_stat resultCookies = cc_hashtable_new_conf(&htConf, &response->cookies);
    if (resultCookies != CC_OK)
    {
        return -1;
    }

    return 0;
}

void setResponseBody(HTTPResponse *response, char *buffer, size_t contentLength)
{
    response->contentLength = contentLength;


    response->body = response->allocator->custom_alloc(response->contentLength);
    memcpy(response->body, buffer, contentLength);

    // char contentLengthS[32];
    // sprintf(contentLengthS, "%d", contentLength);
    // setHeader(response, CONTENT_LENGTH_HEADER_NAME, contentLengthS);
}


void freeHTTPResponse(HTTPResponse *response)
{
    if (response->body)
    {
        custom_free(response->body);
    }
    cc_hashtable_destroy(response->cookies);
    cc_hashtable_destroy(response->headers);
}
void setRequest(HTTPResponse *resp, HTTPRequest *resq)
{
    resp->request = resq;
}

void init_code_to_phrase()
{
    cc_hashtable_new(&code_to_phrase);
    cc_hashtable_add(code_to_phrase, (int *)&HTTP_OK, (char *)HTTP_OK_PHRASE);
    cc_hashtable_add(code_to_phrase, (int *)&HTTP_NO_CONTENT, (char *)HTTP_NO_CONTENT_PHRASE);
    cc_hashtable_add(code_to_phrase, (int *)&HTTP_PARTIAL_CONTENT, (char *)HTTP_PARTIAL_CONTENT_PHRASE);
    cc_hashtable_add(code_to_phrase, (int *)&HTTP_OK, (char *)HTTP_OK_PHRASE);
    cc_hashtable_add(code_to_phrase, (int *)&HTTP_NO_CONTENT, (char *)HTTP_NO_CONTENT_PHRASE);
    cc_hashtable_add(code_to_phrase, (int *)&HTTP_MOVED, (char *)HTTP_MOVED_PHRASE);
    cc_hashtable_add(code_to_phrase, (int *)&HTTP_NOT_MODIFIED, (char *)HTTP_NOT_MODIFIED_PHRASE);
    cc_hashtable_add(code_to_phrase, (int *)&HTTP_BAD_REQUEST, (char *)HTTP_BAD_REQUEST_PHRASE);
    cc_hashtable_add(code_to_phrase, (int *)&HTTP_UNAUTHORIZED, (char *)HTTP_UNAUTHORIZED_PHRASE);
    cc_hashtable_add(code_to_phrase, (int *)&HTTP_FORBIDDEN, (char *)HTTP_FORBIDDEN_PHRASE);
    cc_hashtable_add(code_to_phrase, (int *)&HTTP_NOT_FOUND, (char *)HTTP_NOT_FOUND_PHRASE);
    cc_hashtable_add(code_to_phrase, (int *)&HTTP_METHOD_UNSUPPORTED, (char *)HTTP_METHOD_UNSUPPORTED_PHRASE);
    cc_hashtable_add(code_to_phrase, (int *)&HTTP_NOT_ACCEPTED, (char *)HTTP_NOT_ACCEPTED_PHRASE);
    cc_hashtable_add(code_to_phrase, (int *)&HTTP_CONTENT_LENGTH_REQUIRED, (char *)HTTP_CONTENT_LENGTH_REQUIRED_PHRASE);
    cc_hashtable_add(code_to_phrase, (int *)&HTTP_UNSUPPORTED_MEDIA_TYPE, (char *)HTTP_UNSUPPORTED_MEDIA_TYPE_PHRASE);
    cc_hashtable_add(code_to_phrase, (int *)&HTTP_RANGE_NOT_SATISFIABLE, (char *)HTTP_RANGE_NOT_SATISFIABLE_PHRASE);
    cc_hashtable_add(code_to_phrase, (int *)&HTTP_SERVER_ERROR, (char *)HTTP_SERVER_ERROR_PHRASE);
}

char *getValueDict(CC_HashTable *dict, char *key)
{
    //
    char *value;
    CC_Deque *list;
    enum cc_stat stat = cc_hashtable_get(dict, key, (void **)&list);
    if (stat == CC_ERR_KEY_NOT_FOUND)
    {
        return NULL;
    }
    char *out;
    cc_deque_get_first(list, (void **)&out);
    return out;
}

CC_Deque *getValuesDict(CC_HashTable *dict, char *key)
{
    CC_Deque *deque = NULL;
    enum cc_stat stat = cc_hashtable_get(dict, key, (void **)&deque);
    if (stat == CC_ERR_KEY_NOT_FOUND)
    {
        return NULL;
    }
    return deque;
}

void initKVValues(CC_Deque **values, Allocator *allocator)
{
    CC_DequeConf conf;
    cc_deque_conf_init(&conf);
    conf.mem_alloc = allocator->custom_alloc;
    conf.mem_calloc = allocator->custom_calloc;
    conf.mem_free = allocator->custom_free;
    cc_deque_new_conf(&conf, values);
}

void putKVDict(CC_HashTable *dict, char *key, char *value, Allocator *allocator)
{

    CC_Deque *valueQueue = getValuesDict(dict, key);
    if (valueQueue != NULL)
    {
        cc_deque_destroy(valueQueue);
    }
    initKVValues(&valueQueue, allocator);
    key = allocator->custom_strdup(key);
    cc_hashtable_add(dict, key, valueQueue);
    cc_deque_add_last(valueQueue, allocator->custom_strdup(value));
}

void addKVDict(CC_HashTable *dict, char *key, char *value, Allocator *allocator)
{
    CC_Deque *valueQueue = getValuesDict(dict, key);
    if (valueQueue == NULL)
    {
        initKVValues(&valueQueue, allocator);
        key = allocator->custom_strdup(key);
        cc_hashtable_add(dict, key, valueQueue);
    }
    cc_deque_add_last(valueQueue, allocator->custom_strdup(value));
}


int makeSuccessEmpty(HTTPResponse *response)
{
    response->contentEncoding = IDENTITY_ENCODING;
    response->transferEncoding = IDENTITY_ENCODING;
    response->statusCode = HTTP_OK;
    response->contentLength = 0;
    response->body = NULL;
    response->contentType = "text/plain";
    return 0;
}

void freeHTTPStream(HTTPStream *stream)
{
    freeGrowingBuffer(&stream->inBuffer);
    freeGrowingBuffer(&stream->outBuffer);
}
