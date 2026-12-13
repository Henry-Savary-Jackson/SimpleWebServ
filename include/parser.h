#pragma once

#include "cc_array.h"
#include "cc_deque.h"
#include "cc_hashtable.h"
#include "cc_pqueue.h"
#include "cc_queue.h"
#include "http.h"
#include "utils.h"
#include <magic.h>
#include <zlib.h>
#include <sys/stat.h>

typedef struct
{
    char *major;
    char *minor;
    float q;
} MimeTypeQualityValue;

typedef struct
{
    enum http_encoding encoding;
    float q;
} EncodingQualityValue;

enum cookie_samesite
{
    STRICT = 0,
    LAX = 1,
    NONE = 2
};
extern char *cookie_samesite_arr[3];

#define COOKIE_SAMESITE_STRICT_STR "Strict"
#define COOKIE_SAMESITE_LAX "Lax"
#define COOKIE_SAMESITE_NONE "None"

#define COOKIE_DEFAULT_MAX_AGE 3600
#define COOKIE_SAMESITE_STR(ss) cookie_samesite_arr[(int)(ss)]

typedef struct
{
    char *name;
    char *value;
    bool secure;
    char *path;
    bool httpOnly;
    int maxAge;
    enum cookie_samesite samesite;
} Cookie;

typedef struct
{
    unsigned long start;
    unsigned long  end;
} Range;


extern thread_local magic_t magic;

enum http_instream_status scanFirstLine(HTTPRequest *request);
enum http_instream_status scanHeaders(HTTPRequest *request);

enum http_instream_status scanBody(HTTPRequest *request);
int decompressBody(HTTPRequest *request, enum http_encoding encoding);

enum http_outstream_status sendResponse(HTTPResponse *response);
int encodeHeaders(CC_HashTable* headers, GrowingBuffer *buffer);
#define encodeHeadersResponse(r, b) encodeHeaders((r)->headers, b);

int encodeResponseBody(HTTPResponse *response, GrowingBuffer *buffer);
int prepareHTTPResponseStatusLine(HTTPResponse *response, GrowingBuffer *buffer);
int prepareHTTPResponse(HTTPResponse *response);
int prepareHTTPRequestMetadata(HTTPRequest *request);
int prepareResponseBody(HTTPResponse *response);
int compressResponseBody(HTTPResponse *response, enum http_encoding encoding);


/* Chunked body reading
*/
enum http_instream_status readBodyChunked(HTTPRequest *request);
enum http_instream_status readNextChunk(HTTPStream *stream);
enum http_instream_status readTrailerSection(HTTPStream *stream, CC_HashTable *trailerParams);

/** send body chunks
 */
enum http_outstream_status sendChunk(HTTPStream* stream, char *chunk, unsigned long size);
enum http_outstream_status sendFinalChunk(HTTPStream* stream);
enum http_outstream_status sendTrailerChunk(HTTPStream* stream, CC_HashTable *trailerParams);
enum http_outstream_status sendBodyChunks(HTTPResponse *response, int maxChunkSize);

/*
 *
 */
#define ENCODING_STR_MAX_SIZE 64
#define MIMETYPE_STR_MAX_SIZE 64
#define DEFAULT_Q_VALUE 1.0f

CC_PQueue *decodeQualityValues(CC_Deque *teList, void *(*decodeFunc)(char *), int (*cmp)(const void *, const void *));
CC_PQueue *decodeAcceptEncodings(CC_Deque *teList);
CC_PQueue *decodeAcceptTypes(CC_Deque *teList);
void *decodeSingleMimetypeQualityValue(char *qvString);
void *decodeSingleEncodingQualityValue(char *qvString);

int decideContentEncoding(CC_PQueue *encqueue, enum http_encoding *chosenEncoding);
void setTransferEncoding(HTTPResponse *response, enum http_encoding encoding);
int decideTransferEncoding(CC_PQueue *encqueue, enum http_encoding *chosenEncoding);
void decodeTransferCodingString(char *qvString, CC_Queue **queue);

int decideContentType(CC_PQueue *ctqueue, char *actualMimetype, char **decidedMimetype);
void setContentType(HTTPResponse *response, char *mimetype);

int decodeRequestContentMimeType(char *qvString, MediaType *mediaType);

char *getMimeTypeForFile(char *filepath);

int loadMagicDB();

int decode_zlib_prepare(z_streamp strm);
int encode_zlib_prepare(z_streamp strm);
int encode_gzip_prepare(z_streamp strm);
int decode_gzip_prepare(z_streamp strm);

int decode_zstream(z_streamp strm, char **output, int *outSize);
int encode_zlib(char *data, int inSize, char **output, int *outSize);
int decode_zlib(char *data, int inSize, char **output, int *outSize);

int encode_gzip(char *data, int inSize, char **output, int *outSize);
int decode_gzip(char *data, int inSize, char **output, int *outSize);

unsigned long compressStream(z_streamp strm, bool isEOF);
int inflateChunk(z_streamp strm, int outSize, char *outChunk);


enum http_instream_status handleTransferCodingRequest(HTTPRequest *request);
int handleEncodingRequest(HTTPRequest *request);

int parseCookies(char *cookiesStr, HTTPRequest *request);
int encodeCookies(HTTPResponse *response);

void initCookie(Cookie *cookie, char *name, char *value);
Cookie *getCookieResponse(HTTPResponse *response, char *name);
void setCookieResponse(HTTPResponse *response, Cookie *cookie);

int decodeRanges(char *inStr, struct stat *fstat, CC_Array* arr);
