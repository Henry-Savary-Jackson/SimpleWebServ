#include "cc_array.h"
#include "cc_common.h"
#include "cc_deque.h"
#include "cc_hashtable.h"
#include "chunked.h"
#include "http.h"
#include "memory/cc_dynamic_pool.h"
#include "server.h"
#include "utils.h"
#include <asm-generic/errno-base.h>
#include <assert.h>
#include <complex.h>
#include <curl/curl.h>
#include <errno.h>
#include <linux/limits.h>
#include <parser.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define BUFFER_INCREMENTS 4096
#define INIT_BUFFER_SIZE 16
#define METHOD_MAX_SIZE 16

int handleQueryParam(char *inStr, void *args)
{
    int lineLength = (int)strlen(inStr);
    HTTPRequest *request = args;
    char key[lineLength];
    char value[lineLength];
    int count = sscanf(inStr, "%[^=]=%s", key, value);
    if (count != 2)
    {
        perror("invalid query params");
        return -1;
    }
    char *key_decoded = url_decode(key, strlen(key));
    if (!key_decoded)
    {
        perror("invalid url decoding key");
        return -2;
    }
    char *value_decoded = url_decode(value, strlen(value));
    if (!value_decoded)
    {
        perror("invalid url decoding value");
        return -3;
    }
    // add the dictionary
    setQueryParam(request, key_decoded, value_decoded);
    curl_free(key_decoded);
    curl_free(value_decoded);
    return 0;
}

int parseQueryParameters(char *queryParams, HTTPRequest *request)
{
    tokenize(queryParams, '&', handleQueryParam, (void *)request);
    return 0;
}

enum http_instream_status scanFirstLine(HTTPRequest *request)
{
    char *firstLine = NULL;
    int lineLength = 0;
    enum http_instream_status status = readLine(request->inputStream, &lineLength, &firstLine);
    if (status != LF_REACHED)
    {
        return status;
    }

    assert(firstLine);

    char uri[PATH_MAX];
    char queryParams[lineLength];
    char location[lineLength];
    char method[METHOD_MAX_SIZE];
    char version[METHOD_MAX_SIZE];


    uint count = sscanf(firstLine, "%15s %s HTTP/%15s", method, location, version);

    if (count != 3)
    {
        return RECV_ERROR;
    }
    count = sscanf(location, "%[^?]?%s", uri, queryParams);
    if (count >= 2)
    {
        // query paramters detected
        int result = parseQueryParameters(queryParams, request);
        if (result)
        {
            return RECV_ERROR;
        }
    }
    request->method = HTTP_METHOD(method);

    char * decoded_uri = url_decode(uri, strlen(uri));
    request->uri = request->allocator->custom_strdup(decoded_uri);
    curl_free(decoded_uri);

    request->version = request->allocator->custom_strdup(version);

    stringToPath(&request->uriPath, request->uri, request->allocator);
    return RECV_SUCCESS;
}

enum http_instream_status scanHeaders(HTTPRequest *request)
{
    int lineLength = 0;
    char *line = NULL;
    enum http_instream_status streamStatus;
    while ((streamStatus = readLine(request->inputStream, &lineLength, &line)) != EMPTY_LINE)
    {
        if (streamStatus != LF_REACHED)
        {
            // an error occurred
            return streamStatus;
        }
        assert(lineLength > 0);
        // parse current line to a header key value pair
        // allocate a new key val pair
        char key[lineLength];
        char value[lineLength];

        sscanf(line, "%[^:]: ", key);
        strcpy(value, line + strlen(key) + strlen(": "));

        addHeader(request, key, value);
    }
    return RECV_SUCCESS;
}

enum http_instream_status scanBody(HTTPRequest *request)
{
    // read body of message using content length

    enum http_instream_status retTransferCoding = handleTransferCodingRequest(request);
    if (retTransferCoding != RECV_SUCCESS)
    {
        return retTransferCoding;
    }
    // TODO  handle
    int retEncoding = handleEncodingRequest(request);
    if (retEncoding)
    {
        return RECV_ERROR;
    }
    return RECV_SUCCESS;
}

