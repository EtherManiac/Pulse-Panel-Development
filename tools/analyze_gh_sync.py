"""Offline comparison of exact SD MP3 and GH_SYNC_FRAME console CSV.
Usage: python analyze_gh_sync.py --audio 8702.mp3 --log monitor.log --session 1
Requires Python, numpy, scipy, ffmpeg. Does not modify firmware or audio.
"""
import argparse,csv,subprocess,sys
import numpy as np
from scipy import signal,ndimage
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--audio',required=True);p.add_argument('--log',required=True)
p.add_argument('--session',required=True);p.add_argument('--search-ms',type=int,default=5000)
p.add_argument('--bass-hz',type=float,default=180);p.add_argument('--wide-hz',type=float,default=1500)
p.add_argument('--window-sec',type=float,default=12);p.add_argument('--step-sec',type=float,default=15)
args=p.parse_args()
raw=subprocess.run(['ffmpeg','-v','error','-i',args.audio,'-ac','1','-ar','8000','-f','f32le','pipe:1'],stdout=subprocess.PIPE,check=True)
x=np.frombuffer(raw.stdout,np.float32)
N=160; x=x[:len(x)//N*N]
def ref(cut):
 y=signal.sosfilt(signal.butter(1,cut,fs=8000,output='sos'),x)
 return np.sqrt(np.mean(y.reshape(-1,N)**2,axis=1))
ref_t=(np.arange(len(x)//N)+.5)*.020
refs=[ref(args.bass_hz),ref(args.wide_hz)]
header=None; rows=[]
with open(args.log,encoding='utf-8',errors='replace') as f:
 for line in f:
  # Some monitor formats prepend a timestamp.
  for tag in ('GH_SYNC_FRAME_CSV,','GH_SYNC_FRAME,'):
   pos=line.find(tag)
   if pos<0:continue
   fields=next(csv.reader([line[pos:].strip()]))
   if tag=='GH_SYNC_FRAME_CSV,': header=fields[1:]; continue
   if not header or len(fields)-1!=len(header): continue
   d=dict(zip(header,fields[1:]))
   if d['session']!=args.session or d['valid']!='1' or d['playing']!='1':continue
   try: rows.append([float(d[k]) for k in ('acq_center_ms','a0_rms','a2_rms','chart_ms')])
   except ValueError:pass
if len(rows)<100:sys.exit('Insufficient valid playing frames; verify session/header.')
r=np.unique(np.array(rows),axis=0); r=r[np.argsort(r[:,0])]
t=r[:,0]/1000
# Real acquisition times, not print times. Interpolation is only for small gaps.
grid=np.arange(t[0],t[-1],.020)
ii=np.searchsorted(t,grid).clip(1,len(t)-1)
valid=(t[ii]-t[ii-1])<=.065
def feature(v):
 # Relative local dynamics, not firmware AGC. Log compression and local mean removal.
 floor=max(np.percentile(v,10)*.5,np.max(v)*1e-4,1e-9)
 v=np.log(np.maximum(v,0)+floor)
 return v-ndimage.uniform_filter1d(v,size=51)
obs=[feature(np.interp(grid,t,r[:,j])) for j in (1,2)]
ref_f=[feature(v) for v in refs]
half=args.window_sec/2; radius=args.search_ms/1000
result=[]
print('device_center_s,reference_center_s,device_minus_reference_ms,correlation,margin,chart_minus_reference_ms,quality')
for center in np.arange(max(grid[0]+half,half+radius),min(grid[-1]-half,ref_t[-1]-half-radius),args.step_sec):
 mask=(grid>=center-half)&(grid<center+half)
 if np.mean(valid[mask])<.95:continue
 times=grid[mask][valid[mask]]
 scores=[]
 offsets=np.arange(-radius,radius+.001,.020)
 for shift in offsets:
  pair=[]
  for j in range(2):
   a=obs[j][mask][valid[mask]]
   b=np.interp(times+shift,ref_t,ref_f[j])
   # Flat/noisy channel does not get a vote.
   if np.std(a)<.025 or np.std(b)<.025:continue
   pair.append(np.corrcoef(a,b)[0,1])
  scores.append(np.mean(pair) if pair else -1)
 scores=np.asarray(scores);k=int(np.argmax(scores));shift=offsets[k]
 other=scores[np.abs(offsets-shift)>.22]
 margin=scores[k]-max(other) if len(other) else 0
 quality='OK' if scores[k]>=.35 and margin>=.045 and abs(shift)<radius-.025 else 'AMBIGUOUS'
 chart=np.interp(center,t,r[:,3])/1000
 print(f'{center:.3f},{center+shift:.3f},{-shift*1000:.1f},{scores[k]:.3f},{margin:.3f},{(chart-center-shift)*1000:.1f},{quality}')
 if quality=='OK':result.append((center,center+shift,chart))
if len(result)<4:sys.exit('Not enough unambiguous windows to fit. Inspect log/reference/filter assumptions; do not auto-correct.')
v=np.array(result); scale,offset=np.polyfit(v[:,0],v[:,1],1)
res=(v[:,1]-(scale*v[:,0]+offset))*1000
print(f'reference_ms = {scale:.9f} * device_ms + {offset*1000:.2f}')
print(f'fit windows={len(v)}, residual_rms_ms={np.sqrt(np.mean(res**2)):.1f}, max_abs_ms={np.max(np.abs(res)):.1f}')
print('Inspect residuals and chart-minus-reference across windows. This is a measurement, not a recommendation to apply the fit.')
