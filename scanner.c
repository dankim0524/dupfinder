#include "dupfinder.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

void init_file_list(FileList *list) {
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

void free_file_list(FileList *list) {
    if (!list) return;
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

static int append_file_info(FileList *list, const FileInfo *info) {
    if (list->count >= list->capacity) {
        size_t new_cap = (list->capacity == 0) ? 256 : list->capacity * 2;
        FileInfo *tmp = realloc(list->items, new_cap * sizeof(FileInfo));
        if (!tmp) return -1;
        list->items = tmp;
        list->capacity = new_cap;
    }
    list->items[list->count++] = *info;
    return 0;
}

int scan_directory(const char *base_path, FileList *list) {
    if (g_stop_flag) return -1;

    DIR *dir = opendir(base_path);
    if (!dir) {
        if (errno == EACCES || errno == EPERM) {
            fprintf(stderr, "[WARN] Permission denied: %s (skipping)\n", base_path);
            return 0;
        }
        if (errno == EINTR && g_stop_flag) {
            return -1;
        }
        fprintf(stderr, "[WARN] Failed to open directory '%s': %s (skipping)\n", base_path, strerror(errno));
        return 0;
    }

    struct dirent *entry;
    char full_path[PATH_MAX];

    while (!g_stop_flag) {
        errno = 0;
        entry = readdir(dir);
        if (!entry) {
            if (errno == EINTR && !g_stop_flag) continue;
            break;
        }

        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        size_t base_len = strlen(base_path);
        int written;
        if (base_len > 0 && base_path[base_len - 1] == '/') {
            written = snprintf(full_path, sizeof(full_path), "%s%s", base_path, entry->d_name);
        } else {
            written = snprintf(full_path, sizeof(full_path), "%s/%s", base_path, entry->d_name);
        }

        if (written < 0 || (size_t)written >= sizeof(full_path)) {
            fprintf(stderr, "[WARN] Path too long, skipping: %s/%s\n", base_path, entry->d_name);
            continue;
        }

        struct stat st;
        if (lstat(full_path, &st) != 0) {
            if (errno == EACCES || errno == EPERM) {
                fprintf(stderr, "[WARN] Permission denied: %s (skipping)\n", full_path);
            }
            continue;
        }

        /* 심볼릭 링크는 무한 루프 및 중복 집계 방지를 위해 제외 */
        if (S_ISLNK(st.st_mode)) {
            continue;
        }

        if (S_ISDIR(st.st_mode)) {
            if (scan_directory(full_path, list) < 0 && g_stop_flag) {
                closedir(dir);
                return -1;
            }
        } else if (S_ISREG(st.st_mode)) {
            /* 0바이트 빈 파일 제외 (명세서 REQ-002 예외 처리 반영) */
            if (st.st_size <= 0) {
                continue;
            }
            FileInfo info;
            strncpy(info.path, full_path, PATH_MAX - 1);
            info.path[PATH_MAX - 1] = '\0';
            info.size = st.st_size;
            info.ino = st.st_ino;
            info.dev = st.st_dev;

            if (append_file_info(list, &info) != 0) {
                fprintf(stderr, "[ERROR] Memory allocation failed during directory scan.\n");
                closedir(dir);
                return -1;
            }
        }
    }

    closedir(dir);
    return g_stop_flag ? -1 : 0;
}

static int compare_file_info(const void *a, const void *b) {
    const FileInfo *fa = (const FileInfo *)a;
    const FileInfo *fb = (const FileInfo *)b;
    if (fa->size < fb->size) return -1;
    if (fa->size > fb->size) return 1;
    return strcmp(fa->path, fb->path);
}

void free_candidate_groups(CandidateGroup *groups, int group_count) {
    if (!groups) return;
    for (int i = 0; i < group_count; i++) {
        free(groups[i].files);
    }
    free(groups);
}

int group_files_by_size(FileList *list, CandidateGroup **groups) {
    if (!list || !groups) return -1;
    *groups = NULL;

    if (list->count < 2) {
        return 0;
    }

    qsort(list->items, list->count, sizeof(FileInfo), compare_file_info);

    CandidateGroup *grp_arr = NULL;
    int grp_count = 0;
    int grp_cap = 0;

    size_t i = 0;
    while (i < list->count) {
        size_t j = i + 1;
        while (j < list->count && list->items[j].size == list->items[i].size) {
            j++;
        }

        if (j - i >= 2) {
            CandidateGroup grp;
            grp.file_size = list->items[i].size;
            grp.files = malloc((j - i) * sizeof(FileInfo));
            if (!grp.files) {
                free_candidate_groups(grp_arr, grp_count);
                return -1;
            }
            grp.count = 0;
            grp.capacity = j - i;

            for (size_t k = i; k < j; k++) {
                /* 동일 (st_dev, st_ino) 하드링크 제외 */
                int is_hardlink = 0;
                for (size_t m = 0; m < grp.count; m++) {
                    if (grp.files[m].dev == list->items[k].dev &&
                        grp.files[m].ino == list->items[k].ino) {
                        is_hardlink = 1;
                        break;
                    }
                }
                if (!is_hardlink) {
                    grp.files[grp.count++] = list->items[k];
                }
            }

            if (grp.count >= 2) {
                if (grp_count >= grp_cap) {
                    int new_cap = (grp_cap == 0) ? 64 : grp_cap * 2;
                    CandidateGroup *tmp = realloc(grp_arr, (size_t)new_cap * sizeof(CandidateGroup));
                    if (!tmp) {
                        free(grp.files);
                        free_candidate_groups(grp_arr, grp_count);
                        return -1;
                    }
                    grp_arr = tmp;
                    grp_cap = new_cap;
                }
                grp_arr[grp_count++] = grp;
            } else {
                free(grp.files);
            }
        }
        i = j;
    }

    *groups = grp_arr;
    return grp_count;
}
