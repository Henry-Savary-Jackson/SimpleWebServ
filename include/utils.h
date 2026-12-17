#pragma once

#include "cc_array.h"
#include "cc_deque.h"
#include "memory/cc_dynamic_pool.h"
#include <curl/curl.h>
#include <iso646.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdio.h>
#include <sys/types.h>

enum http_outstream_status
{
    SEND_SUCCESS,
    WAITING_FOR_SEND,
    SEND_TIME_OUT,
    RESPONSE_ENCODING_ERROR,
    SEND_ERROR,
};
enum http_instream_status
{
    LF_REACHED,
    EOF_REACHED,
    TRAILER_CHUNK_REACHED,
    EMPTY_LINE,
    RECV_ERROR,
    DECOMPRESS_ERROR,
    RECV_SUCCESS,
    BUF_TOO_BIG,
    TIME_OUT,
    WAITING_FOR_DATA,
};


typedef struct
{
    char *buf;
    int length;
} String;


typedef struct
{
    void *(*custom_alloc)(size_t size);
    void *(*custom_calloc)(size_t blocks, size_t size);
    void (*custom_free)(void *ptr);
    char *(*custom_strdup)(const char *ptr);
} Allocator;
extern Allocator globalAlloc;
extern Allocator localAlloc;
extern Allocator defaultAlloc;
typedef struct
{
    bool isRoot;
    CC_Deque *directories;
    Allocator *allocator;
} Path;


typedef struct
{
    int capacity;
    int size;
    char *ptr;
    Allocator *allocator;
} GrowingBuffer;


Allocator getAllocatorGlobalArena();
Allocator getAllocatorLocalArena();
Allocator getAllocatorDefault();

void initGrowingBuffer(GrowingBuffer *buffer, int capacity);
void initGrowingBufferAlloc(GrowingBuffer *buffer, int capacity, Allocator *alloc);

void appendGrowingBuffer(GrowingBuffer *buffer, char *src, size_t size);
void increaseCapacityGrowingBuffer(GrowingBuffer *buffer, int amount);
void resetGrowingBuffer(GrowingBuffer *buffer);
void freeGrowingBuffer(GrowingBuffer *buffer);

void initString(String *str);
void freeString(String *str);
void copyString(String *dst, char *src);
char *allocStringArena(void *dict, char *value);
void copyStringToPool(char **dst, char *src, CC_DynamicPool *pool);
int arrLineSearch(char **arr, int size, char *key);
void strToLower(char *str, char **out);

int tokenize(char *inStr, char token, int (*handle)(char *, void *), void *args);

#define HTTP_METHOD(s)                                                                                                 \
    (enum http_method)(arrLineSearch((char **)http_method_arr, sizeof(http_method_arr) / sizeof(char *), (char *)(s)))
#define HTTP_ENCODING(s)                                                                                               \
    (enum http_encoding)(                                                                                              \
        arrLineSearch((char **)http_encoding_arr, sizeof(http_encoding_arr) / sizeof(char *), (char *)(s)))

#define HTTP_SUPPORTS_ENCODING(e)                                                                                      \
    (bool)(arrLineSearch((char **)http_encoding_arr, sizeof(http_method_arr) / sizeof(char *), (char *)(s)) == -1)

#define HTTP_CONTENT_TYPE(s) (enum http_content_type)(arrLineSearch(char**)http_content_type_arr, sizeof(http_method_arr)/sizeof(char *), ( char*)(s) ))

#define HTTP_METHOD_STRING(e) (char *)(http_method_arr[(int)(e)])
#define HTTP_ENCODING_STRING(e) (char *)(http_encoding_arr[(int)(e)])
#define HTTP_CONTENT_TYPE_STRING(e) (char *)(http_content_type_arr[(int)(e)])

inline char separator();

#ifdef _WIN32
#define PATH_SEP '\\'
#else
#define PATH_SEP '/'
#endif

#ifdef _WIN32
#define PATH_SEP_STR "\\"
#else
#define PATH_SEP_STR "/"
#endif

void initPath(Path *path, Allocator *allocator);
void stringToPath(Path *path, char *strPath, Allocator *allocator);
void commonRoot(Path *output, Path *path1, Path *path2, Allocator* allocator);
void concatenatePath(Path *prefix, Path *rest);
void pathToStr(Path *path, char *outBuffer);
void addToPath(Path *path, char *dirname);
void popFromPath(Path *path);
void removePrefix(Path *path, Path *prefix);
void sanitizePath(Path *path);
int prefixMatchPaths(Path *prefix, Path *path);
void freePath(Path *path);

enum http_outstream_status sendDataTCP(int connfd, char *chunk, size_t size, size_t *nTotalSent);

int writeToFile(FILE *file, char *chunk, unsigned long size);
int readFromFile(FILE *file, char *chunk, unsigned long size);


#define MIN(x, y) ((x) < (y) ? (x) : (y))
#define MAX(x, y) ((x) < (y) ? (y) : (x))

void initCCArr(CC_Array **array_p, Allocator *alloc);
extern thread_local CURL *curl;

char *url_encode(char *data, size_t size);

char *url_decode(char *data, size_t size);
