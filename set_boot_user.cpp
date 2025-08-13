
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <sys/stat.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <log/log.h>

#define USERLIST_PATH "/data/system/users/userlist.xml"
#define MAX_RETRIES 3
#define RETRY_DELAY_US 200000 // 200ms

bool verifyFilePermissions(const char* path) {
    struct stat st;
    if (stat(path, &st) < 0) {
        ALOGE("Failed to stat file %s: %s", path, strerror(errno));
        return false;
    }

    // Check if we have write permissions
    if ((st.st_mode & S_IWUSR) == 0) {
        ALOGE("File %s is not writable by owner", path);
        return false;
    }

    // Check if we can access the parent directory
    char parent_dir[PATH_MAX];
    strncpy(parent_dir, path, PATH_MAX);
    char* last_slash = strrchr(parent_dir, '/');
    if (last_slash) {
        *last_slash = '\0';
        if (access(parent_dir, W_OK) < 0) {
            ALOGE("No write access to parent directory %s: %s", parent_dir, strerror(errno));
            return false;
        }
    }

    return true;
}

bool setBootUser(int userId) {
    ALOGI("Starting boot user modification for user %d", userId);

    // Verify file permissions first
    if (!verifyFilePermissions(USERLIST_PATH)) {
        ALOGE("Permission verification failed for %s", USERLIST_PATH);
        return false;
    }

    // 1. Open file with retry logic
    int fd = -1;
    int retries = 0;
    while (retries < MAX_RETRIES && fd < 0) {
        fd = open(USERLIST_PATH, O_RDWR | O_CLOEXEC);
        if (fd < 0) {
            ALOGW("Attempt %d: Failed to open %s: %s", retries + 1, USERLIST_PATH, strerror(errno));
            if (errno == EACCES) {
                ALOGE("Access denied - check SELinux policies and file ownership");
                break; // No point retrying if permission denied
            }
            usleep(RETRY_DELAY_US);
            retries++;
        }
    }

    if (fd < 0) {
        ALOGE("Failed to open %s after %d attempts: %s", USERLIST_PATH, MAX_RETRIES, strerror(errno));
        return false;
    }

    // 2. Get file size
    struct stat st;
    if (fstat(fd, &st) < 0) {
        ALOGE("Failed to stat file: %s", strerror(errno));
        close(fd);
        return false;
    }
    ALOGI("File size: %lld bytes", (long long)st.st_size);

    // 3. Memory map with write permissions
    char* addr = (char*)mmap(NULL, st.st_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (addr == MAP_FAILED) {
        ALOGE("mmap failed: %s", strerror(errno));
        return false;
    }

    // 4. Find and replace boot_user
    const char* target = "boot_user=\"";
    const size_t target_len = strlen(target);
    bool found = false;

    for (size_t i = 0; i < st.st_size - target_len; i++) {
        if (memcmp(addr + i, target, target_len) == 0) {
            ALOGI("Found boot_user at offset %zu", i);

            size_t value_pos = i + target_len;
            size_t end_pos = value_pos;
            while (end_pos < st.st_size && addr[end_pos] != '"') end_pos++;

            char new_value[12];
            snprintf(new_value, sizeof(new_value), "%d", userId);
            size_t new_len = strlen(new_value);

            if (end_pos - value_pos >= new_len) {
                ALOGI("Replacing value with %d (length %zu)", userId, new_len);
                memcpy(addr + value_pos, new_value, new_len);
                found = true;
                break;
            } else {
                ALOGE("New value too long (available=%zu, needed=%zu)", 
                     end_pos - value_pos, new_len);
            }
        }
    }

    // 5. Cleanup
    if (msync(addr, st.st_size, MS_SYNC) < 0) {
        ALOGE("Failed to sync changes: %s", strerror(errno));
    }
    munmap(addr, st.st_size);

    if (!found) {
        ALOGE("boot_user attribute not found in file");
        return false;
    }

    ALOGI("Successfully updated boot user to %d", userId);
    return true;
}

int main(int argc, char** argv) {
    if (argc != 2) {
        ALOGE("Usage: %s <userId>", argv[0]);
        return 1;
    }

    int userId = atoi(argv[1]);
    ALOGI("Starting execution for user ID: %d", userId);

    return setBootUser(userId) ? 0 : 1;
}

