#include "internal.h"
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>

cedar_status cedar_lock_handle(FILE *file, int read_only) {
    struct flock lock;
    if (file == NULL) return CEDAR_INVALID_ARGUMENT;
    lock.l_type = read_only ? F_RDLCK : F_WRLCK;
    lock.l_whence = SEEK_SET;
    lock.l_start = 0;
    lock.l_len = 0;
    lock.l_pid = 0;
    if (fcntl(fileno(file), F_SETLK, &lock) != 0)
        return (errno == EACCES || errno == EAGAIN) ? CEDAR_BUSY : CEDAR_IO_ERROR;
    return CEDAR_OK;
}

void cedar_unlock_handle(FILE *file) {
    struct flock lock;
    if (file == NULL) return;
    lock.l_type = F_UNLCK;
    lock.l_whence = SEEK_SET;
    lock.l_start = 0;
    lock.l_len = 0;
    lock.l_pid = 0;
    (void)fcntl(fileno(file), F_SETLK, &lock);
}
