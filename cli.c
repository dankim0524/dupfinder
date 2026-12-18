#include "dupfinder.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int parse_arguments(int argc, char *argv[], Config *cfg) {
    if (!cfg) return -1;

    memset(cfg, 0, sizeof(Config));
    cfg->num_workers = 4;
    cfg->auto_delete = 0;

    int opt;
    int d_provided = 0;

    while ((opt = getopt(argc, argv, "d:w:fh")) != -1) {
        switch (opt) {
            case 'd':
                if (strlen(optarg) >= PATH_MAX) {
                    fprintf(stderr, "[ERROR] Directory path exceeds PATH_MAX.\n");
                    return -1;
                }
                strncpy(cfg->target_dir, optarg, PATH_MAX - 1);
                cfg->target_dir[PATH_MAX - 1] = '\0';
                d_provided = 1;
                break;
            case 'w': {
                char *endptr = NULL;
                errno = 0;
                long val = strtol(optarg, &endptr, 10);
                if (errno != 0 || *endptr != '\0' || val <= 0 || val > MAX_WORKERS) {
                    fprintf(stderr, "[ERROR] Invalid worker count (-w): must be 1..%d\n", MAX_WORKERS);
                    return -1;
                }
                cfg->num_workers = (int)val;
                break;
            }
            case 'f':
                cfg->auto_delete = 1;
                break;
            case 'h':
            default:
                fprintf(stderr, "Usage: %s -d <directory> [-w <workers>] [-f]\n", argv[0]);
                return -1;
        }
    }

    if (!d_provided) {
        fprintf(stderr, "[ERROR] Target directory (-d) is required.\n");
        fprintf(stderr, "Usage: %s -d <directory> [-w <workers>] [-f]\n", argv[0]);
        return -1;
    }

    if (access(cfg->target_dir, R_OK | X_OK) != 0) {
        fprintf(stderr, "[ERROR] Cannot access directory '%s': %s\n", cfg->target_dir, strerror(errno));
        return -1;
    }

    struct stat st;
    if (stat(cfg->target_dir, &st) != 0 || !S_ISDIR(st.st_mode)) {
        fprintf(stderr, "[ERROR] '%s' is not a valid directory.\n", cfg->target_dir);
        return -1;
    }

    return 0;
}
