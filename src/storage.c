#include "storage.h"
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int make_parents(const char *path)
{
    char *copy = strdup(path);
    if (!copy) return -1;
    for (char *p = copy + 1; *p; ++p) {
        if (*p != '/') continue;
        *p = '\0';
        if (mkdir(copy, 0775) != 0 && errno != EEXIST) {
            int e = errno; free(copy); errno = e; return -1;
        }
        *p = '/';
    }
    free(copy);
    return 0;
}

static int open_regular(const char *path, int flags)
{
    int fd = open(path, flags | O_NONBLOCK | O_NOFOLLOW, 0664);
    if (fd < 0) return -1;
    struct stat st;
    if (fstat(fd, &st) != 0) { int e = errno; close(fd); errno = e; return -1; }
    if (!S_ISREG(st.st_mode)) { close(fd); errno = EINVAL; return -1; }
    return fd;
}

int storage_prepare(const char *path)
{
    if (!path || !*path) { errno = EINVAL; return -1; }
    if (make_parents(path) != 0) return -1;
    int fd = open_regular(path, O_WRONLY | O_CREAT);
    if (fd < 0) return -1;
    if (ftruncate(fd, 0) != 0) { int e = errno; close(fd); errno = e; return -1; }
    return close(fd);
}

/* TSV text fields are sanitized so one record always occupies one line. */
static int field(FILE *out, const char *s)
{
    for (; *s; ++s)
        if (fputc(*s == '\t' || *s == '\n' || *s == '\r' ? ' ' : *s, out) == EOF)
            return -1;
    return 0;
}

static int format_record(FILE *out, const DataSet *d, const Family *f,
                         const Baby *b, int counter_id)
{
    if (fprintf(out, "%" PRIu64 "\t%" PRIu64 "\t%d\t", b->registration_id, f->ticket, counter_id) < 0 ||
        field(out, d->first_names.items[b->first_name_index]) != 0 ||
        fputc('\t', out) == EOF || field(out, d->last_names.items[f->last_name_index]) != 0 ||
        fprintf(out, "\t%c\t%04d-%02d-%02d\t%02d:%02d:%02d\t%09" PRIu32 "\t%09" PRIu32 "\t",
                b->gender, b->birth_date.year, b->birth_date.month, b->birth_date.day,
                b->birth_time.hour, b->birth_time.minute, b->birth_time.second,
                f->father_id, f->mother_id) < 0 || field(out, d->hospitals.items[f->hospital_index]) != 0 ||
        fputc('\n', out) == EOF) return -1;
    return 0;
}

int storage_append_family(const Config *c, const DataSet *d,
                          const IPCResources *ipc, const Family *f,
                          const Baby *babies, int counter_id)
{
    char *buffer = NULL;
    size_t length = 0;
    FILE *out = open_memstream(&buffer, &length);
    if (!out) return -1;
    int ok = 1;
    for (int i = 0; i < f->num_babies; ++i)
        if (format_record(out, d, f, &babies[i], counter_id) != 0) { ok = 0; break; }
    if (fclose(out) != 0) ok = 0;
    if (!ok) { free(buffer); return -1; }
    if (sem_lock(ipc, SEM_FILE) != 0) { free(buffer); return -1; }
    int result = -1;
    int fd = open_regular(c->output_file, O_WRONLY | O_APPEND);
    if (fd >= 0) {
        off_t start = lseek(fd, 0, SEEK_END);
        if (start >= 0) {
            size_t written = 0;
            while (written < length) {
                ssize_t n = write(fd, buffer + written, length - written);
                if (n < 0 && errno == EINTR) continue;
                if (n <= 0) { if (n == 0) errno = EIO; break; }
                written += (size_t)n;
            }
            if (written == length && fsync(fd) == 0) result = 0;
            else {
                int error = errno;
                /* Roll back partial writes while no other counter can append. */
                if (ftruncate(fd, start) != 0 || fsync(fd) != 0)
                    perror("registration output rollback failed");
                errno = error;
            }
        }
        int error = errno;
        if (close(fd) != 0 && result != 0) error = errno;
        errno = error;
    }
    int error = errno;
    if (sem_unlock(ipc, SEM_FILE) != 0) result = -1;
    else errno = error;
    free(buffer);
    return result;
}
