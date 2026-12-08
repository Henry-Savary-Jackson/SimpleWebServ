
#include "server.h"
#include "utils.h"
#include <curl/curl.h>
#include <curl/easy.h>
#include <threads.h>

thread_local CURL *curl =NULL;

char * url_encode(char * data, size_t size){
    char *output = curl_easy_escape(curl, data, (int)size); // add zero add end
    if (!output){
        return NULL;
    }

    char * local_output = custom_strdup(output);
    curl_free(output);
    return local_output;
}

char * url_decode(char * data, size_t size){

    int outLength = 0;
    char *output = curl_easy_unescape(curl, data, (int)size, &outLength);
    if (!output){
        return NULL;
    }// TODO add zero
    char * local_output = custom_strdup(output);
    curl_free(output);
    return local_output;

}