int decompressBody(HTTPRequest *request, enum http_encoding encoding)
{
    if (request->contentLength <= 0)
    {
        return 0;
    }
    int ret = 0;
    char *newPtr = NULL;
    switch (encoding)
    {
    case GZIP:
        ret = decode_gzip(request->bodyBuffer.ptr, request->contentLength, &newPtr, &request->contentLength);
        if (ret)
        {
            return ret;
        }
        break;
    case DEFLATE:
        ret = decode_zlib(request->bodyBuffer.ptr, request->contentLength, &newPtr, &request->contentLength);
        if (ret)
        {
            return ret;
        }
        break;
    default:
        newPtr = request->bodyBuffer.ptr;
        break;
    }

    resetGrowingBuffer(&request->bodyBuffer);
    appendGrowingBuffer(&request->bodyBuffer, newPtr, request->contentLength);
    return ret;
}


int prepareHTTPResponseStatusLine(HTTPResponse *response, GrowingBuffer *buffer)
{
    char firstline[1 << 8];
    int totalSize = 0;

    char *phrase;
    enum cc_stat stat_phrase = cc_hashtable_get(code_to_phrase, &response->statusCode, (void **)&phrase);
    assert(stat_phrase == CC_OK);

    sprintf(firstline, "HTTP/%s %d %s\r\n", response->version, response->statusCode, phrase);

    int firstLineLength = (int)strlen(firstline);
    appendGrowingBuffer(buffer, firstline, firstLineLength);
    return 0;
}
int chooseResponseContentEncoding(HTTPRequest *request, HTTPResponse *response)
{
    CC_Deque *acceptEncodings = getHeaderValues(request, ACCEPT_ENCODING_HEADER_NAME);
    if (acceptEncodings != NULL)
    {
        CC_PQueue *encodingPqueue = decodeAcceptEncodings(acceptEncodings);
        if (!encodingPqueue)
        {
            return -1;
        }
        int result = decideContentEncoding(encodingPqueue, &response->contentEncoding);
        if (response->contentEncoding == UNKNOWN_ENCODING)
        {
            response->statusCode = HTTP_NOT_ACCEPTED;
            response->contentType = "text/html";
            response->contentEncoding = IDENTITY_ENCODING;
            return -1;
        }
    }
    else
    {
        response->contentEncoding = IDENTITY_ENCODING;
    }
    return 0;
}
int chooseRequestTransferCoding(HTTPRequest *request)
{
    char *transferCodingStr = getHeader(request, TRANSFER_CODING_HEADER_NAME);
    if (!transferCodingStr)
    {
        return 0;
    }
    request->transferEncoding = HTTP_ENCODING(transferCodingStr);
    if (request->transferEncoding == UNKNOWN_ENCODING)
    {
        return -1;
    }
    return 0;
}


int prepareHTTPRequestMetadata(HTTPRequest *request)
{
    char *contentLengthS = getHeader(request, CONTENT_LENGTH_HEADER_NAME);
    char *contentEncodingS = getHeader(request, CONTENT_ENCODING_HEADER_NAME);

    if (!contentEncodingS)
    {
        request->contentEncoding = IDENTITY_ENCODING;
    }
    else
    {
        request->contentEncoding = HTTP_ENCODING(contentEncodingS);
        if (request->contentEncoding == UNKNOWN_ENCODING)
        {
            return -1;
        }
    }

    int ret = 0;
    if (contentLengthS)
    {
        const int base = 10;
        request->contentLength = (int)strtol(contentLengthS, NULL, base);
    }
    else
    {
        request->contentLength = 0;
    }
    char *cookieStr = getHeader(request, COOKIE_CLIENT_HEADER_NAME);
    if (cookieStr && (ret = parseCookies(cookieStr, request)))
    {
        return -2;
    }

    char *contentType = getHeader(request, CONTENT_TYPE_HEADER_NAME);
    if (contentType && (ret = decodeRequestContentMimeType(contentType, &request->contentType)))
    {
        return -3;
    }

    if ((ret = chooseRequestTransferCoding(request)))
    {
        return -4;
    }


    return 0;
}


