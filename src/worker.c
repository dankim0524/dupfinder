#include "dupfinder.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

void worker_main_loop(int read_fd, SharedData *shm, sem_t *sem) {
    Task task;

    while (!g_stop_flag) {
        ssize_t r = read_all_bytes(read_fd, &task, sizeof(Task));
        if (r == 0) {
            break; /* Master가 쓰기 파이프를 닫음 (정상 EOF) */
        }
        if (r < 0) {
            break; /* EINTR(g_stop_flag) 또는 읽기 오류 */
        }
        if ((size_t)r < sizeof(Task)) {
            fprintf(stderr, "[WARN] Worker received truncated task packet.\n");
            break;
        }

        int cmp = compare_two_files(task.path1, task.path2);
        if (cmp == 1) {
            record_duplicate_result(shm, sem, &task);
        }
    }

    close(read_fd);
    if (sem && sem != SEM_FAILED) {
        sem_close(sem);
    }
    if (shm && shm != MAP_FAILED) {
        munmap(shm, sizeof(SharedData));
    }
    _exit(g_stop_flag ? 130 : 0);
}

int init_worker_pool(int num_workers, int pipe_fd[2], pid_t *pids) {
    if (num_workers <= 0 || !pipe_fd || !pids) return -1;

    if (pipe(pipe_fd) != 0) {
        perror("[ERROR] pipe");
        return -1;
    }

    for (int i = 0; i < num_workers; i++) {
        pids[i] = -1;
    }

    for (int i = 0; i < num_workers; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("[ERROR] fork");
            close(pipe_fd[0]);
            close(pipe_fd[1]);
            for (int j = 0; j < i; j++) {
                if (pids[j] > 0) {
                    kill(pids[j], SIGTERM);
                    waitpid(pids[j], NULL, 0);
                    pids[j] = -1;
                }
            }
            return -1;
        }

        if (pid == 0) {
            /* 자식 프로세스는 쓰기 끝 FD를 즉시 닫음 */
            close(pipe_fd[1]);
            return 0; /* 호출자(main)가 자식임을 구분하고 worker_main_loop 진입 */
        }

        pids[i] = pid;
    }

    /* 부모 프로세스는 읽기 끝 FD를 즉시 닫음 */
    close(pipe_fd[0]);
    pipe_fd[0] = -1;
    return 1; /* 부모 프로세스 반환 */
}
