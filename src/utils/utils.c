#include "arena.h"
#include "cc_array.h"
#include "memory/cc_dynamic_pool.h"
#include "server.h"
#include <ctype.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <utils.h>


Allocator getAllocatorGlobalArena( ){
    return (Allocator){glbl_custom_alloc, glbl_custom_calloc, glbl_custom_free};
}
Allocator getAllocatorLocalArena( ){
    return (Allocator){custom_alloc, custom_calloc, custom_free};
}
Allocator getAllocatorDefault(){
    return (Allocator){malloc, calloc, free};
}
void initAllocatorGlobalArena(Allocator* allocator ){
    allocator->custom_alloc = glbl_custom_alloc;
    allocator->custom_calloc = glbl_custom_calloc;
    allocator->custom_free = glbl_custom_free;
}

void initGrowingBuffer(GrowingBuffer *buffer, int capacity){
    initGrowingBufferAlloc(buffer, capacity , &defaultAlloc);
}

void initGrowingBufferAlloc(GrowingBuffer *buffer, int capacity, Allocator* allocator){
    buffer->capacity = capacity;
    buffer->size = 0;
    buffer->allocator = allocator;
    buffer->ptr = buffer->allocator->custom_alloc(capacity);
}
void appendGrowingBuffer(GrowingBuffer *buffer, char *src, size_t size)
{
    int newSize = (int)size + buffer->size;
    increaseCapacityGrowingBuffer(buffer, (int)size);
    if (src != NULL){
        memcpy(buffer->ptr + buffer->size, src, size);
    }
    buffer->size = newSize;
}

void increaseCapacityGrowingBuffer(GrowingBuffer *buffer, int amount)
{
    int newSize = amount + buffer->size;
    if (buffer->capacity <= newSize)
    {
        size_t oldCapacity = buffer->capacity;
        do
        {
            buffer->capacity <<= 1;
        } while (buffer->capacity <= newSize);

        char *new_ptr = buffer->allocator->custom_alloc(buffer->capacity);
        memcpy(new_ptr, buffer->ptr, oldCapacity);
        buffer->allocator->custom_free(buffer->ptr);
        buffer->ptr = new_ptr;
    }
}

void resetGrowingBuffer(GrowingBuffer* buffer){
    buffer->size = 0;
}

void freeGrowingBuffer(GrowingBuffer* buffer){
    buffer->allocator->custom_free(buffer->ptr);
}

void initString(String *s)
{
    memset(s, 0, sizeof(String));
}

void freeString(String *s)
{
    if (s->buf)
    {
        free(s->buf);
    }
}

void copyString(String *dst, char *src)
{
    freeString(dst);
    dst->length = (int)strlen(src);
    dst->buf = malloc(dst->length);
    strcpy(dst->buf, src);
}

void copyStringToPool(char **dst, char *src, CC_DynamicPool *pool)
{
    *dst = cc_dynamic_pool_malloc(strlen(src) + 1, pool);
    strcpy(*dst, src);
}

// we assume the last enum is for unknown
int arrLineSearch(char **arr, int size, char *key)
{
    int i = 0;
    while (i < size - 1)
    {
        if (!strcmp(key, arr[i]))
        {
            return i;
        }
        i++;
    }
    return i;
}
inline char separator()
{
#ifdef _WIN32
    return '\\';
#else
    return '/';
#endif
}

int tokenize(char *inStr,char token, int (*handle)(char *, void*), void* args)
{
    int strLen = strlen(inStr);
    char currentString[strLen];

    int index = 0;
    int consumedIndex = 0;
    int writeIndex = 0;
    while (index < strLen + 1)
    {
        char c = inStr[index];
        index++;
        if (c == token || c == 0)
        {
            currentString[writeIndex] = 0;
            int ret = handle(currentString, args);
            if (ret){
                return ret;
            }
            writeIndex = 0;
            continue;
        }
        currentString[writeIndex] = c;
        writeIndex++;
    }
    return 0;
}

void strToLower(char * str, char** out ){
    int len = (int)strlen(str);
    *out = custom_alloc(len+1);
    for (int i = 0; i <= len; i ++){
        (*out)[i] = (char) tolower((int)str[i]);
    }
}


void initCCArr(CC_Array ** array_p, Allocator* alloc){
    CC_ArrayConf conf;
    cc_array_conf_init(&conf);
    conf.mem_alloc = alloc->custom_alloc;
    conf.mem_calloc = alloc->custom_calloc;
    conf.mem_free = alloc->custom_free;
    cc_array_new_conf(&conf, array_p);
}
