"""The manual's screens (web/manual/shots) from the emulator. From the repo root:
  printf 'static unsigned int fm1_ticks(void);' > build/pre.h
  cc -O1 -ffp-contract=off -w -include build/pre.h -Ibuild/gen -Ifirmware/src -Iweb/emu -o build/emu_shot tools/emu_shot.c -lm
  python3 tools/manual_shots/shoot.py tools/manual_shots/full.txt   (then b2.txt b3.txt b4.txt; some files are renamed after,
  see the git log). Tokens: T:SEQ tap, H:SEQ hold, R release, W:3 / K:3 white / black key tap, WD: BD: held, U up,
  E:K1,5 a knob, M:ms wait, SHOT:name; anything else goes to emu_shot as it is. labels.c prints every machine's knobs."""
import subprocess, sys, os, re
from PIL import Image
ROOT=os.path.abspath(os.path.join(os.path.dirname(__file__),'..','..')); S=os.path.join(ROOT,'build'); OUT=os.path.join(ROOT,'web','manual','shots')
WHITE=[0,2,4,6,7,9,11,12,14,16,18,19,21,23,24,26]; BLACK=[1,3,5,8,10,13,15,17,20,22,25]
B=dict(FX=0,SCL=1,ENV=2,LFO=3,EDIT=4,GLO=5,HOME=6,SAVE=7,ARP=8,SEQ=9,PLAY=10,REC=11,OCTm=12,OCTp=13)
ENC=dict(SELECT=0,ALGO=1,PRESETS=2,K1=3,K2=4,K3=5,K4=6)
def w(i): return WHITE[i-1]
def b(i): return BLACK[i-1]
def expand(tok):
    # mini language: T:SEQ tap, H:SEQ hold, R release, W:3 white key tap, K:5 black key tap, WD:3 white down, BD:2 black down, U up,
    # E:K1,5 encoder, M:ms, SHOT:name ; anything else passed raw
    if tok.startswith('T:'): return ['tap:%d'%B[tok[2:]]]
    if tok.startswith('H:'): return ['hold:%d'%B[tok[2:]]]
    if tok=='R': return ['rel']
    if tok.startswith('WD:'): return ['keyd:%d'%w(int(tok[3:]))]
    if tok.startswith('BD:'): return ['keyd:%d'%b(int(tok[3:]))]
    if tok=='U': return ['keyu']
    if tok.startswith('W:'): return ['key:%d'%w(int(tok[2:]))]
    if tok.startswith('K:'): return ['key:%d'%b(int(tok[2:]))]
    if tok.startswith('E:'): r,n=tok[2:].split(','); return ['encs:%d,%s,40'%(ENC[r],n)]
    if tok.startswith('M:'): return ['ms:'+tok[2:]]
    if tok.startswith('SHOT:'): return [S+'/'+tok[5:]+'.ppm']
    return [tok]
def run(seq):
    args=[S+'/emu_shot']
    for t in seq.split(): args+=expand(t)
    r=subprocess.run(args,capture_output=True,text=True,cwd=S); sys.stdout.write(r.stdout); sys.stderr.write(r.stderr[-500:])
    for t in seq.split():
        if t.startswith('SHOT:'):
            n=t[5:]; d=open(S+'/'+n+'.ppm','rb').read(); i=d.index(b'255\n')+4
            Image.frombytes('RGB',(240,240),d[i:i+172800]).save(OUT+'/'+n+'.png')
if __name__=='__main__': run(open(sys.argv[1]).read())
