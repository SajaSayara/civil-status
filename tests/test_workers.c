#include "generator.h"
#include "validation.h"
#include "registration.h"
#include "storage.h"
#include "supervisor.h"
#include "worker_utils.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
int main(int argc, char **argv) {
    assert(argc == 2);
    Config c = {0}; DataSet d = {0}; IPCResources ipc;
    assert(load_config(argv[1], &c) == 0 && load_data(&c, &d) == 0);
    c.generate_invalid_birth_dates = 0;
    worker_seed_random();
    Config sample = c;
    sample.arrival_mode = ARRIVAL_UNIFORM; sample.arrival_min = .2; sample.arrival_max = .5;
    sample.births_mode = BIRTHS_RANGE; sample.min_babies = 1; sample.max_babies = 4;
    for (int i=0; i<1000; i++) {
        double delay = generate_arrival_delay(&sample); int count = generate_baby_count(&sample);
        Family f = {0}; Baby b[4] = {0};
        assert(delay >= .2 && delay <= .5 && count >= 1 && count <= 4);
        generate_family_data(&sample,&d,&f,b,count);
        assert(validate_family(&sample,&d,&f,b,4));
        b[0].birth_date.day = 0; assert(!validate_family(&sample,&d,&f,b,4));
    }
    sample.generate_invalid_birth_dates = 1;
    int valid_dates = 0, invalid_dates = 0;

    for (int i = 0; i < 1000; ++i) {
        Family f = {0};
        Baby b[4] = {0};

        generate_family_data(&sample, &d, &f, b, 2);

        if (validate_family(&sample, &d, &f, b, 4))
            valid_dates++;
        else
            invalid_dates++;
    }

    assert(valid_dates > 0 && invalid_dates > 0);

    printf("[PASS] Random date validation: %d valid, %d invalid\n",
           valid_dates, invalid_dates);

    sample.generate_invalid_birth_dates = 0;

    double weights[] = {0,100,0}; sample.births_mode = BIRTHS_WEIGHTED;
    sample.births_weights = weights; sample.births_weights_count = 3;
    for (int i=0;i<100;i++) assert(generate_baby_count(&sample)==2);
    sample.arrival_mode = ARRIVAL_POISSON; sample.arrival_rate = 30; double sum=0;
    for (int i=0;i<10000;i++) sum += generate_arrival_delay(&sample);
    assert(sum/10000 > 1.8 && sum/10000 < 2.2);
    assert(days_in_month(2,2028)==29 && days_in_month(2,2027)==28);
    puts("[PASS] arrival distributions, baby counts, data generation, calendar validation");
    c.births_mode=BIRTHS_RANGE; c.min_babies=c.max_babies=2; c.service_min=c.service_max=1;
    char path[]="/tmp/civil-workers-XXXXXX"; int fd=mkstemp(path); assert(fd>=0); close(fd);
    char *original=c.output_file; c.output_file=path;
    assert(storage_prepare(path)==0 && ipc_init(&c,8,&ipc)==0);
    for(int attempt=0;attempt<4;attempt++) {
        size_t slot; uint64_t ticket; assert(ipc_reserve_family(&ipc,&slot,&ticket)==0);
        Family *f=&ipc_get_families(&ipc)[slot]; Baby *b=ipc_get_babies(&ipc,slot);
        generate_family_data(&c,&d,f,b,2);
        if(attempt==0) b[0].birth_date.day=0;
        assert(ipc_publish_family(&ipc,slot,ticket)==0);
        RegistrationRequest r={.ticket=ticket,.family_slot=slot}, got;
        assert(ipc_send_request_safe(&ipc,&r)==0);
        assert(ipc_receive_request_safe(&ipc,&got)==0 && got.ticket==ticket);
        if(attempt==1) {
            f->arrival_time.tv_sec-=c.max_waiting_time+1;
            assert(ipc_claim_family(&ipc,&got,0,c.max_waiting_time)==0);
            assert(ipc_claim_family(&ipc,&got,0,c.max_waiting_time)==0);
            assert(ipc.shared->unhappy_families==1); continue;
        }
        assert(ipc_claim_family(&ipc,&got,0,c.max_waiting_time)==1);
        if(attempt==3) assert(supervisor_request_stop(&ipc,STOP_EXTERNAL)==0);
        assert(register_family(&c,&d,&ipc,&got,0)==0 && f->state==FAMILY_FREE);
        if(attempt!=3) ipc.shared->counters[0].state=COUNTER_IDLE;
    }
    assert(ipc.shared->registered_babies==2 && ipc.shared->happy_families==1);
    assert(ipc.shared->rejected_families==1 && ipc.shared->cancelled_requests==1);
    assert(ipc.shared->unhappy_families==1 && ipc.shared->waiting_families==0);
    assert(ipc_check_invariants(&ipc)==0);
    FILE *fp=fopen(path,"r"); assert(fp); char *line=NULL; size_t cap=0; int lines=0;
    while(getline(&line,&cap,fp)>=0) lines++;
    assert(lines==2); free(line); fclose(fp);
    puts("[PASS] invalid data, expired request, twins, shutdown cancellation, file totals");
    ipc_cleanup(&ipc);
    assert(ipc_init(&c,8,&ipc)==0);
    size_t slot; uint64_t ticket;
    assert(ipc_reserve_family(&ipc,&slot,&ticket)==0);
    generate_family_data(&c,&d,&ipc_get_families(&ipc)[slot],ipc_get_babies(&ipc,slot),2);
    assert(ipc_publish_family(&ipc,slot,ticket)==0);
    RegistrationRequest r={.ticket=ticket,.family_slot=slot};
    assert(ipc_claim_family(&ipc,&r,0,c.max_waiting_time)==1);
    c.output_file="/dev/null"; /* Nonregular output must fail without counting babies. */
    assert(register_family(&c,&d,&ipc,&r,0)==-1);
    assert(ipc.shared->registered_babies==0 && ipc.shared->failed_requests==1);
    assert(ipc_check_invariants(&ipc)==0);
    assert(supervisor_request_stop(&ipc,STOP_ERROR)==0);
    assert(ipc_finalize_families(&ipc)==0);
    puts("[PASS] storage failure does not count unpersisted babies");
    ipc_cleanup(&ipc); unlink(path); c.output_file=original; free_data(&d); free_config(&c); return 0;
}
