#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/wait.h>
#include <sys/msg.h>
#include "config.h"
#include "data.h"
#include "ipc.h"
#include "workers.h"
#include "supervisor.h"

static int valid_date(BirthDate d)
{
    static const int dim[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    int leap = (d.year%4==0 && d.year%100!=0) || d.year%400==0;
    if (d.month < 1 || d.month > 12 || d.day < 1) return 0;
    int m = dim[d.month-1] + (d.month==2 && leap);
    return d.day <= m;
}

int main(int argc, char *argv[])
{
    if (argc != 2) return 1;
    Config config; DataSet data; IPCResources ipc; size_t cap;
    if (load_config(argv[1], &config) || load_data(&config, &data)) return 1;

    // Make the test meaningful whatever the config says: fast arrivals and
    // 1..4 babies per family, so multiple births must show up.
    config.arrival_mode = ARRIVAL_POISSON;
    config.arrival_rate = 600;
    config.births_mode = BIRTHS_RANGE;
    config.min_babies = 1;
    config.max_babies = 4;
    if (calculate_family_capacity(&config, &cap) || ipc_init(&config, cap, &ipc)) return 1;
    supervisor_install_signals();

    pid_t pid = fork();
    if (pid == 0) {
        int r = run_generator(&config, &data, &ipc);
        ipc_detach(&ipc);
        _exit(r == 0 ? 0 : 1);
    }

    int seen = 0, bad = 0, invalid = 0, multi = 0, big = 0;
    uint64_t last = 0;
    time_t t0 = time(NULL);
    while (time(NULL) - t0 < 6) {
        RegistrationRequest r;
        if (ipc_receive_request(&ipc, &r, IPC_NOWAIT) != 0) { usleep(10000); continue; }
        seen++;
        if (r.ticket <= last) { printf("BAD order\n"); bad++; }
        last = r.ticket;
        sem_lock(&ipc, SEM_STATE);
        Family *f = &ipc_get_families(&ipc)[r.family_slot];
        Baby *b = ipc_get_babies(&ipc, r.family_slot);
        if (f->ticket != r.ticket || f->state != FAMILY_WAITING) { printf("BAD state\n"); bad++; }
        if (f->father_id < 100000000 || f->father_id > 999999999 ||
            f->mother_id < 100000000 || f->mother_id > 999999999) { printf("BAD id\n"); bad++; }
        if (f->num_babies > 1) multi++;
        if (f->num_babies > 3) big++;
        if (!valid_date(b[0].birth_date)) invalid++;
        for (int i = 0; i < f->num_babies; i++) {
            int male = b[i].first_name_index < data.male_count;
            if ((b[i].gender == 'M') != male || b[i].first_name_index >= data.first_names.count) { printf("BAD gender/name\n"); bad++; }
            if (memcmp(&b[i].birth_date, &b[0].birth_date, sizeof(BirthDate))) { printf("BAD sibling date\n"); bad++; }
            if (i > 0) {
                int prev = b[i-1].birth_time.hour*3600 + b[i-1].birth_time.minute*60 + b[i-1].birth_time.second;
                int cur  = b[i].birth_time.hour*3600 + b[i].birth_time.minute*60 + b[i].birth_time.second;
                if (cur < prev) { printf("BAD sibling time order\n"); bad++; }
            }
            if (b[i].birth_time.hour>23||b[i].birth_time.minute>59||b[i].birth_time.second>59) { printf("BAD time\n"); bad++; }
        }
        if (seen <= 6) {
            printf("#%llu %s | father %u mother %u | %s | %d/%d/%d\n",
                (unsigned long long)f->ticket, data.last_names.items[f->last_name_index],
                f->father_id, f->mother_id, data.hospitals.items[f->hospital_index],
                b[0].birth_date.day, b[0].birth_date.month, b[0].birth_date.year);
            for (int i = 0; i < f->num_babies; i++)
                printf("    %c %s %02d:%02d:%02d\n", b[i].gender,
                    data.first_names.items[b[i].first_name_index],
                    b[i].birth_time.hour, b[i].birth_time.minute, b[i].birth_time.second);
        }
        // mimic a counter: finish quickly so slots are recycled
        f->state = FAMILY_REGISTERED; ipc.shared->waiting_families--;
        sem_unlock(&ipc, SEM_STATE);
        ipc_release_family(&ipc, r.family_slot, r.ticket);
    }
    // stop
    sem_lock(&ipc, SEM_STATE); ipc.shared->running = 0; ipc.shared->stop_reason = STOP_EXTERNAL; sem_unlock(&ipc, SEM_STATE);
    int st; waitpid(pid, &st, 0);
    printf("\nfamilies=%d multi=%d (3+ babies: %d) invalid_dates=%d bad=%d generator_exit=%d\n",
           seen, multi, big, invalid, bad, WIFEXITED(st) ? WEXITSTATUS(st) : -1);
    if (seen < 20) { printf("FAIL: too few families generated\n"); bad++; }
    if (multi < 1) { printf("FAIL: no multiple birth was generated\n"); bad++; }
    ipc_cleanup(&ipc); free_data(&data); free_config(&config);
    return (bad == 0 && WIFEXITED(st) && WEXITSTATUS(st) == 0) ? 0 : 1;
}
