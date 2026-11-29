
#include "cc_array.h"
#include "cc_common.h"
#include "auth.h"
#include "http.h"
#include "memory/cc_dynamic_pool.h"
#include "parser.h"
#include "server.h"
#include "utils.h"
#include <string.h>

void initRouter(Router *router)
{
    CC_ArrayConf conf;
    cc_array_conf_init(&conf);
    conf.mem_alloc = custom_alloc;
    conf.mem_calloc = custom_calloc;
    conf.mem_free = custom_free;
    cc_array_new_conf(&conf, (&router->routes));
}

void addRoute(Router *router, Route *handler)
{
    Route *newPtr = glbl_custom_alloc(sizeof(Route));
    memcpy(newPtr, handler, sizeof(Route));
    cc_array_add(router->routes, newPtr);
}

int longestPrefixMatch(Router *router, HTTPRequest *request, Route** chosenRoute, RequestHandler** chosenHandler)
{
    int maxMatch = -1;
    bool oneMatch = false;

    CC_ArrayIter iterator;

    Route * currentRoute =NULL;
    *chosenRoute = NULL;
    bool oneFound = false;

    enum http_method intended_method = getIntendedHTTPMethod(request);

    cc_array_iter_init(&iterator, router->routes);
    enum cc_stat stat;

    while ((stat = cc_array_iter_next(&iterator, (void **)&currentRoute)) != CC_ITER_END)
    {
        int match = prefixMatchPaths(&currentRoute->prefixPattern, &request->uriPath);

        if (match <= maxMatch){
            continue;
        }
        if (checkHTTPMethod(currentRoute, intended_method)){
            oneFound = true;
            continue;
        }
        maxMatch = match;
        *chosenRoute = currentRoute;
        *chosenHandler = &currentRoute->handlers[intended_method];
    }
    if (*chosenRoute != NULL && *chosenHandler != NULL){
        return 0;
    }

    return  oneFound ? -2 : -1;

}
void freeRouter(Router *router)
{
    // cc_array_destroy(router->requestHandlers);
}

enum http_handler_result handleRequestRouter(Route *route, HTTPRequest *request, HTTPResponse *response)
{
    // pass to filter chain of route
    enum http_handler_result result_fc = passRequestToFilterChain(&route->filterChain, request, response);
    if (result_fc != SUCCESSFUL){
        return result_fc;
    }
    switch (request->method) {
        case GET:
            return passRequestToHandler(&route->handlers[GET], request, response);
        case POST:
            return passRequestToHandler(&route->handlers[POST], request, response);
        case PUT:
            return passRequestToHandler(&route->handlers[PUT], request, response);
        case DELETE:
            return passRequestToHandler(&route->handlers[DELETE], request, response);
        case HEAD:
            return passRequestToHandler(&route->handlers[HEAD], request, response);
        default:
            makeMethodNotSupported(response, "Method Not supported");
            return HTTP_ERROR;
    }
    // then if successful, pass to servlet handler fo route
}



void initRoute(Route *route, Path prefixPattern )
{
    memset(route, 0, sizeof(Route));
    route->prefixPattern = prefixPattern;
    initRequestFilterChain(&route->filterChain);
    chainFilter(&route->filterChain, sessionIDFilter, NULL);

    for (int i =0 ; i < HTTP_NUM_SUPPORTED_METHODS-1; i++){
        initRequestHandler(&route->handlers[i], (enum http_method)i);
    }
}
