#include "cc_array.h"
#include "http.h"
#include "server.h"
#include "utils.h"
enum http_handler_result globalOptionsFilter(HTTPRequest *request, HTTPResponse *response, void *currentFilter)
{

    if (request->method != OPTIONS)
    {
        goto do_next;
    }


    char *first_dir = NULL;
    enum cc_stat result = cc_deque_get_first(request->uriPath.directories, (void **)&first_dir);

    if (result != CC_OK)
    {
        makeBadRequest(response, "invalid path!");
        return HTTP_ERROR;
    }
    if (!strcmp("*", first_dir))
    {
        char header_str[256];
        header_str[0] = 0;
        for (int i = 0; i < HTTP_NUM_SUPPORTED_METHODS; i++)
        {
            strcat(header_str, http_method_arr[i]);
            if (i != HTTP_NUM_SUPPORTED_METHODS - 1)
            {
                strcat(header_str, ", ");
            }
        }
        // instead of continuing filter chain return
        response->statusCode = HTTP_OK;
        setHeader(response, OPTIONS_ALLOW_HEADER, header_str);
        response->contentLength = 0;
        return SUCCESSFUL;
    }

do_next:
    return doNextFilter(currentFilter, request, response);
}
enum http_handler_result optionsFilter(HTTPRequest *request, HTTPResponse *response, void *currentFilter)
{

    assert(current_route != NULL);
    if (current_route == NULL)
    {
        makeBadRequest(response, "Missing route!");
        return HTTP_ERROR;
    }
    if (request->method != OPTIONS)
    {
        return doNextFilter(currentFilter, request, response);
    }

    setAllowHeader(response, current_route);
    response->statusCode = HTTP_OK;
    response->contentLength = 0;
    return SUCCESSFUL;
}

enum http_handler_result setAllowHeader(HTTPResponse* response, Route* route){
    char header_str[256];
    header_str[0] = 0;


    CC_Array* arr;
    initCCArr(&arr);

    enum http_method methods [5] ={GET, POST, DELETE, PUT, HEAD};

    if (route->getFilterChain.size > 0){
        cc_array_add(arr, &methods[0] );
    }
    if (route->postFilterChain.size > 0){
        cc_array_add(arr, &methods[1] );
    }
    if (route->deleteFilterChain.size > 0){
        cc_array_add(arr, &methods[2] );
    }
    if (route->putFilterChain.size > 0){
        cc_array_add(arr, &methods[3] );
    }
    if (route->headFilterChain.size > 0){
        cc_array_add(arr, &methods[4] );
    }
    // TODO FIX THIS FUCKING SPAGUETTI CODE

    size_t numSupported = cc_array_size(arr);
    for (int i = 0; i < numSupported; i++)
    {
        enum http_method *method = NULL;
        enum cc_stat result_get = cc_array_get_at(arr, i, (void **)&method);
        if (result_get != CC_OK)
        {
            return HTTP_ERROR;
        }
        strcat(header_str, http_method_arr[(int)(*method)]); // fetch the corresponding string to the enum
        if (i != numSupported - 1)
        {
            // concat only if not last element
            strcat(header_str, ", ");
        }
    }
    setHeader(response, OPTIONS_ALLOW_HEADER, header_str);
    return SUCCESSFUL;
}
