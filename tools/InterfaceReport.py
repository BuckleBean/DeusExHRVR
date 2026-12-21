"""Read automatic interface captures locally. Python InterfaceReport.py FOLDER GAME_PID [--out DIR].
Without --out this prints counts only. The PNG and CSV exports may contain in-game text.
"""
import argparse
import csv
from pathlib import Path
import struct
import zlib
from collections import Counter

HEADER=struct.Struct('<32I')
EVENT=struct.Struct('<52I')
MAX=12288
BASE=HEADER.size+EVENT.size*MAX
POINTS=320
NAMES=('op count instances kind eye scene pass flags shader high ps vs rt0 rt1 rt2 rt3 rt4 rt5 rt6 rt7 '
       'depth sub format size test stencil front back blend coverage t0 t1 t2 t3 t4 t5 t6 t7 vp extent '
       'clip clipEnd before after primitive movie transform decision minDepth maxDepth light projection').split()
OPS=dict(zip([12,13,20,21,38,39,40,41,42,46,47,48,50,51,52,53,54,57,58],
             'indexed draw indexedInstanced instanced auto indexedIndirect indirect dispatch dispatchIndirect '
             'region copy update clearColor clearUint clearFloat clearDepth mips resolve commandList'.split()))
KINDS='other scene hand body board monitor panel notice light shadow finish'.split()
DEPTH='overlay applied noPlayer wrongProjection nativeState noColor wrongSurface wrongViewport unavailable noPlane'.split()

def image(path,w,h,rgba,linear=False):
    if len(rgba)!=w*h*4:raise ValueError('Invalid image size')
    def chunk(name,body):
        return struct.pack('>I',len(body))+name+body+struct.pack('>I',zlib.crc32(name+body))
    pixels=bytearray(rgba)
    if linear:
        table=bytes(round(255*(12.92*f if f<=.0031308 else 1.055*f**(1/2.4)-.055)) for f in (i/255 for i in range(256)))
        pixels=pixels.translate(table)
    # The runtime uses an opaque environment. Preserve raw alpha in the .bin.
    pixels[3::4]=b'\xff'*(w*h)
    data=b''.join(b'\0'+pixels[i:i+w*4] for i in range(0,len(pixels),w*4))
    path.write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>2I5B',w,h,8,6,0,0,0))+
                     chunk(b'IDAT',zlib.compress(data,3))+chunk(b'IEND',b''))

def read(file):
    raw=file.read_bytes()
    if len(raw)<128:raise ValueError(f'{file.name}: short header')
    h=HEADER.unpack_from(raw)
    if h[0]!=0x31434649 or h[5]!=len(raw):raise ValueError(f'{file.name}: version or length')
    return h,raw

def strip(raw,n,light):
    if not 1<=n<=768:raise ValueError('invalid strip')
    data=raw[BASE+(n-1)*POINTS*4:BASE+n*POINTS*4]
    if not light:return data
    return bytes(c for (v,) in struct.iter_unpack('<I',data) for c in ((v>>2)&255,(v>>12)&255,(v>>22)&255,255))

def events(h,raw):
    if h[13]>MAX or len(raw)!=BASE+768*POINTS*4:raise ValueError('draw layout')
    for i in range(h[13]):
        row=dict(zip(NAMES,EVENT.unpack_from(raw,128+i*EVENT.size)))
        row['order']=i+1
        row['resource']=row['movie']>>2
        row['effect']=f"{row['high']:08x}{row['shader']:08x}"
        row['operation']=OPS.get(row['op'],'unknown')
        row['category']=KINDS[row['kind']] if row['kind']<len(KINDS) else 'unknown'
        if row['op']<=40 and row['flags']&4:
            row['category']='newspaper' if h[7]&512 else 'reader'
        row['change']=row['darker']=''
        a,b=row['before'],row['after']
        if h[17]==1 and a and b:
            before=strip(raw,a,row['light'])
            after=strip(raw,b,row['light'])
            row['change']=sum(before[k:k+3]!=after[k:k+3] for k in range(0,POINTS*4,4))
            row['darker']=sum(sum(before[k:k+3])-sum(after[k:k+3])>48 for k in range(0,POINTS*4,4))
        yield row

