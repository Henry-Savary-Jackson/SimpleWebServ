#include "http.h"
#include "parser.h"
#include "server.h"
#include "utils.h"
#include <asm-generic/errno-base.h>
#include <auth.h>
#include <errno.h>
#include <stdio.h>
#include <uuid/uuid.h>

int readFile(char *path, HTTPRequest *request, HTTPResponse *response, void *handler, int connfd)
{

    FILE *openfile;
    do
    {
        openfile = fopen(path, "r");
        if (!openfile)
        {
            switch (errno)
            {
            case EINTR:
                break;
            case EACCES:
                makeNotFound(response, "HTML file not found!");
                return -1;
            default:
                makeServerError(response, "Server Error!");
                return -1;
            }
        }
    } while (!openfile);

    response->contentType = getMimeTypeForFile(path);

    const int FS_CHUNK_SIZE = 1 << 12;

    GrowingBuffer bufferBody;
    initGrowingBuffer(&bufferBody, HTTP_STREAM_INIT_BUFFER);


    char chunk[FS_CHUNK_SIZE];
    int n_chars = 0;
    while ((n_chars = readFromFile(openfile, chunk, FS_CHUNK_SIZE)) > 0)
    {
        appendGrowingBuffer(&bufferBody, chunk, n_chars);
    }
    setResponseBody(response, bufferBody.ptr, bufferBody.size);


    sendResponse(response, connfd);
    return 0;
}


enum http_handler_result loginHandlerCallback(HTTPRequest *request, HTTPResponse *response, void *filter)
{
    AuthHandler *authHandler = current_route->handlerObject;
    char *username = getQueryParam(request, "username");

    if (!username)
    {
        makeBadRequest(response, "Username is missing!");
        return HTTP_ERROR;
    }

    char *password = getQueryParam(request, "password");
    if (!password)
    {
        makeBadRequest(response, "Password is missing!");
        return HTTP_ERROR;
    }

    char * token;
    char * role;
    int ret = loginUser(&auth, username, password, &token, &role);
    switch (ret){
        case 0:
            break;
        case -2:
            makeNotFound(response, "User doesn't exist.");
            return HTTP_ERROR;
        case -1:
            // bad pwd
            makeBadRequest(response, "Wrong Password!");
            return HTTP_ERROR;
        default:
            makeServerError(response, "Server Error");
            return HTTP_ERROR;
    }

    Cookie rememberMe;
    initCookie(&rememberMe, AUTH_COOKIE_REMEMBER_ME_NAME, token);
    setCookieResponse(response, &rememberMe );

    Cookie roleCookie;
    initCookie(&roleCookie, AUTH_COOKIE_ROLE_NAME , role);
    roleCookie.httpOnly = false;
    setCookieResponse(response, &roleCookie );

    Cookie usernameCookie;
    initCookie(&usernameCookie, AUTH_COOKIE_USERNAME_NAME , username);
    usernameCookie.httpOnly = false;
    setCookieResponse(response, &usernameCookie );

    return SUCCESSFUL;
}

enum http_handler_result SignUpHandlerCallback(HTTPRequest *request, HTTPResponse *response, void *filter)
{
    AuthHandler *authHandler = current_route->handlerObject;
    char *username = getQueryParam(request, "username");

    if (!username)
    {
        makeBadRequest(response, "Username is missing!");
        return HTTP_ERROR;
    }
    char *password = getQueryParam(request, "password");
    if (!password)
    {
        makeBadRequest(response, "Password is missing!");
        return HTTP_ERROR;
    }
    char *role = getQueryParam(request, "role");
    if (!role)
    {
        makeBadRequest(response, "Role is missing!");
        return HTTP_ERROR;
    }

    char *token;
    int ret = signUpUser(&auth, username, password, role,&token);
    if (ret)
    {
        makeServerError(response, "Failed to hash password.");
        return HTTP_ERROR;
    }

    makeSuccessEmpty(response);

    return SUCCESSFUL;
}
Route getLoginRoute(AuthHandler *authHandler)
{

    Route route;
    Path pathLogin;
    stringToPath(&pathLogin, authHandler->loginURI);
    initRoute(&route, pathLogin );
    route.handlers[POST].cors =(CORSArgs){.allow_credentials=true, .origin="http://localhost:5173"}; // TODO Make config give the origin for each route
    chainFilterHandler(&route.handlers[POST], loginHandlerCallback , NULL);
    route.handlerObject = authHandler;

    chainFilter(&route.filterChain, csrfFilter , NULL);
    return route;
}

Route getSignUpRoute(AuthHandler *authHandler)
{

    Route route;
    Path pathLogin;
    stringToPath(&pathLogin, authHandler->signUpURI);
    initRoute(&route, pathLogin);
    chainFilterHandler(&route.handlers[POST],SignUpHandlerCallback , NULL);
    route.handlers[POST].cors =(CORSArgs){.allow_credentials=true, .origin="http://localhost:5173"}; // TODO Make config give the origin for each route
    route.handlerObject = authHandler;
    chainFilter(&route.filterChain,csrfFilter , NULL);
    chainFilter(&route.filterChain, authFilter, NULL);
    char * role = glbl_custom_strdup("admin");
    addRoleFilter(&route, &role, 1);

    // only admins can add other users
    return route;
}


void addAuthenticationHandler(Server* server, AuthHandler *authHandler)
{
    Route route = getLoginRoute(authHandler);
    addRoute(&server->router, &route);
    route = getSignUpRoute(authHandler);
    addRoute(&server->router, &route);
}

void initAuthHandler(AuthHandler *handler,
                     char *loginURI,
                     char *signUpURI,
                     char *adminURLPrefix,
                     char *adminHTMLLocation
                     )
{
    handler->adminHTMLLocation = adminHTMLLocation;
    handler->adminURLPrefix = adminURLPrefix;
    handler->loginURI = loginURI;
    handler->signUpURI = signUpURI;
}
