#define _XOPEN_SOURCE /* See feature_test_macros(7) */
#include "cc_array.h"
#include "cc_common.h"
#include "cc_deque.h"
#include "cc_pqueue.h"
#include "cc_queue.h"
#include "http.h"
#include "memory/cc_dynamic_pool.h"
#include "parser.h"
#include "utils.h"
#include <asm-generic/errno-base.h>
#include <assert.h>
#include <auth.h>
#include <errno.h>
#include <libgen.h>
#include <linux/limits.h>
#include <server.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#include <zconf.h>
#include <zlib.h>


#define FS_CHUNK_SIZE 2 << 12 // 4 kb

void sanitizeURI(char *uri, char *output)
{
    int bufLen = strlen(uri);
    int headOut = 0;
    int headIn = 0;
    bool dotFound = false;
    while (headIn < bufLen)
    {
        char c = uri[headIn];
        headIn++;
        bool isDot = c == '.';
        if (dotFound && isDot)
        {
            dotFound = false;
            headOut--;
            continue;
        }
        dotFound = ((isDot && !dotFound) != 0);
        output[headOut] = c;
        headOut++;
    }
    output[headOut] = 0; // nul terminate
}

int handleDirectory(Path *fullPath, HTTPRequest *request, HTTPResponse *response, FileSystemHandler *handler)
{
    addToPath(fullPath, "index.html");
    return 0;
}

int handleNotFound(Path *fullPath, HTTPRequest *request, HTTPResponse *response, FileSystemHandler *handler)
{
    response->statusCode = HTTP_NOT_FOUND;
    const char *respStr = "Not Found!";
    response->body = custom_strdup((char *)respStr);
    response->contentLength = (int)strlen(respStr);
    return -1;
}

int chooseContentType(char *path, HTTPRequest *request, HTTPResponse *response)
{
    // check if mimetype desire matches
    // check if
    CC_Deque *acceptMimetypes = getHeaderValues(request, ACCEPT_MIMETYPE_HEADER_NAME);
    if (acceptMimetypes != NULL)
    {
        // there are specified content headers

        char *mimetype = getMimeTypeForFile(path);
        CC_PQueue *accept_mimetypes = decodeAcceptTypes(acceptMimetypes);
        assert(accept_mimetypes);
        char *chosenMimetype = NULL;

        int result = decideContentType(accept_mimetypes, mimetype, &chosenMimetype);
        if (result != 0)
        {
            // error
            response->statusCode = HTTP_NOT_ACCEPTED;
            response->contentType = "text/html";
            response->contentEncoding = IDENTITY_ENCODING;
            response->transferEncoding = IDENTITY_ENCODING;
            return -1;
        }
        decodeRequestContentMimeType(chosenMimetype, &response->mediaType);
        setContentType(response, chosenMimetype);
    }
    else
    {
        response->contentType = "text/html";
    }
    return 0;
}


int readChunksIntoFileDecompress(z_streamp strm, FILE *file, HTTPRequest *request, FileSystemHandler *handler)
{
    char *chunk = NULL;
    int chunkSize = 0;
    char outputChunk[FS_CHUNK_SIZE];
    enum http_stream_status status_strm;
    while ((status_strm = readNextChunk(request->inputStream, &chunk, &chunkSize)) != TRAILER_CHUNK_REACEHED)
    {
        if (status_strm != RECV_SUCCESS)
        {
            // error
            return -1;
        }
        strm->avail_in = chunkSize;
        strm->next_in = (Bytef *)chunk;
        while (strm->avail_in > 0)
        {
            int n_inflated = inflateChunk(strm, sizeof(outputChunk), outputChunk);
            if (n_inflated < 0)
            {
                return n_inflated;
            }
            int ret = writeToFile(file, outputChunk, n_inflated);
            if (ret)
            {
                return -1;
            }
        }
    }
    readTrailerSection(request->inputStream, NULL);
    return 1;
}


