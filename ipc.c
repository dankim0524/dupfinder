#include "dupfinder.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

int init_ipc(SharedData **shm_out, sem_t **sem_out) {
    if (!shm_out || !sem_out) return -1;
    *shm_out = NULL;
    *sem_out = NULL;

    /* 이전 비정상 종료 시 잔존할 수 있는 IPC 객체 사전 정리 */
    shm_unlink(SHM_NAME);
    sem_unlink(SEM_NAME);

    int shm_fd = shm_open(SHM_NAME, O_CREAT | O_EXCL | O_RDWR, 0600);
    if (shm_fd < 0) {
        perror("[ERROR] shm_open");
        return -1;
    }

    if (ftruncate(shm_fd, sizeof(SharedData)) != 0) {
        perror("[ERROR] ftruncate");
        close(shm_fd);
        shm_unlink(SHM_NAME);
        return -1;
    }

    SharedData *shm = mmap(NULL, sizeof(SharedData), PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);
    close(shm_fd);

    if (shm == MAP_FAILED) {
        perror("[ERROR] mmap");
        shm_unlink(SHM_NAME);
        return -1;
    }

    memset(shm, 0, sizeof(SharedData));

    sem_t *sem = sem_open(SEM_NAME, O_CREAT | O_EXCL, 0600, 1);
    if (sem == SEM_FAILED) {
        perror("[ERROR] sem_open");
        munmap(shm, sizeof(SharedData));
        shm_unlink(SHM_NAME);
        return -1;
    }

    *shm_out = shm;
    *sem_out = sem;
    return 0;
}

int record_duplicate_result(SharedData *shm, sem_t *sem, const Task *t) {
    if (!shm || !sem || !t) return -1;

    while (sem_wait(sem) != 0) {
        if (errno == EINTR) {
            if (g_stop_flag) return -1;
            continue;
        }
        return -1;
    }

    /* Critical Section 시작 */
    int already_recorded = 0;
    for (uint32_t i = 0; i < shm->dup_count; i++) {
        if (strcmp(shm->entries[i].dup_path, t->path2) == 0) {
            already_recorded = 1;
            break;
        }
    }

    if (!already_recorded) {
        if (shm->dup_count < MAX_DUP_ENTRIES) {
            DupEntry *entry = &shm->entries[shm->dup_count];
            strncpy(entry->keep_path, t->path1, PATH_MAX - 1);
            entry->keep_path[PATH_MAX - 1] = '\0';
            strncpy(entry->dup_path, t->path2, PATH_MAX - 1);
            entry->dup_path[PATH_MAX - 1] = '\0';
            entry->file_size = t->file_size;

            shm->dup_count++;
            shm->wasted_bytes += (uint64_t)t->file_size;
        } else {
            shm->overflow = 1;
        }
    }
    /* Critical Section 종료 */

    sem_post(sem);
    return 0;
}
