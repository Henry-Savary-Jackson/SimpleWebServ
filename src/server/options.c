#include "cc_array.h"
#include "http.h"
#include "server.h"
#include "utils.h"
#include "auth.h"
#include <string.h>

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
        handleCors(&glblCORS, request, response);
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

    for (int i = 0; i < HTTP_NUM_SUPPORTED_METHODS-1; i++)
    {
        if (route->handlers[i].filterChain.size <= 0 ){
            continue;
        }
        enum http_method method = (enum http_method)i;
        strcat(header_str, http_method_arr[i]); // fetch the corresponding string to the enum
        strcat(header_str, ", ");
    }
    header_str[MAX(strlen(header_str)-2,0)] = 0; // remove last ", "
    setHeader(response, OPTIONS_ALLOW_HEADER, header_str);
    setHeader(response, ACCESS_CONTROL_METHOD_CORS_HEADER_NAME, header_str);
    return SUCCESSFUL;
}
