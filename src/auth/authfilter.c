#include "cc_array.h"
#include "http.h"
#include "parser.h"
#include <auth.h>
#include <server.h>
#include <uuid/uuid.h>


enum http_handler_result authFilter(HTTPRequest *request, HTTPResponse *response,  void * filter)
{
    char *authCookie = getCookieRequest(request, AUTH_COOKIE_REMEMBER_ME_NAME);
    if (authCookie == NULL)
    {
        // handle no cookie found response
        makeUnauthorized(response, "Remember-me cookie is missing!");
        return HTTP_ERROR;
    }

    int result = checkUserToken(&auth, authCookie);
    if (result)
    {
        makeUnauthorized(response, "Remember-me token is incorrect!");
        return HTTP_ERROR;
    }

    return doNextFilter((RequestFilter*) filter, request, response);
}

enum http_handler_result roleFilter(HTTPRequest *request, HTTPResponse *response, void* filter)
{

    RequestFilter * currentFilter = filter;

    struct
    {
        char **roles;
        int n_roles;
    } *allowed_roles = currentFilter->args;

    for (int i = 0; i < allowed_roles->n_roles; i++)
    {
        if (!strcmp(current_user.role, allowed_roles->roles[i]))
        {
            return doNextFilter(currentFilter, request, response);
        }
    }

    makeForbidden(response, "User doesn't have the required role!");
    return HTTP_ERROR;
}

void addRoleFilter(Route* route,  char** roles, int n){
    struct {char** roles; int n;}* obj = glbl_custom_alloc(sizeof(char**)+ sizeof(int));
    obj->roles = (char**)glbl_custom_calloc(n, sizeof(char*));
    memcpy((void*)obj->roles, (void*)roles, sizeof(char*)*n);
    obj->n = n;
    chainFilter(&route->filterChain,roleFilter, obj);
}

enum http_handler_result sessionIDFilter(HTTPRequest *request, HTTPResponse *response,  void *filter)
{
    char *sessionID = getCookieRequest(request, AUTH_COOKIE_SESSIONID_NAME);

    if (!sessionID)
    {
        sessionID = generateSessionID();
        Cookie cookie;
        initCookie(&cookie, AUTH_COOKIE_SESSIONID_NAME, sessionID);
        setCookieResponse(response, &cookie);
    }
    current_user.sessionID = sessionID;
    return doNextFilter(filter, request, response);
}
