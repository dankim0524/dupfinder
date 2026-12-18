#include "dupfinder.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static ssize_t write_all_bytes(int fd, const void *buf, size_t count) {
    size_t total_written = 0;
    const uint8_t *ptr = (const uint8_t *)buf;

    while (total_written < count) {
        if (g_stop_flag) {
            errno = EINTR;
            return -1;
        }
        ssize_t n = write(fd, ptr + total_written, count - total_written);
        if (n < 0) {
            if (errno == EINTR) {
                if (g_stop_flag) return -1;
                continue;
            }
            return -1;
        }
        total_written += (size_t)n;
    }
    return (ssize_t)total_written;
}

int main(int argc, char *argv[]) {
    Config cfg;
    if (parse_arguments(argc, argv, &cfg) != 0) {
        return EXIT_FAILURE;
    }

    setup_signal_handlers();

    printf("[INFO] Scanning directory: %s (Workers: %d)\n", cfg.target_dir, cfg.num_workers);

    FileList file_list;
    init_file_list(&file_list);

    if (scan_directory(cfg.target_dir, &file_list) != 0) {
        free_file_list(&file_list);
        if (g_stop_flag) {
            fprintf(stderr, "\n[WARN] SIGINT received. Cleanup completed. No files were modified. Exiting (code: 130).\n");
            return 130;
        }
        return EXIT_FAILURE;
    }

    CandidateGroup *groups = NULL;
    int group_count = group_files_by_size(&file_list, &groups);
    free_file_list(&file_list);

    if (group_count < 0) {
        fprintf(stderr, "[ERROR] Failed to group candidate files.\n");
        return EXIT_FAILURE;
    }

    /* 후보 쌍 개수 산출 (각 그룹 내 기준 파일 0번과 나머지 1..k-1번 쌍) */
    size_t total_pairs = 0;
    for (int i = 0; i < group_count; i++) {
        if (groups[i].count >= 2) {
            total_pairs += (groups[i].count - 1);
        }
    }

    printf("[INFO] Metadata filtering completed. Candidate pairs: %zu\n", total_pairs);

    if (total_pairs == 0) {
        free_candidate_groups(groups, group_count);
        printf("\n=== Duplicate Files Report ===\n");
        printf("No duplicate files found.\n");
        return 0;
    }

    SharedData *shm = NULL;
    sem_t *sem = NULL;
    if (init_ipc(&shm, &sem) != 0) {
        free_candidate_groups(groups, group_count);
        return EXIT_FAILURE;
    }

    int pipe_fd[2] = {-1, -1};
    pid_t pids[MAX_WORKERS];
    int pool_res = init_worker_pool(cfg.num_workers, pipe_fd, pids);

    if (pool_res < 0) {
        free_candidate_groups(groups, group_count);
        cleanup_resources(-1, NULL, 0, shm, sem);
        return EXIT_FAILURE;
    }

    if (pool_res == 0) {
        /* 자식 Worker 프로세스 영역 */
        free_candidate_groups(groups, group_count);
        worker_main_loop(pipe_fd[0], shm, sem);
        /* worker_main_loop 내부에서 _exit() 호출 */
    }

    /* 부모 Master 프로세스 영역: 후보 파일 쌍을 Task 패킷으로 파이프 분배 */
    for (int i = 0; i < group_count && !g_stop_flag; i++) {
        for (size_t j = 1; j < groups[i].count && !g_stop_flag; j++) {
            Task task;
            memset(&task, 0, sizeof(Task));
            strncpy(task.path1, groups[i].files[0].path, PATH_MAX - 1);
            strncpy(task.path2, groups[i].files[j].path, PATH_MAX - 1);
            task.file_size = groups[i].file_size;

            if (write_all_bytes(pipe_fd[1], &task, sizeof(Task)) < 0) {
                break;
            }
        }
    }

    free_candidate_groups(groups, group_count);

    /* 쓰기 파이프를 닫아 Worker들에게 작업 완료(EOF) 전달 */
    close(pipe_fd[1]);
    pipe_fd[1] = -1;

    if (g_stop_flag) {
        fprintf(stderr, "\n[WARN] SIGINT received. Initiating graceful shutdown...\n");
        fprintf(stderr, "[INFO] Terminating %d worker processes and closing IPC resources...\n", cfg.num_workers);
        cleanup_resources(-1, pids, cfg.num_workers, shm, sem);
        fprintf(stderr, "[INFO] Cleanup completed. No files were modified. Exiting (code: 130).\n");
        return 130;
    }

    /* 모든 Worker가 비교를 마치고 종료할 때까지 대기 */
    cleanup_resources(-1, pids, cfg.num_workers, NULL, NULL);

    if (g_stop_flag) {
        fprintf(stderr, "\n[WARN] SIGINT received. Cleanup completed. No files were modified. Exiting (code: 130).\n");
        cleanup_resources(-1, NULL, 0, shm, sem);
        return 130;
    }

    print_report_and_clean(shm, cfg.auto_delete);
    cleanup_resources(-1, NULL, 0, shm, sem);

    return g_stop_flag ? 130 : 0;
}
