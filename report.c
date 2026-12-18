#include "dupfinder.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void format_size(uint64_t bytes, char *out, size_t out_size) {
    const double KB = 1024.0;
    const double MB = 1024.0 * 1024.0;
    const double GB = 1024.0 * 1024.0 * 1024.0;

    if ((double)bytes >= GB) {
        snprintf(out, out_size, "%.2f GB", (double)bytes / GB);
    } else if ((double)bytes >= MB) {
        snprintf(out, out_size, "%.2f MB", (double)bytes / MB);
    } else if ((double)bytes >= KB) {
        snprintf(out, out_size, "%.2f KB", (double)bytes / KB);
    } else {
        snprintf(out, out_size, "%lu B", (unsigned long)bytes);
    }
}

int print_report_and_clean(const SharedData *shm, int auto_delete) {
    if (!shm) return -1;

    printf("\n=== Duplicate Files Report ===\n");
    if (shm->dup_count == 0) {
        printf("No duplicate files found.\n");
        return 0;
    }

    char size_str[64];
    uint32_t group_idx = 0;

    for (uint32_t i = 0; i < shm->dup_count; i++) {
        /* 동일한 keep_path를 가진 항목끼리 그룹화하여 출력 */
        int already_printed = 0;
        for (uint32_t prev = 0; prev < i; prev++) {
            if (strcmp(shm->entries[prev].keep_path, shm->entries[i].keep_path) == 0) {
                already_printed = 1;
                break;
            }
        }
        if (already_printed) continue;

        group_idx++;
        uint32_t file_cnt = 1;
        for (uint32_t j = i; j < shm->dup_count; j++) {
            if (strcmp(shm->entries[j].keep_path, shm->entries[i].keep_path) == 0) {
                file_cnt++;
            }
        }

        format_size((uint64_t)shm->entries[i].file_size, size_str, sizeof(size_str));
        printf("[Group %u] Size: %s (%u files)\n", group_idx, size_str, file_cnt);
        printf("  - [KEEP] %s\n", shm->entries[i].keep_path);

        for (uint32_t j = i; j < shm->dup_count; j++) {
            if (strcmp(shm->entries[j].keep_path, shm->entries[i].keep_path) == 0) {
                printf("  - [DUP ] %s\n", shm->entries[j].dup_path);
            }
        }
    }

    if (shm->overflow) {
        printf("[WARN] Maximum duplicate entry limit (%d) reached; some duplicates were omitted.\n",
               MAX_DUP_ENTRIES);
    }

    char wasted_str[64];
    format_size(shm->wasted_bytes, wasted_str, sizeof(wasted_str));
    printf("Total Wasted Space: %s (%u duplicate files)\n", wasted_str, shm->dup_count);

    int proceed = auto_delete;
    if (!proceed) {
        printf("Delete duplicate files and reclaim %s? [y/N]: ", wasted_str);
        fflush(stdout);

        char answer[32];
        if (fgets(answer, sizeof(answer), stdin) != NULL) {
            if (answer[0] == 'y' || answer[0] == 'Y') {
                proceed = 1;
            }
        }
    }

    if (!proceed) {
        printf("[INFO] Deletion canceled. No files were modified.\n");
        return 0;
    }

    uint32_t deleted_cnt = 0;
    uint64_t reclaimed_bytes = 0;

    for (uint32_t i = 0; i < shm->dup_count; i++) {
        if (g_stop_flag) {
            fprintf(stderr, "\n[WARN] Interrupted during deletion. Halting remaining removals.\n");
            break;
        }
        if (unlink(shm->entries[i].dup_path) == 0) {
            deleted_cnt++;
            reclaimed_bytes += (uint64_t)shm->entries[i].file_size;
        } else {
            fprintf(stderr, "[ERROR] Failed to unlink '%s': ", shm->entries[i].dup_path);
            perror("");
        }
    }

    char reclaimed_str[64];
    format_size(reclaimed_bytes, reclaimed_str, sizeof(reclaimed_str));
    printf("[INFO] Removed %u duplicate files. Reclaimed %s.\n", deleted_cnt, reclaimed_str);
    return 0;
}