def report(folder,pid,out=None):
    if out:out.mkdir(parents=True,exist_ok=True)
    planned={};received=set();seen=set()
    for file in sorted(folder.glob(f'DeusExHRVR-interface-{pid}-*.bin')):
        h,raw=read(file)
        if h[1]!=pid:raise ValueError('PID mismatch')
        key=(h[2],h[3])
        name=f'{pid}-{h[2]}-{h[3]:02d}'
        if '-time-' in file.name:
            if h[7]>2048:raise ValueError('timeline size')
            changes=[struct.unpack_from('<10I',raw,128+i*40) for i in range(h[7])]
            print(f'Timeline {len(changes)} changes, hooks {h[6]:05x}/7ffff, dropped {h[8]}, unavailable slots {h[9]}')
            for frame,t,flags,pages,boards,mode,tracking,tag,ticket,reason in changes:
                if ticket:planned[(frame,ticket)]=tracking
            if out:
                with (out/f'{pid}-timeline.csv').open('w',newline='') as f:
                    writer=csv.writer(f)
                    writer.writerow('frame tick flags pages boardCalls modeMask tracking tag ticket nextReason'.split())
                    writer.writerows(changes)
        elif '-draw-' in file.name:
            seen.add(key)
            draws=list(events(h,raw))
            count=Counter(r['category'] for r in draws if r['op']<=40)
            print(name,'reason',h[6],'flags/pages',h[20:22],'at',h[11],'ms, events',len(draws),
                  'lost/contended',h[14],h[19],'strips/light/skipped/status',h[15],h[26],h[16],h[17],
                  'darkened rows',sum(bool(r['darker']) for r in draws),dict(count))
            if h[7]&64:
                kind='newspaper' if h[7]&512 else 'reader'
                for eye in (1,2):
                    pages=[r for r in draws if r['category']==kind and r['eye']==eye]
                    outcome=Counter(DEPTH[r['decision']] if r['decision']<len(DEPTH) else 'unknown'
                                    for r in pages if r['blend']&7)
                    print(' ',kind,'eye',eye,'color depth',dict(outcome),
                          'non-color',sum(not (r['blend']&7) for r in pages))
            if h[28] or h[29] or any(r['op']==53 and r['count'] for r in draws):
                kept=[r for r in draws if r['op']==53 and r['decision']==1]
                print('  hidden board primitives L/R',h[28:30],'depth clears converted to stencil only',
                      len(kept),'writable views',sum(not (r['flags']&1) for r in kept))
            if out and draws:
                with (out/(name+'.csv')).open('w',newline='') as f:
                    writer=csv.DictWriter(f,fieldnames=list(draws[0]))
                    writer.writeheader();writer.writerows(draws)
                if h[17]==1:
                    samples=[strip(raw,r['after'],r['light']) for r in draws if r['after']]
                    if samples:image(out/(name+'-strips.png'),POINTS,len(samples),b''.join(samples))
        elif '-eyes-' in file.name:
            print(name,'image status',h[6],'sample result',hex(h[7]),'layers/mask',h[12:14],
                  'XR end',hex(h[14]),'mode/mask/pose',h[15:18])
            if h[6]==1:
                received.add(key)
                if out:image(out/(name+'-eyes.png'),1024,512,raw[128:],h[11] in (29,91))
    for key in sorted((set(planned)|seen)-received):print('Missing image for frame/ticket',key)
    for key in sorted(set(planned)-seen):
        if key[1] not in (25,26):print('Missing draw file for frame/ticket',key)
    if not planned and not seen and not received:print('No matching samples')
    return planned,seen,received

if __name__=='__main__':
    a=argparse.ArgumentParser(description=__doc__)
    a.add_argument('folder',type=Path);a.add_argument('pid',type=int);a.add_argument('--out',type=Path)
    args=a.parse_args();report(args.folder,args.pid,args.out)
