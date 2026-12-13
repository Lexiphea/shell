import os, sys, time, subprocess, json, statistics
pid=int(sys.argv[1])
def call(*args):
    return subprocess.check_output(['qs','ipc','--pid',str(pid),'call','drawers',*args],text=True).strip()
def snap():
    with open(f'/proc/{pid}/smaps_rollup') as f:
        data={a.split(':')[0]:int(a.split()[1]) for a in list(f)[1:]}
    return [data['Anonymous'],data['Private_Clean']+data['Private_Dirty'],data['Pss'],data['Rss'],data['Swap']]
def cpu():
    return time.clock_gettime_ns((~pid<<3)|2)
def record(name,t,c,samples):
    dt=time.monotonic()-t
    ms=(cpu()-c)/1e6
    print('RESULT',json.dumps(dict(build=os.environ['VERSION'],phase=name,seconds=round(dt,4),cpu_ms=round(ms,4),cpu_pct=round(ms/10/dt,6),**dict(zip(['anon','private','pss','rss','swap'],[round(statistics.median(x)/1024,2) for x in zip(*samples)])),samples_kib=samples)),flush=True)
def idle(phase):
    t,c=time.monotonic(),cpu()
    samples=[snap()]
    for k in range(1,7):
        time.sleep(max(0,t+k*5-time.monotonic()))
        samples.append(snap())
    record(phase,t,c,samples)
panels=['dashboard']*5+['sidebar','launcher']
def check(panel,expect):
    state=call('isOpen',panel)
    assert state==str(expect),(panel,expect,state)
for panel in sorted(set(panels)): check(panel,0)
time.sleep(8)
idle('fresh')
t,c=time.monotonic(),cpu()
opened=[]
for panel in panels:
    for state in (1,0):
        call('toggle',panel)
        time.sleep(.75 if state else .55)
        check(panel,state)
        if state: opened.append(snap())
record('activity',t,c,opened)
time.sleep(15)
idle('used')
for panel in sorted(set(panels)): check(panel,0)
print('PASSED',flush=True)
