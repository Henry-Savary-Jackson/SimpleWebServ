#include "http.h"
#include "parser.h"
#include "server.h"
#include "utils.h"
#include <asm-generic/errno-base.h>
#include <dirent.h>
#include <errno.h>
#include <linux/limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <libgen.h>
#include <unistd.h>
#include <time.h>

int createFileLine(char * path , char out[PATH_MAX], int* count ){
    struct stat file_stat ;
    int result = stat(path,&file_stat );
    if (result){
        return -2;
    }

    struct timespec time =file_stat.st_mtim;
    long time_mod = file_stat.st_mtim.tv_sec;
    bool isDir = (bool) S_ISDIR(file_stat.st_mode);

    char* mimetype = isDir? "DIR": getMimeTypeForFile(path);
    char * filename= basename(path);
    *count = snprintf(out, PATH_MAX, "%s:%ld:%s\n",mimetype, time_mod, filename);
    if (*count >= PATH_MAX){
        *count = PATH_MAX -1;
        return -1;
    }
    return 0 ;
}

int listDir(char* path, GrowingBuffer* outputBuffer ){
    DIR* dir = opendir(path);
    int ret = 0;
    if (!dir){
        ret = errno;
        goto close;
    }
    int dirPathLen = (int)strlen(path);
    struct dirent* entry;
    char entry_path[PATH_MAX];
    strcpy(entry_path, path);

    char line[PATH_MAX];

    while ((entry = readdir(dir))){
        if (!strcmp(entry->d_name, "..") || !strcmp(entry->d_name, ".")){
            continue;
        }
        bool isDir = (bool)(entry->d_type & DT_DIR);
        entry_path[dirPathLen] = 0;
        strcat(entry_path, PATH_SEP_STR);
        strcat(entry_path, entry->d_name);
        int count_chars = 0;
        createFileLine(entry_path,  line, &count_chars );
        appendGrowingBuffer(outputBuffer, line, count_chars );
    }
close:
    closedir(dir);
    return ret;
}

int handleDirectoryList(char * path, HTTPRequest *request, HTTPResponse *response, FileSystemHandler *handler){

    GrowingBuffer buffer;
    initGrowingBuffer(&buffer, 1024);
    response->contentEncoding = IDENTITY_ENCODING;
    response->transferEncoding = IDENTITY_ENCODING;

    int result = listDir(path, &buffer);
    if (result){
        switch (result){
            case EACCES:
                makeServerError(response, "Server has insufficient permissions to read folder");
                return -1;
            default:
                return -1;
        }
    }

    setResponseBody(response, buffer.ptr, MAX(buffer.size-1,0));

    return 0;
}
