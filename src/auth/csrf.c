

#include "cc_common.h"
#include "cc_hashtable.h"
#include "http.h"
#include "auth.h"
#include "parser.h"
#include "server.h"
#include "utils.h"
#include <sys/types.h>
#include <uuid/uuid.h>

enum http_handler_result csrfHandler(HTTPRequest *request, HTTPResponse *response, void *filter){

    AuthHandler* authHandler = current_route->handlerObject;

    char * sessionID = current_user.sessionID;

    char * csrfToken = getCSRFForSession(sessionID);
    if (!csrfToken){
        goto make_new_csrf;
    }

send_resp:
    setResponseBody(response, csrfToken, AUTH_CSRF_TOKEN_SIZE-1);
    return SUCCESSFUL;

make_new_csrf:
    // get session token;
    csrfToken = addCSRFToSession(sessionID);
    goto send_resp;
}

Route getCSRFRoute(){
    Route route;
    Path path;
    stringToPath(&path, "/csrf", &globalAlloc);
    route.handlerObject = NULL;
    initRoute(&route, path);
    chainFilterHandler(&route.handlers[GET], csrfHandler, NULL);
    route.handlers[GET].cors =(CORSArgs){.allow_credentials=true, .origin=ALLOWED_ORIGIN}; // TODO Make config give the origin for each route
    return route;
}

enum http_handler_result csrfFilter(HTTPRequest* request, HTTPResponse * response,  void * filter){
    // try query paramso
    char * givenCSRF = getQueryParam(request, AUTH_CSRF_FORM_TOKEN_NAME);
    if (givenCSRF){
        // now check it
        goto check_csrf;
    }
    givenCSRF = getHeader(request, AUTH_CSRF_HEADER_TOKEN_NAME);

    if (!givenCSRF){
        goto error;
    }

check_csrf:
    char *sessionID = current_user.sessionID;
    if (!sessionID){
        goto error;
    }
    char* trueCSRF = getCSRFForSession(sessionID);
    if (!trueCSRF || strcmp(trueCSRF, givenCSRF) != 0 ){
        goto error;
    }
    return doNextFilter((RequestFilter*)filter, request, response);

error:
    response->statusCode = HTTP_FORBIDDEN;
    return HTTP_ERROR;
}
char *getCSRFForSession(char *sessionId){

    char * csrf;
    enum cc_stat stat = cc_hashtable_get(sessionIDToCSRF, sessionId, (void**)&csrf);
    if (stat != CC_OK){
        return NULL;
    }
    return csrf;
}
char *addCSRFToSession(char *sessionId){
    char * csrfPtr = glbl_custom_alloc(AUTH_CSRF_TOKEN_SIZE);
    uuid_t binCSRF;
    uuid_generate_random(binCSRF);
    uuid_unparse_lower(binCSRF, csrfPtr);
    enum cc_stat stat_add_new = cc_hashtable_add(sessionIDToCSRF,glbl_custom_strdup(sessionId), csrfPtr);
    if (stat_add_new != CC_OK){
        // some error
        return NULL;
    }
    return csrfPtr;
}