enum http_instream_status handleTransferCodingRequest(HTTPRequest *request)
{
    // handle transfer codings, such as chunked, gzip or compress etc... what ever is supported

    char *newBodyPtr = NULL;

    enum http_instream_status ret = RECV_SUCCESS;
    switch (request->transferEncoding)
    {
    case CHUNKED:
        return readBodyChunked(request);
    case IDENTITY_ENCODING:
        ret = consumeBody(request->inputStream, &newBodyPtr, request->contentLength);
        if (ret == RECV_SUCCESS)
        {
            appendGrowingBuffer(&request->bodyBuffer, newBodyPtr, request->contentLength);
        }
        return ret;
    case GZIP:
    case DEFLATE:
        ret = consumeBody(request->inputStream, &newBodyPtr, request->contentLength);
        if (ret != RECV_SUCCESS)
        {
            return ret;
        }
        appendGrowingBuffer(&request->bodyBuffer, newBodyPtr, request->contentLength);
        int retdecomp = decompressBody(request, request->transferEncoding);
        if (retdecomp)
        {
            ret = DECOMPRESS_ERROR;
        }
        return ret;
    default:
        // unknown
        return RECV_ERROR;
    }
}


// it is assumed that the body has been hanlded by the transfer encoding already
int handleEncodingRequest(HTTPRequest *request)
{

    // handle content encoding of entire body
    if (request->contentLength <= 0)
    {
        return 0;
    }
    switch (request->contentEncoding)
    {
    case IDENTITY_ENCODING:
        return 0;
    case GZIP:
    case DEFLATE:
        return decompressBody(request, request->contentEncoding);
    default:
        // unknown
        return -1;
    }


    return 0;
}


int chooseResponseTransferCoding(HTTPRequest *request, HTTPResponse *response)
{
    CC_Deque *acceptTE = getHeaderValues(request, TRANSFER_ENCODING_CLIENT_HEADER_NAME);
    if (acceptTE != NULL)
    {
        CC_PQueue *encodingPqueue = decodeAcceptEncodings(acceptTE);
        if (!encodingPqueue)
        {
            return -1;
        }
        if (decideTransferEncoding(encodingPqueue, &response->transferEncoding))
        {
            response->statusCode = HTTP_NOT_ACCEPTED;
            response->contentType = "text/html";
            response->contentEncoding = IDENTITY_ENCODING;
            response->transferEncoding = IDENTITY_ENCODING;
            return -1;
        }
    }
    return 0;
}


int prepareHTTPResponse(HTTPResponse *response)
{
    int ret = prepareHTTPResponseStatusLine(response, &response->stream->outBuffer);
    if (ret)
    {
        return ret;
    }

    ret  =  chooseResponseContentEncoding(response->request, response);
    if (ret)
    {
        response->statusCode = HTTP_BAD_REQUEST;
        return ret;
    }
    ret = chooseResponseTransferCoding(response->request, response);
    if (ret)
    {
        response->statusCode = HTTP_BAD_REQUEST;
        return ret;
    }

    ret = prepareResponseBody(response);
    if (ret)
    {
        return ret;
    }

    char contentLengthS[METHOD_MAX_SIZE];
    sprintf(contentLengthS, "%zu", response->contentLength);
    if (response->transferEncoding != CHUNKED)
    {
        setHeader(response, CONTENT_LENGTH_HEADER_NAME, contentLengthS);
    }
    if (response->containsBody && response->contentLength > 0 && response->contentEncoding != IDENTITY_ENCODING)
    {
        setHeader(response, CONTENT_ENCODING_HEADER_NAME, HTTP_ENCODING_STRING(response->contentEncoding));
    }
    if (response->transferEncoding != IDENTITY_ENCODING)
    {
        setHeader(response, TRANSFER_CODING_HEADER_NAME, HTTP_ENCODING_STRING(response->transferEncoding));
    }
    if (response->contentType)
    {
        setHeader(response, CONTENT_TYPE_HEADER_NAME, response->contentType);
    }
    if (cc_hashtable_size(response->cookies) > 0)
    {
        return encodeCookies(response);
    }

    return 0;
}