int readChunksIntoFile(FILE *file, HTTPRequest *request, FileSystemHandler *handler)
{
    char *chunk = NULL;
    int chunkSize = 0;
    enum http_stream_status status_strm;
    while ((status_strm = readNextChunk(request->inputStream, &chunk, &chunkSize)) != TRAILER_CHUNK_REACEHED)
    {
        if (status_strm != RECV_SUCCESS)
        {
            // error/
            return -1;
        }
        int ret = writeToFile(file, chunk, chunkSize);
        if (ret)
        {
            return -1;
        }
    }
    readTrailerSection(request->inputStream, NULL);
    return 1;
}
int handleChunkedTransferCoding(FILE *file, HTTPRequest *request, FileSystemHandler *handler)
{
    z_stream strm;
    int ret = 0;
    switch (request->contentEncoding)
    {
    case GZIP:
        ret = decode_gzip_prepare(&strm);
        if (ret != Z_OK)
        {
            return -1;
        }
        break;
    case DEFLATE:
        ret = decode_zlib_prepare(&strm);
        if (ret != Z_OK)
        {
            return -1;
        }
        break;
    default:
        return readChunksIntoFile(file, request, handler);
        // just normal
    }
    return readChunksIntoFileDecompress(&strm, file, request, handler);
}

int handleTransferCodingRequest(FILE *file, HTTPRequest *request, HTTPResponse *response, FileSystemHandler *handler)
{
    switch (request->transferEncoding)
    {
    case CHUNKED:
        return handleChunkedTransferCoding(file, request, handler);
    default:
        return decompressBody(request, request->transferEncoding);
    }
}


enum http_handler_result findFileFilter(HTTPRequest *request, HTTPResponse *response, void *currentFilter)
{
    if (!current_route)
    {
        return HTTP_ERROR;
    }
    bool tryAgain = false;

    char pathStr[PATH_MAX];
    Path *path = &request->uriPath;

    pathToStr(path, pathStr);
    current_file.path = custom_strdup(pathStr);

    current_file.exists = (bool)(access(pathStr, F_OK) == 0);

    RequestFilter *filter = currentFilter;
    char *mode = filter->args;
    current_file.mode = mode;
    if (mode == NULL)
    { // if the mode given is NULL, interpret as chain not requiring a file handle
        goto stat_file;
    }
    do
    {
        current_file.stream = fopen(pathStr, mode);
        if (current_file.stream == NULL)
        {
            current_file.f_errno = errno;
            switch (errno)
            {
            case EPERM:
                makeNotFound(response, "Server has insufficient permission to get a file handle!");
                return HTTP_ERROR;
            case EINTR:
                tryAgain = true;
                continue;
            default:
                break;
            }
        }
        tryAgain = false;
    } while (tryAgain);


stat_file:

    if (current_file.exists)
    {
        if (stat(pathStr, &current_file.stat_metadata))
        {
            makeServerError(response, "Unable to stat file!");
            return HTTP_ERROR;
        }
    }

    return doNextFilter(currentFilter, request, response);
}


enum http_handler_result indexHtmlFilter(HTTPRequest *request, HTTPResponse *response, void *currentFilter)
{

    if (current_file.exists && current_file.f_errno == EISDIR && !getQueryParam(request, "list"))
    {
        RequestFilter *filter = currentFilter;

        // append index.html
        addToPath(&request->uriPath, "index.html");
        filter->args = current_file.mode; // TODO : genuinely wtf is this
        return findFileFilter(request,
                              response,
                              filter); // replace filter with findFIleFilter, but contune along fitler chain
    }
    return doNextFilter(currentFilter, request, response);
}
enum http_handler_result httpCacheFilter(HTTPRequest *request, HTTPResponse *response, void *currentFilter)
{
    if (current_file.exists)
    {
        // give the response header of last modified
        long file_mod_timestamp = current_file.stat_metadata.st_mtime; // in seconds
        char timestr[PATH_MAX];
        struct tm *file_tm = gmtime(&file_mod_timestamp);
        strftime(timestr, PATH_MAX, "%a, %d %b %Y %H:%M:%S GMT", file_tm);
        setHeader(response, HTTP_LAST_MODIFIED_SINCE, timestr);

        char *if_mod_time_str = getHeader(request, HTTP_IF_MODIFIED_SINCE);

        if (if_mod_time_str)
        {
            // convert header into a unix timestamp
            struct tm request_time_info;
            char *ret = strptime(if_mod_time_str, "%a, %d %b %Y %H:%M:%S GMT", &request_time_info);
            if (!ret){
                makeBadRequest(response, "Unable to read Modified since header");
                return HTTP_ERROR;
            }
            time_t request_timestamp = timegm(&request_time_info); // seconds
            if (request_timestamp >= file_mod_timestamp)
            {
                // not modified, so cache
                response->statusCode = HTTP_NOT_MODIFIED;
                response->body = NULL;
                return SUCCESSFUL;
            }
        }
    }
    return doNextFilter(currentFilter, request, response);
}

