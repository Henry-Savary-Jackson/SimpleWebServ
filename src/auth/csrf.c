

#include "cc_common.h"
#include "cc_hashtable.h"
#include "http.h"
#include "auth.h"
#include "parser.h"
#include "server.h"
#include "utils.h"
#include <sys/types.h>
#include <uuid/uuid.h>

int csrfHandler(HTTPRequest *request, HTTPResponse *response, void *handler){
    AuthHandler* authHandler = handler;

    char * sessionID = current_user.sessionID;

    char * csrfToken = getCSRFForSession(sessionID);
    if (!csrfToken){
        goto make_new_csrf;
    }

send_resp:
    setResponseBody(response, csrfToken, AUTH_CSRF_TOKEN_SIZE-1);
    sendResponse(response,  connection.connfd);

    return 0;

make_new_csrf:
    // get session token;
    csrfToken = addCSRFToSession(sessionID);
    goto send_resp;
}

Route getCSRFRoute(){
    Route route;
    Path path;
    stringToPath(&path, "/csrf");
    enum http_method method = GET;
    initRoute(&route, path, &method, 1);
    chainFilter(&route.getFilterChain, gotoHandleFilter, csrfHandler);
    route.handlerObject = NULL;
    route.cors =(CORSArgs){.allow_credentials=true, .origin="http://localhost:5173"}; // TODO Make config give the origin for each route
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
