#ifndef DUPFINDER_H
#define DUPFINDER_H

#define _POSIX_C_SOURCE 200809L

#include <limits.h>
#include <semaphore.h>
#include <signal.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

#define CHUNK_SIZE 4096
#define MAX_WORKERS 64
#define MAX_DUP_ENTRIES 4096

#define SHM_NAME "/dupfinder_shm_2022136010"
#define SEM_NAME "/dupfinder_sem_2022136010"

extern volatile sig_atomic_t g_stop_flag;

typedef struct {
    char target_dir[PATH_MAX];
    int num_workers;
    int auto_delete;
} Config;

typedef struct {
    char path[PATH_MAX];
    off_t size;
    ino_t ino;
    dev_t dev;
} FileInfo;

typedef struct {
    FileInfo *items;
    size_t count;
    size_t capacity;
} FileList;

typedef struct {
    off_t file_size;
    FileInfo *files;
    size_t count;
    size_t capacity;
} CandidateGroup;

typedef struct {
    char path1[PATH_MAX];
    char path2[PATH_MAX];
    off_t file_size;
} Task;

typedef struct {
    char keep_path[PATH_MAX];
    char dup_path[PATH_MAX];
    off_t file_size;
} DupEntry;

typedef struct {
    uint32_t dup_count;
    uint64_t wasted_bytes;
    int overflow;
    DupEntry entries[MAX_DUP_ENTRIES];
} SharedData;

/* cli.c */
int parse_arguments(int argc, char *argv[], Config *cfg);

/* scanner.c */
void init_file_list(FileList *list);
void free_file_list(FileList *list);
int scan_directory(const char *base_path, FileList *list);
int group_files_by_size(FileList *list, CandidateGroup **groups);
void free_candidate_groups(CandidateGroup *groups, int group_count);

/* comparator.c */
ssize_t read_all_bytes(int fd, void *buf, size_t count);
int compare_two_files(const char *p1, const char *p2);

/* worker.c */
int init_worker_pool(int num_workers, int pipe_fd[2], pid_t *pids);
void worker_main_loop(int read_fd, SharedData *shm, sem_t *sem);

/* ipc.c */
int init_ipc(SharedData **shm_out, sem_t **sem_out);
int record_duplicate_result(SharedData *shm, sem_t *sem, const Task *t);

/* report.c */
int print_report_and_clean(const SharedData *shm, int auto_delete);

/* signal.c */
void setup_signal_handlers(void);
void cleanup_resources(int pipe_fd, pid_t *pids, int count, SharedData *shm, sem_t *sem);

#endif
