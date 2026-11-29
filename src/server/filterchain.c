


#include "cc_common.h"
#include "cc_list.h"
#include "server.h"
#include <time.h>


void initRequestHandler(RequestHandler* handler, enum http_method method){
    handler->method = method;
    handler->cors = glblCORS;
    initRequestFilterChain(&handler->filterChain);
}

void initRequestFilter(RequestFilter *filter, filterChainHandle callback, void *args)
{
    filter->callback = callback;
    filter->args = args;
}

void initRequestFilterChain(RequestFilterChain *filter)
{
    filter->size = 0;
    filter->head = NULL;
    filter->tail = NULL;
}
int chainFilter(RequestFilterChain *filterChain, filterChainHandle next, void *args)
{
    RequestFilter *filter = glbl_custom_alloc(sizeof(RequestFilter));
    initRequestFilter(filter, next, args);
    if (filterChain->tail ==NULL){
        filterChain->tail = filter;
        filterChain->head = filter;

    }else{
        filterChain->tail->next = filter;
        filterChain->tail = filter;
    }
    filterChain->size ++;
    return 0;
}
int chainFilters(RequestFilterChain *filterChain, filterChainHandle *filters, void **args, int n_filters)
{
    for (int i = 0; i < n_filters; i++)
    {
        int ret = chainFilter(filterChain, filters[i], args[i]);
        if (ret)
        {
            return ret;
        }
    }
    return 0;
}

int chainFilterHandler(RequestHandler* handler,filterChainHandle next, void* args){
    return chainFilter(&handler->filterChain, next, args);
}

enum http_handler_result passRequestToHandler(RequestHandler* handler, HTTPRequest * request, HTTPResponse * response){
    if (handler->filterChain.size <= 0){
        return HTTP_ERROR;
    }
    return passRequestToFilterChain(&handler->filterChain, request, response);
}

enum http_handler_result passRequestToFilterChain(RequestFilterChain *filterChain,
                                                  HTTPRequest *request,
                                                  HTTPResponse *response                     )
{
    if (!filterChain->head){
        return SUCCESSFUL;
    }
    return filterChain->head->callback(request, response,  filterChain->head);
}

enum http_handler_result doNextFilter(RequestFilter* filter, HTTPRequest * request, HTTPResponse * response){
    RequestFilter* next = filter->next;
    if (next  == NULL){
        return SUCCESSFUL;
    }
    return next->callback(request, response, next);
}