enum http_handler_result handleDELETEFile(HTTPRequest *request, HTTPResponse *response, void *filter)
{
    if (!current_file.exists)
    {
        makeNotFound(response, "File not found!");
        return HTTP_ERROR;
    }

    bool isDir = (bool)S_ISDIR(current_file.stat_metadata.st_mode);

    int ret = isDir ? rmdir(current_file.path) : unlink(current_file.path);
    if (ret)
    {
        makeServerError(response, "Unable to delete file!");
        return HTTP_ERROR;
    }

    response->statusCode = HTTP_OK;
    response->contentEncoding = IDENTITY_ENCODING;
    response->transferEncoding = IDENTITY_ENCODING;
    response->body = NULL;
end:
    return SUCCESSFUL;
}


int handleRequestContentEncoding(HTTPRequest *request, HTTPResponse *response, FileSystemHandler *handler)
{
    char *newBodyPtr = NULL;
    int newSize = 0;
    int ret = 0;
    switch (request->contentEncoding)
    {
    case GZIP:
        ret = decode_gzip(request->body, request->contentLength, &newBodyPtr, &newSize);
        if (ret)
        {
            return ret;
        }
        break;
    case DEFLATE:
        ret = decode_zlib(request->body, request->contentLength, &newBodyPtr, &newSize);
        if (ret)
        {
            return ret;
        }
        break;
    default:
        return 0;
    }

    request->body = newBodyPtr;
    request->contentLength = newSize;

    return 0;
}
enum http_handler_result handlePUTFile(HTTPRequest *request, HTTPResponse *response, void *filter)
{
    if (!current_file.exists)
    {
        makeNotFound(response, "File not found!");
        return HTTP_ERROR;
    }
    char *newName = getQueryParam(request, "rename_to");

    bool isDir = S_ISDIR(current_file.stat_metadata.st_mode);
    char new_path[PATH_MAX + 1];
    strcpy(new_path, current_file.path);
    char *dir = dirname(new_path);

    strcat(new_path, PATH_SEP_STR);
    strcat(new_path, newName);


    int ret = rename(current_file.path, new_path);
    if (ret)
    {
        makeServerError(response, "Unable to rename file!");
        return HTTP_ERROR;
    }
    response->statusCode = HTTP_OK;
    response->contentEncoding = IDENTITY_ENCODING;
    response->transferEncoding = IDENTITY_ENCODING;
    int count = 0;
    char line[PATH_MAX];
    ret = createFileLine(new_path, line, &count);
    if (ret < 0)
    {
        makeServerError(response, "Failed to stat the file!");
        return HTTP_ERROR;
    }

    setResponseBody(response, line, count);
end:
    return SUCCESSFUL;
}

enum http_handler_result handlePOSTFile(HTTPRequest *request, HTTPResponse *response, void *filter)
{

    FileSystemHandler *handler = current_route->handlerObject;
    enum http_handler_result ret = SUCCESSFUL;

    if (current_file.stream == NULL)
    {
        return makeServerError(response, "Unable to get file handle!");
        return HTTP_ERROR;
    }

    ret = handleTransferCodingRequest(current_file.stream, request, response, handler);

    if (ret > 0)
    {
        ret = 0;
        // done if you wrote to the file chunked
        goto finish;
    }

    if (ret)
    {
        makeBadRequest(response, "Failed with Transfer-encoding!");
        goto finish;
    }

    if (request->contentLength == 0)
    {
        unlink(current_file.path);
        ret = mkdir(current_file.path, 0777);
        goto file_line;
    }

    ret = handleRequestContentEncoding(request, response, handler);

    if (ret)
    {
        makeBadRequest(response, "Failed with Content Encoding!");
        goto finish;
    }
    // if you didnt using chunked, then start writing the final body
    ret = writeToFile(current_file.stream, request->body, request->contentLength);

    if (ret)
    {

        makeServerError(response, "Failed to write to file!");
        goto finish;
    }

file_line:
    int count = 0;
    char line[PATH_MAX];
    ret = createFileLine(current_file.path, line, &count);
    if (ret < 0)
    {
        makeServerError(response, "Failed to stat the file!");
        goto finish;
    }

