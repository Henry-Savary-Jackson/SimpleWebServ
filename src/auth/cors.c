

#include "auth.h"
#include "http.h"
#include "server.h"
void handleCors(CORSArgs* cors, HTTPResponse* response)
{
    setHeader(response, ACCESS_CONTROL_CORS_HEADER_NAME, cors->origin);
    if (cors->allow_credentials)
    {
        setHeader(response, ACCESS_CONTROL_CRED_CORS_HEADER_NAME, "true");
    }
}
