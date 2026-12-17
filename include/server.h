#pragma once

#include "cc_array.h"
#include "cc_list.h"
#include "http.h"
#include "threadpool.h"
#include <netinet/in.h>
#include <stdio.h>
#include <sys/stat.h>
#include <threads.h>
#include <fcntl.h>

extern thread_local Arena arena ;

void* custom_alloc(size_t size);
void* custom_calloc(size_t blocks,size_t size);
void custom_free(void* ptr);
char* custom_strdup(const char* str);

void* glbl_custom_alloc(size_t size);
void* glbl_custom_calloc(size_t blocks,size_t size);
void glbl_custom_free(void* ptr);
char* glbl_custom_strdup(const char* str);

typedef struct
{
    CC_Array *routes;
}Router;


typedef struct{
  int connfd;
} Connection; // thread_local

extern thread_local Connection connection;


typedef struct{
  Path webroot;
  Path pathPrefix;
  enum http_encoding* acceptedEncodings;
} FileSystemHandler ;

typedef struct{
    bool allow_credentials;
    char* origin;
} CORSArgs;

enum http_handler_result{
  FIRST_LINE_ERROR
  ,HEADER_ERROR,
  METADATA_ERROR,
  SCAN_BODY_ERROR,
  HTTP_ERROR,
  NOT_FOUND_ERROR,
  SUCCESSFUL,
};

#define TIMEOUT 60
#define MAX_EVENTS 1000

#define ALLOWED_ORIGIN "http://localhost:5173"

typedef enum http_handler_result (*filterChainHandle)(HTTPRequest * request, HTTPResponse * response , void* currentFilter   );

typedef struct {
  filterChainHandle callback;
  void * args;
  void * next;
} RequestFilter;

typedef struct {
  int size;
  RequestFilter* head;
  RequestFilter* tail;
} RequestFilterChain;

typedef struct {
  enum http_method method;
  CORSArgs cors; // cors args specifically for that, kept here for simplicity's sake
  RequestFilterChain filterChain; // a filter chain for a particular http method
} RequestHandler;

typedef struct {
  RequestHandler handlers[HTTP_NUM_SUPPORTED_METHODS-1];// we dont handle the OPTIONS method, other global filter handle this
  void* handlerObject;
  Path prefixPattern;
  RequestFilterChain filterChain; // custom filters specfic for each route
}Route;

typedef struct
{
    char *webroot;
    char *name;
    char *host;
    int port;
    int maxWorkers;
    char *ipAddr;
    struct sockaddr_in sock;
    int socketfd;
    RequestFilterChain filterChain;
    ThreadPool pool;
    Router router;
}Server;


typedef struct {
  char * path;
  FILE* stream;
  struct stat stat_metadata;
  int f_errno;
  bool exists;
  char* mode;
} RequestFile;

extern thread_local Route* current_route;
extern thread_local RequestHandler * current_handler ;
extern thread_local RequestFile current_file ;
extern CORSArgs glblCORS ;
extern Server server ;

void initRequestFilter(RequestFilter* filter, filterChainHandle callback, void* args);
void setNextRequestFilter(RequestFilter* filter, RequestFilter* next);

void initRequestFile();

void initRequestHandler(RequestHandler* handler, enum http_method method);

void initRequestFilterChain(RequestFilterChain* filter);
int chainFilterHandler(RequestHandler* handler,filterChainHandle next, void* args);
int chainFilter(RequestFilterChain* filterChain,filterChainHandle next, void* args);
int chainFilters(RequestFilterChain* filterChain,filterChainHandle* filters,void** args, int n_filters);
enum http_handler_result passRequestToHandler(RequestHandler* handler, HTTPRequest * request, HTTPResponse * response);
enum http_handler_result passRequestToFilterChain(RequestFilterChain* filterChain, HTTPRequest * request, HTTPResponse * response);
enum http_handler_result doNextFilter(RequestFilter* filter, HTTPRequest * request, HTTPResponse * response);

void initServerFilterChain(Server* server);
enum http_handler_result routingFilter(HTTPRequest * request, HTTPResponse * response , void* currentFilter );
enum http_handler_result enterRouteFilter(HTTPRequest * request, HTTPResponse * response , void* currentFilter );
enum http_handler_result globalOptionsFilter(HTTPRequest * request, HTTPResponse * response , void* currentFilter );
enum http_handler_result optionsFilter(HTTPRequest * request, HTTPResponse * response , void* currentFilter );
enum http_handler_result replacePathPrefixFilter(HTTPRequest *request, HTTPResponse *response, void *currentFilter);
enum http_handler_result findFileFilter(HTTPRequest *request, HTTPResponse *response, void *currentFilter);
enum http_handler_result indexHtmlFilter(HTTPRequest *request, HTTPResponse *response, void *currentFilter);
enum http_handler_result httpCacheFilter(HTTPRequest *request, HTTPResponse *response, void *currentFilter);
enum http_handler_result setAllowHeader(HTTPResponse* response, Route* route);


void initServer(Server* server, char* host, char* name, char* webroot , int maxWorkers);
void setServerAddress(Server *server, char *ipAddr, int port) ;
int bindSocket(Server* server);
void freeServer(Server* server);
void resetHandlerThread() ;
void launch(Server *server) ;
void shutDownServer(Server* server);


void initRouter(Router *router);
void initRoute(Route* route, Path prefixPattern);
void addRoute(Router* router, Route* handler );
int longestPrefixMatch(Router* router, HTTPRequest* request, Route** chosenRoute, RequestHandler** chosenHandler);
int checkHTTPMethod(Route *route, enum http_method method);
enum http_method getIntendedHTTPMethod(HTTPRequest* request);
void addFileSystemHandlerServer(Server* server, FileSystemHandler* handler);

Route getFSHandlerRoute(FileSystemHandler *fsHandler);

enum http_handler_result handleRequestRouter(Route* route, HTTPRequest* request, HTTPResponse* response);
void freeRouter(Router* router);

void initFileSystemHandler(FileSystemHandler* fsHandler, char * pathPrefix, char* webroot);
void addFileSystemHandler(Router* router, FileSystemHandler* fsHandler);
int handleDirectoryList(char * path, HTTPRequest *request, HTTPResponse *response, FileSystemHandler *handler);
int createFileLine(char * path , char out[PATH_MAX], int* count );

int setNonBlocking(int socketfd);

enum http_handler_result prepareRequest(HTTPRequest *request, HTTPResponse *response, Server *server, bool* keepAlive);
