
#include "cc_array.h"
#include "cc_common.h"
#include "auth.h"
#include "http.h"
#include "memory/cc_dynamic_pool.h"
#include "parser.h"
#include "server.h"
#include "utils.h"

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
    Route *newPtr = custom_alloc(sizeof(Route));
    memcpy(newPtr, handler, sizeof(Route));
    cc_array_add(router->routes, newPtr);
}

int longestPrefixMatch(Router *router, HTTPRequest *request, Route** chosenRoute)
{
    int maxMatch = -1;
    bool oneMatch = false;

    CC_ArrayIter iterator;

    Route * currentRoute =NULL;
    *chosenRoute = NULL;
    bool oneFound = false;

    cc_array_iter_init(&iterator, router->routes);
    enum cc_stat stat;

    while ((stat = cc_array_iter_next(&iterator, (void **)&currentRoute)) != CC_ITER_END)
    {
        int match = prefixMatchPaths(&currentRoute->prefixPattern, &request->uriPath);

        if (match <= maxMatch){
            continue;
        }
        if (checkHTTPMethod(currentRoute, request)){
            oneFound = true;
            continue;
        }
        maxMatch = match;
        *chosenRoute = currentRoute;
    }
    if (*chosenRoute){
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
    // then if successful, pass to servlet handler fo route
    return route->handle(request, response, route->handlerObject);
}



void initRoute(Route *route, Path prefixPattern, enum http_method *supportedMethods, int numSupportedMethods)
{
    route->prefixPattern = prefixPattern;
    route->handle = NULL;
    route->handlerObject = NULL;
    CC_ArrayConf conf;
    cc_array_conf_init(&conf);
    conf.mem_alloc = custom_alloc;
    conf.mem_calloc = custom_calloc;
    conf.mem_free = custom_free;
    cc_array_new_conf(&conf, &route->allowedMethods);

    initRequestFilterChain(&route->filterChain);
    chainFilter(&route->filterChain, sessionIDFilter, NULL);
    for (int i = 0; i < numSupportedMethods; i++)
    {
        enum http_method *method_p = custom_alloc(sizeof(enum http_method));
        *method_p = supportedMethods[i];
        cc_array_add(route->allowedMethods, method_p);
    }
    route->cors = (CORSArgs){false, "*"};
}
