"""External integration checks. Usage: python tests/workflow.py build/drumdna [bundle]"""
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
from subprocess import run
import numpy as np
import mido
import wave
import time

rate = 48000
rng = np.random.default_rng(123)
t = np.arange(9600)/rate
kick = np.sin(2*np.pi*65*t)*np.exp(-28*t)
noise = rng.uniform(-1,1,len(t))
snare = (0.45*np.sin(2*np.pi*190*t)+0.48*noise)*np.exp(-30*t)
hat = np.diff(noise,prepend=0)*0.4*np.exp(-80*t)
stems = np.zeros((3,rate*8))
truth = []
for i in range(32):
    index = [0,2,1,2][i%4]
    start = rate//20+i*rate//4
    stems[index,start:start+len(t)] = [kick,snare,hat][index]
    truth.append((start,[36,38,42][index]))
with TemporaryDirectory() as d:
    root = Path(d)
    for backing in (False, True):
        src = root/'input.wav'
        dst = root/str(backing)
        signal = stems.sum(axis=0)*0.7
        if backing:
            signal += 0.1*np.sin(2*np.pi*330*np.arange(len(signal))/rate)
        with wave.open(str(src),'wb') as f:
            f.setparams((1,2,rate,0,'NONE','NONE'))
            f.writeframes((32767*signal).astype('<i2').tobytes())
        clock = time.perf_counter()
        run([sys.argv[1],src,dst],check=True)
        print('backing',backing,'seconds incl export',round(time.perf_counter()-clock,3))
        midi = mido.MidiFile(dst/'Drums.mid')
        detected = []
        sec = 0
        for event in midi:
            sec += event.time
            if event.type=='note_on':
                detected.append((round(sec*rate),event.note))
        errs = []
        print('notes',sorted(set(p for _,p in detected)))
        for key in (36,38,42):
            ref = [s for s,p in truth if p==key]
            est = [s for s,p in detected if p==key]
            count = len(est)
            tp = 0
            for s in ref:
                match = min(est,key=lambda x:abs(x-s),default=-rate)
                if abs(s-match)<rate*.02:
                    errs.append(abs(s-match)*1000/rate)
                    est.remove(match)
                    tp += 1
            print(key,'P/R/F1',tp/max(count,1),tp/len(ref),2*tp/(len(ref)+count))
        print('matched',len(errs),'MAE ms',np.mean(errs) if errs else None)
        if not backing:
            assert len(detected) == len(errs) == 32 and np.mean(errs)<3
        else:
            assert len(detected)<=33 and len(errs)==32 and np.mean(errs)<3
        with wave.open(str(dst/'Drums.wav')) as f:
            assert f.getnchannels()==2 and f.getsampwidth()==3 and f.getframerate()==rate
            assert f.getnframes()>rate*7
        run([sys.argv[1],dst/'Kit.drumdna',root/('copy'+str(backing))],check=True)
        for name in ['Drums.mid','Drums.wav']:
            assert (dst/name).read_bytes()==(root/('copy'+str(backing))/name).read_bytes()
if len(sys.argv)>2:
    import pedalboard
    v=pedalboard.load_plugin(str(Path(sys.argv[2]).resolve()))
    a=v([(bytes([144,36,127]),0.0)],duration=0.5,sample_rate=rate)
    assert a.shape==(2,24000) and np.isfinite(a).all() and np.max(abs(a))>0.01
    print('VST3 peak',np.max(abs(a)))