    setResponseBody(response, line, count);

finish:
    return ret;
}

int sendChunkCompressed(z_stream *strm, char *chunk, int size, int connfd, bool eof)
{
    int ret = 0;
    strm->avail_in = size;
    strm->next_in = (Bytef *)chunk;
    char outChunk[compressBound(size)];
    strm->next_out = (Bytef *)outChunk;
    strm->avail_out = sizeof(outChunk);


    while (strm->avail_in > 0)
    {
        unsigned long n_compressed = compressStream(strm, eof);

        if (n_compressed > sizeof(outChunk))
        {
            return -1;
        }
        strm->avail_out = sizeof(outChunk);

        int ret = sendChunk(connfd, outChunk, n_compressed);
        if (ret < 0)
        {
            return ret;
        }
    }
    return 0;
}


int readFileIntoBody(FILE *file, HTTPResponse *response, size_t size)
{
    char *data = custom_alloc(size);
    int numRead = readFromFile(file, data, size);
    if (numRead < 0)
    {
        return numRead;
    }
    response->body = data;
    response->contentLength = (int)size;
    return 0;
}

enum http_handler_result handleHEADFile(HTTPRequest *request, HTTPResponse *response, void *filter)
{

    FileSystemHandler *handler = current_route->handlerObject;

    if (!current_file.exists)
    {
        makeNotFound(response, "Not found!");
        return -1;
    }

    bool isDir = S_ISDIR(current_file.stat_metadata.st_mode);

    if (!isDir)
    {
        setHeader(response, ACCEPT_RANGE_HEADER_NAME, "bytes");
        char *mimeStr = getMimeTypeForFile(current_file.path);
        setHeader(response, CONTENT_TYPE_HEADER_NAME, mimeStr);
        response->contentLength = current_file.stat_metadata.st_size;
    }
    else
    {
        response->body = NULL;
        response->contentLength = 0;
    }

    return 0;
}

int handleGETRanged(FILE *openedFile,
                    struct stat *file_stat,
                    HTTPRequest *request,
                    HTTPResponse *response,
                    char *rangeStr)
{
    int ret = 0;
    CC_Array *listRanges;
    initCCArr(&listRanges);


    ret = decodeRanges(rangeStr, file_stat, listRanges);
    if (ret)
    {
        makeRangeUnSatisfiable(response, "Range not satisfiable", file_stat->st_size);
        return ret;
    }
    Range *rangeInitial = NULL;
    cc_array_get_at(listRanges, 0, (void **)&rangeInitial);
    const size_t MAX_REQ_SIZE = 1 << 22;
    if (rangeInitial->end - rangeInitial->start >= MAX_REQ_SIZE)
    {
        rangeInitial->end = rangeInitial->start + MAX_REQ_SIZE;
    }
    int seek_ret = fseek(openedFile, (long)rangeInitial->start, SEEK_SET);
    size_t offset = ftell(openedFile);
    assert(offset == rangeInitial->start);
    if (seek_ret)
    {
        return -2;
    }

    ret = readFileIntoBody(openedFile, response, rangeInitial->end - rangeInitial->start + 1);
    if (ret)
    {
        makeServerError(response, "Unable to read the file!");
        return ret;
    }
    response->statusCode = HTTP_PARTIAL_CONTENT;

    char contentRangeS[128];
    snprintf(contentRangeS,
             sizeof(contentRangeS),
             "bytes %ld-%ld/%ld",
             rangeInitial->start,
             rangeInitial->end,
             file_stat->st_size);
    setHeader(response, CONTENT_RANGE_HEADER_NAME, contentRangeS);

    return 0;
}

enum http_handler_result handleGETFile(HTTPRequest *request, HTTPResponse *response, void *filter)
{

    enum http_handler_result ret = SUCCESSFUL;

    // test if file exists
    if (!current_file.exists && current_file.stream == NULL)
    {
        ret = NOT_FOUND_ERROR;
        makeNotFound(response, "File doesn't exist!");
        goto error;
    }

    bool isDir = S_ISDIR(current_file.stat_metadata.st_mode);

    if (getQueryParam(request, "list") && isDir)
    {
        int result = handleDirectoryList(current_file.path, request, response, (FileSystemHandler *)current_handler);
        ret = result ? HTTP_ERROR : SUCCESSFUL;
        goto error;
    }

