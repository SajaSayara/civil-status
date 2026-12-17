"""End-to-end tests with real processes and temporary output files."""
import collections, csv, datetime, pathlib, re, signal, subprocess, tempfile, time
ROOT = pathlib.Path(__file__).resolve().parents[1]
BASE = (ROOT/'config.txt').read_text()

def run_case(label, overrides, expected, external=False):
    with tempfile.TemporaryDirectory(prefix='civil-integration-') as tmp:
        root=pathlib.Path(tmp); output=root/'nested'/'newly born.txt'
        settings=dict(NUM_COUNTERS=3, ARRIVAL_MODE='uniform', ARRIVAL_MIN=.05, ARRIVAL_MAX=.05,
                      BIRTHS_MODE='range', MIN_BABIES=2, MAX_BABIES=2, SERVICE_MIN=1, SERVICE_MAX=1,
                      REST_MIN=0, REST_MAX=0, MAX_WAITING_TIME=20, MAX_SIMULATION_TIME=8,
                      MAX_REGISTERED_BABIES=1000, MAX_UNHAPPY_FAMILIES=1000,
                      MAX_BABIES_PER_COUNTER=1000, OUTPUT_FILE=str(output))
        settings.update(GENERATE_INVALID_BIRTH_DATES=0,
                        BIRTH_GAP_MIN_SEC=60,
                        BIRTH_GAP_MAX_SEC=900)
        settings.update(overrides); text=BASE
        for key,value in settings.items():
            text,n=re.subn(rf'(?m)^{key}=.*$',f'{key}={value}',text); assert n==1,key
        conf=root/'config.txt'; conf.write_text(text)
        p=subprocess.Popen([str(ROOT/'civil_status_headless'),str(conf)],cwd=ROOT,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
        try:
            if external: time.sleep(1.2); p.send_signal(signal.SIGINT)
            log,_=p.communicate(timeout=18)
        except subprocess.TimeoutExpired:
            p.send_signal(signal.SIGINT); log,_=p.communicate(timeout=5); raise AssertionError(log)
        assert p.returncode==0 and 'Final invariant check: PASSED' in log,log
        assert f'Stop reason: {expected}' in log and 'IPC cleanup completed.' in log,log
        summary=log.split('FINAL SIMULATION SUMMARY')[1]
        def stat(key): return int(re.search(rf'(?m)^{key}: (\d+)$',summary).group(1))
        with output.open() as stream: rows=list(csv.reader(stream,delimiter='\t'))
        assert len(rows)==stat('Registered babies'),log
        assert len({r[0] for r in rows})==len(rows)
        grouped=collections.defaultdict(list); counts=collections.Counter()
        for r in rows:
            assert len(r)==11,r
            ident,ticket,counter,first,last,gender,dob,tob,father,mother,hospital=r
            assert int(ident)>0 and int(ticket)>0 and 1<=int(counter)<=int(settings['NUM_COUNTERS'])
            assert first and last and hospital and gender in ('M','F')
            assert 2026<=datetime.date.fromisoformat(dob).year<=2030
            datetime.time.fromisoformat(tob)
            assert len(father)==len(mother)==9 and father.isdigit() and mother.isdigit() and father!=mother
            grouped[ticket].append(r); counts[int(counter)]+=1
        for group in grouped.values():
            assert len(group)==int(settings['MIN_BABIES'])
            assert len({(r[2],r[4],r[8],r[9],r[10]) for r in group})==1
            timestamps = [datetime.datetime.fromisoformat(r[6]+'T'+r[7]) for r in group]
            for a, b in zip(timestamps, timestamps[1:]):
                gap = (b-a).total_seconds()
                assert int(settings['BIRTH_GAP_MIN_SEC']) <= gap <= int(settings['BIRTH_GAP_MAX_SEC']), gap
        assert len(grouped)==stat('Happy families') and stat('Waiting families')==0
        assert stat('Arrived families')==sum(stat(x) for x in ('Happy families','Unhappy families','Rejected families','Failed requests','Cancelled requests'))
        per_counter=re.findall(r'Counter (\d+)\nRegistered babies: (\d+)',summary)
        assert len(per_counter)==int(settings['NUM_COUNTERS']) and all(counts[int(k)]==int(v) for k,v in per_counter)
        if label=='concurrent twins': assert len(counts)>=2 and len(rows)>=4
        if label=='timeout overload': assert stat('Unhappy families')>=2
        if label=='rest interval': assert len(rows)==1,log
        print(f'[PASS] {label}: {len(rows)} records, {stat("Unhappy families")} unhappy, {stat("Cancelled requests")} cancelled')

if __name__=='__main__':
    run_case('concurrent twins',{'MAX_REGISTERED_BABIES':6},'Registered babies limit reached')
    run_case('timeout overload',{'NUM_COUNTERS':1,'MAX_WAITING_TIME':1,'MAX_UNHAPPY_FAMILIES':2,'SERVICE_MIN':3,'SERVICE_MAX':3},'Unhappy families limit reached')
    run_case('counter limit',{'NUM_COUNTERS':1,'MAX_BABIES_PER_COUNTER':2},'Counter registration limit reached')
    run_case('time limit',{'MAX_SIMULATION_TIME':1},'Simulation time limit reached')
    run_case('rest interval',{'NUM_COUNTERS':1,'MIN_BABIES':1,'MAX_BABIES':1,'REST_MIN':3,'REST_MAX':3,'MAX_SIMULATION_TIME':3},'Simulation time limit reached')
    run_case('external shutdown',{},'External shutdown requested',external=True)
