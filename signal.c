#include "dupfinder.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

volatile sig_atomic_t g_stop_flag = 0;

static void sigint_handler(int signum) {
    (void)signum;
    g_stop_flag = 1;
}

void setup_signal_handlers(void) {
    struct sigaction sa;
    sigemptyset(&sa.sa_mask);
    sa.sa_handler = sigint_handler;
    /* SA_RESTART 미설정: 블로킹 read/write/sem_wait가 EINTR로 즉시 깨어나도록 보장 */
    sa.sa_flags = 0;

    if (sigaction(SIGINT, &sa, NULL) != 0) {
        perror("[ERROR] sigaction(SIGINT)");
        exit(EXIT_FAILURE);
    }

    if (sigaction(SIGTERM, &sa, NULL) != 0) {
        perror("[ERROR] sigaction(SIGTERM)");
        exit(EXIT_FAILURE);
    }

    /* 파이프 쓰기 중 워커 비정상 종료 시 SIGPIPE로 마스터가 죽지 않도록 무시 */
    struct sigaction sa_pipe;
    sigemptyset(&sa_pipe.sa_mask);
    sa_pipe.sa_handler = SIG_IGN;
    sa_pipe.sa_flags = 0;
    if (sigaction(SIGPIPE, &sa_pipe, NULL) != 0) {
        perror("[ERROR] sigaction(SIGPIPE)");
        exit(EXIT_FAILURE);
    }
}

void cleanup_resources(int pipe_fd, pid_t *pids, int count, SharedData *shm, sem_t *sem) {
    static int cleaned = 0;
    if (cleaned) return;
    cleaned = 1;

    if (pipe_fd >= 0) {
        close(pipe_fd);
    }

    if (pids && count > 0) {
        if (g_stop_flag) {
            for (int i = 0; i < count; i++) {
                if (pids[i] > 0) {
                    kill(pids[i], SIGTERM);
                }
            }
        }
        for (int i = 0; i < count; i++) {
            if (pids[i] > 0) {
                while (waitpid(pids[i], NULL, 0) < 0) {
                    if (errno == EINTR) continue;
                    break;
                }
                pids[i] = -1;
            }
        }
    }

    if (sem && sem != SEM_FAILED) {
        sem_close(sem);
    }
    sem_unlink(SEM_NAME);

    if (shm && shm != MAP_FAILED) {
        munmap(shm, sizeof(SharedData));
    }
    shm_unlink(SHM_NAME);
}
