

#include "http.h"
#include "utils.h"
#include <asm-generic/errno-base.h>
#include <asm-generic/errno.h>
#include <errno.h>
#include <stddef.h>
#include <sys/socket.h>
enum  http_outstream_status sendDataTCP(int connfd, char * chunk , size_t size, size_t* nTotalSent){
    *nTotalSent = 0;
    while (  *nTotalSent < size){
        long nSent = send(connfd, chunk+*nTotalSent,size-*nTotalSent, MSG_NOSIGNAL);
        if (nSent < 0 && errno == EINTR){
            // if interrupted by signal, continue
            continue;
        }
        if (nSent < 0){
            return errno == EWOULDBLOCK || errno == EAGAIN ? WAITING_FOR_SEND : SEND_ERROR;
        }
        *nTotalSent += (int)nSent;
    }
    return SEND_SUCCESS;
}
