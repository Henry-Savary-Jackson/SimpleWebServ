

#include "auth.h"
#include "http.h"
#include "server.h"
#include <time.h>
void handleCors(CORSArgs* cors,HTTPRequest* request, HTTPResponse* response)
{
    setHeader(response, ACCESS_CONTROL_CORS_HEADER_NAME, cors->origin);
    if (cors->allow_credentials)
    {
        setHeader(response, ACCESS_CONTROL_CRED_CORS_HEADER_NAME, "true");
    }
    char * methods = getHeader(request, REQUEST_CORS_HEADER_NAME) ;
    if (methods ){
        setHeader(response, ACCESS_CONTROL_HEADERS_CORS_HEADER_NAME,methods);
    }
}


enum http_handler_result defaultCorsFilter(HTTPRequest *request, HTTPResponse *response,  void * filter){

    RequestFilter* currentFilter = filter;
    CORSArgs* cors = currentFilter->args;
    handleCors(cors, request,response);
    return doNextFilter(currentFilter, request, response);
}
enum http_handler_result routeCORSFilter(HTTPRequest *request, HTTPResponse *response,  void * filter){

    RequestFilter* currentFilter = filter;
    if (current_route == NULL){
        makeBadRequest(response, "No Route!");
        return HTTP_ERROR;
    }
    handleCors(&current_route->cors, request,response);
    return doNextFilter(currentFilter, request, response);
}
