#include "cc_hashtable.h"
#include "utils.h"
#include <assert.h>
#include <http.h>
#include <parser.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/types.h>
enum http_instream_status readBodyChunked(HTTPRequest *request)
{
    enum http_instream_status status_strm;

    while ((status_strm = readNextChunk(request->inputStream)) != TRAILER_CHUNK_REACHED)
    {
        if (status_strm != LF_REACHED)
        {
            return status_strm;
        }
        appendGrowingBuffer(&request->bodyBuffer,
                            request->inputStream->currentChunk,
                            request->inputStream->currentChunkSize);
        request->inputStream->currentChunk = NULL;
        request->inputStream->currentChunkSize = -1;
        request->inputStream->chunkState = CHUNK_SIZE;
    }
    return RECV_SUCCESS;
}
enum http_instream_status readNextChunk(HTTPStream *stream)
{
    const int BASE = 16;
    switch (stream->chunkState)
    {
    case CHUNK_SIZE:
        char *sizeS;
        int sizeSLen;
        enum http_instream_status stat = readLine(stream, &sizeSLen, &sizeS);
        if (stat != LF_REACHED)
        {
            // error
            return stat;
        }
        stream->currentChunkSize = (int)strtol(sizeS, NULL, BASE);
        stream->chunkState = CHUNK_BODY;
    case CHUNK_BODY:
        stat = consumeBody(stream, &stream->currentChunk, stream->currentChunkSize + HTTP_LINE_END_TOK_SIZE);
        if (stat != RECV_SUCCESS)
        {
            return stat;
        }
        return stream->currentChunkSize > 0 ? RECV_SUCCESS : TRAILER_CHUNK_REACHED;
    }
}
enum http_instream_status readTrailerSection(HTTPStream *stream, CC_HashTable *trailerParams)
{

    // Do nothing for now
    enum http_instream_status status;
    int lineLength;
    char *lineBuf;
    while ((status = readLine(stream, &lineLength, &lineBuf) != EMPTY_LINE))
    {
        if (status != LF_REACHED)
        {
            return status;
            // uh oh
        }
        // convert header into trailer params
    }
    return status;
}

/** send body chunks
 */
enum http_outstream_status sendChunk(HTTPStream* stream, char *chunk, unsigned long size)
{
    const int maxSizeHex = 16;
    char outBuffer[size + maxSizeHex + (2 * HTTP_LINE_END_TOK_SIZE) + 1];
    size_t totalSize = snprintf(outBuffer, maxSizeHex, "%x%s", (uint)size, HTTP_LINE_END_TOK);
    // add chunk data to buffer
    memcpy(outBuffer + totalSize, chunk, size);
    totalSize += size;

    // add final end CRLF
    memcpy(outBuffer + totalSize, HTTP_LINE_END_TOK, HTTP_LINE_END_TOK_SIZE);
    totalSize += HTTP_LINE_END_TOK_SIZE;

    size_t nSent = 0;
    appendGrowingBuffer(&stream->outBuffer, outBuffer, totalSize);
    enum http_outstream_status result = sendDataTCP(stream->connfd, outBuffer, totalSize, &nSent);
    stream->sendoffset += nSent;

    return result;
}
enum http_outstream_status sendFinalChunk(HTTPStream* stream)
{
    return sendChunk(stream, "", 0);
}
enum http_outstream_status sendTrailerChunk(HTTPStream* stream, CC_HashTable *trailerParams)
{
    return SEND_SUCCESS;
}
enum http_outstream_status sendBodyChunks(HTTPResponse *response, int maxChunkSize)
{
    size_t contentLength = response->contentLength;
    HTTPStream* stream = response->stream;
    while (stream->sendoffset < contentLength)
    {

        size_t nLeft = contentLength - response->sentIndex ;
        size_t size = (nLeft >= maxChunkSize) ? maxChunkSize : nLeft;
        enum http_outstream_status result = sendChunk(stream, response->body + response->sentIndex, size);
        if (result != SEND_SUCCESS && result != WAITING_FOR_SEND)
        {
            return result;
        }
        response->sentIndex += size;
    }
    return sendFinalChunk(stream);;
}
