#include "dupfinder.h"
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

ssize_t read_all_bytes(int fd, void *buf, size_t count) {
    size_t total_read = 0;
    uint8_t *ptr = (uint8_t *)buf;

    while (total_read < count) {
        if (g_stop_flag) {
            errno = EINTR;
            return -1;
        }
        ssize_t n = read(fd, ptr + total_read, count - total_read);
        if (n < 0) {
            if (errno == EINTR) {
                if (g_stop_flag) return -1;
                continue;
            }
            return -1;
        }
        if (n == 0) {
            break; /* EOF */
        }
        total_read += (size_t)n;
    }

    return (ssize_t)total_read;
}

int compare_two_files(const char *p1, const char *p2) {
    int fd1 = -1;
    int fd2 = -1;

    while ((fd1 = open(p1, O_RDONLY)) < 0) {
        if (errno == EINTR && !g_stop_flag) continue;
        return -1;
    }

    while ((fd2 = open(p2, O_RDONLY)) < 0) {
        if (errno == EINTR && !g_stop_flag) continue;
        close(fd1);
        return -1;
    }

    uint8_t buf1[CHUNK_SIZE];
    uint8_t buf2[CHUNK_SIZE];
    int result = 1;

    while (1) {
        if (g_stop_flag) {
            result = -1;
            break;
        }

        ssize_t r1 = read_all_bytes(fd1, buf1, CHUNK_SIZE);
        if (r1 < 0) {
            result = -1;
            break;
        }

        ssize_t r2 = read_all_bytes(fd2, buf2, CHUNK_SIZE);
        if (r2 < 0) {
            result = -1;
            break;
        }

        if (r1 != r2) {
            result = 0;
            break;
        }

        if (r1 == 0) {
            result = 1; /* 두 파일 모두 동시에 EOF 도달 */
            break;
        }

        if (memcmp(buf1, buf2, (size_t)r1) != 0) {
            result = 0; /* 불일치 청크 발견 시 즉시 조기 종료 */
            break;
        }
    }

    close(fd1);
    close(fd2);
    return result;
}