    if (chooseContentType(current_file.path, request, response))
    {

        ret = HTTP_ERROR;
        makeMediaTypeNotSupported(response, "Media Type not supported for this file!");
        goto error;
    }
    setHeader(response, ACCEPT_RANGE_HEADER_NAME, "bytes");


    char *rangeHeader = getHeader(request, RANGE_HEADER_NAME);
    if (rangeHeader)
    {
        if (handleGETRanged(current_file.stream, &current_file.stat_metadata, request, response, rangeHeader))
        {
            ret = HTTP_ERROR;
            goto error;
        }

        return ret;
    }

    int result = readFileIntoBody(current_file.stream, response, current_file.stat_metadata.st_size);
    if (result)
    {
        makeServerError(response, "Failed to read file!");
        ret = HTTP_ERROR;
        goto error;
    }


error:
    // any error cleanup
    // the request handler handles sending error responses if need be
    return ret;
}

void replacePrefixWithWebroot(HTTPRequest *request, FileSystemHandler *fsHandler)
{
    sanitizePath(&request->uriPath);

    removePrefix(&request->uriPath, &fsHandler->pathPrefix);

    // add webroot to prefix the path
    concatenatePath(&fsHandler->webroot, &request->uriPath);
}


enum http_handler_result replacePathPrefixFilter(HTTPRequest *request, HTTPResponse *response, void *currentFilter)
{

    RequestFilter *filter = currentFilter;
    FileSystemHandler *handler = filter->args;
    replacePrefixWithWebroot(request, handler);
    return doNextFilter(filter, request, response);
}


Route getFSHandlerRoute(FileSystemHandler *fsHandler)
{
    Route route;
    initRoute(&route, fsHandler->pathPrefix);
    route.handlerObject = fsHandler;
    chainFilter(&route.filterChain, replacePathPrefixFilter, fsHandler);
    route.handlers[DELETE].cors = (CORSArgs){true, ALLOWED_ORIGIN};
    route.handlers[POST].cors = (CORSArgs){true, ALLOWED_ORIGIN};
    route.handlers[PUT].cors = (CORSArgs){true, ALLOWED_ORIGIN};

    chainFilterHandler(&route.handlers[POST], csrfFilter, NULL);
    chainFilterHandler(&route.handlers[POST], authFilter, NULL);
    chainFilterHandler(&route.handlers[POST], findFileFilter, "w");
    chainFilterHandler(&route.handlers[POST], handlePOSTFile, NULL);

    chainFilterHandler(&route.handlers[DELETE], csrfFilter, NULL);
    chainFilterHandler(&route.handlers[DELETE], authFilter, NULL);
    chainFilterHandler(&route.handlers[DELETE], findFileFilter, NULL); // delete doesnt requrie a file handle
    chainFilterHandler(&route.handlers[DELETE], handleDELETEFile, NULL);

    chainFilterHandler(&route.handlers[PUT], csrfFilter, NULL);
    chainFilterHandler(&route.handlers[PUT], authFilter, NULL);
    chainFilterHandler(&route.handlers[PUT], findFileFilter, NULL);
    chainFilterHandler(&route.handlers[PUT], handlePUTFile, NULL);

    chainFilterHandler(&route.handlers[GET], findFileFilter, "r+");
    chainFilterHandler(&route.handlers[GET], indexHtmlFilter, "r+");
    chainFilterHandler(&route.handlers[GET], httpCacheFilter, NULL);
    chainFilterHandler(&route.handlers[GET], handleGETFile, NULL);

    chainFilterHandler(&route.handlers[HEAD], findFileFilter, NULL);
    chainFilterHandler(&route.handlers[HEAD], indexHtmlFilter, NULL);
    chainFilterHandler(&route.handlers[HEAD], handleHEADFile, NULL);

    return route;
}

void initFileSystemHandler(FileSystemHandler *fsHandler, char *pathPrefix, char *webroot)
{

    stringToPath(&fsHandler->pathPrefix, pathPrefix);
    stringToPath(&fsHandler->webroot, webroot);
    fsHandler->acceptedEncodings = NULL;
}

void addFileSystemHandler(Router *router, FileSystemHandler *fsHandler)
{
    Route route = getFSHandlerRoute(fsHandler);
    addRoute(router, &route);
}