int compressResponseBody(HTTPResponse *response, enum http_encoding encoding)
{
    if (!response->body || response->contentLength <= 0)
    {
        return 0;
    }
    char *newBodyPtr = NULL;
    int ret = 0;
    int newSize = 0;
    switch (encoding)
    {
    case GZIP:
        ret = encode_gzip(response->body, (int)response->contentLength, &newBodyPtr, &newSize);
        break;
    case DEFLATE:
        ret = encode_zlib(response->body, (int)response->contentLength, &newBodyPtr, &newSize);
        break;
    default:
        return 0;
    }
    if (!ret)
    {
        response->body = newBodyPtr;
        response->contentLength = newSize;
    }
    return ret;
}

int prepareResponseBody(HTTPResponse *response)
{
    return compressResponseBody(response, response->contentEncoding);
}

enum http_outstream_status sendResponse(HTTPResponse *response)
{
    int connfd = response->stream->connfd;

    enum http_outstream_status ret = SEND_SUCCESS;
    ret = prepareHTTPResponse(response);

    if (ret)
    {
        return RESPONSE_ENCODING_ERROR;
    }

    ret = encodeHeadersResponse(response, &response->stream->outBuffer);
    if (ret)
    {
        return RESPONSE_ENCODING_ERROR;
    }
    if (response->transferEncoding == CHUNKED && response->contentLength > 0)
    {
        return sendBodyChunks(response, CHUNKED_CHUNK_SIZE);
    }
    ret = encodeResponseBody(response, &response->stream->outBuffer);
    if (ret)
    {
        return RESPONSE_ENCODING_ERROR;
    }

    size_t nSent = 0;
    enum http_outstream_status status = sendDataTCP(connfd,
                                                    response->stream->outBuffer.ptr + response->stream->sendoffset,
                                                    response->stream->outBuffer.size - response->stream->sendoffset,
                                                    &nSent);
    response->stream->sendoffset += nSent;
    return status;
}

int encodeResponseBody(HTTPResponse *response, GrowingBuffer *buffer)
{
    if (response->containsBody && response->body && response->contentLength > 0)
    {
        appendGrowingBuffer(buffer, response->body, response->contentLength);
    }
    return 0;
}

int encodeHeaders(CC_HashTable *headers, GrowingBuffer *buffer)
{
    int numHeaders = (int)cc_hashtable_size(headers);
    struct cc_hashtable_iter iter;
    cc_hashtable_iter_init(&iter, headers);

    enum cc_stat stat;
    TableEntry *currentEntry;
    while ((stat = cc_hashtable_iter_next(&iter, &currentEntry)) != CC_ITER_END)
    {

        CC_Deque *list = currentEntry->value;
        char *value;

        CC_DequeIter dequeIter;
        cc_deque_iter_init(&dequeIter, list);
        enum cc_stat iterStat;
        while ((iterStat = cc_deque_iter_next(&dequeIter, (void **)&value)) == CC_OK)
        {
            int maxLineLength = (int)(strlen(": \r\n") + strlen(currentEntry->key) + strlen(value)) + 1;
            char currentLine[maxLineLength]; //
            int lineLength = snprintf(currentLine, maxLineLength, "%s: %s\r\n", (char *)currentEntry->key, value);
            appendGrowingBuffer(buffer, currentLine, lineLength);
        }
    }
    appendGrowingBuffer(buffer, (char *)HTTP_LINE_END_TOK, HTTP_LINE_END_TOK_SIZE);

    return 0;
}
