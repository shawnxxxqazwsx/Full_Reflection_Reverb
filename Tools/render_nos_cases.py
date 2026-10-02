from pathlib import Path
import json,subprocess,concurrent.futures,hashlib,time,argparse
r=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser(description='Render the frozen A/B/C full stereo NOS comparison.')
parser.add_argument('--renderer',type=Path,required=True)
parser.add_argument('--input-f32',type=Path,required=True,help='Interleaved stereo float32, 48000 Hz, 2007000 frames')
parser.add_argument('--output',type=Path,default=r/'renders')
args=parser.parse_args();binary=args.renderer.resolve();input=args.input_f32.resolve();output=args.output.resolve();cases=[]
assert input.stat().st_size == 2007000*2*4, 'Wrong frozen NOS input length'
assert hashlib.sha256(input.read_bytes()).hexdigest() == '97213f28d71982d9aae08c053d1e1be1e65bfd42c352a5aa206952480200068b', 'Wrong frozen NOS input'

def src(id,x,rl,rr,g):return dict(id=id,enabled=True,x=x,y=1.,z=1.6,gain=g,routeL=rl,routeR=rr)
scenes={'A_center_mid':[src(1,3.,.5,.5,1.)],'B_pair_mid':[src(1,2.5,.5,.5,.5),src(2,3.5,.5,.5,.5)],'C_pair_stereo':[src(1,2.5,1.,0.,.5),src(2,3.5,0.,1.,.5)]}
for name,sources in scenes.items():
 d=output/name;d.mkdir(parents=True,exist_ok=True)
 c={'id':name,'sample_rate':48000,'block_size':256,'settle_frames':48000,'tail_frames':576000+544,'input_frames':2007000,'input_bus_channels':2,'input_path':str(input),'output_path':str(d/'wet.f32'),'mono_drive_path':str(d/'input-mid-analysis-only.f32'),'render_metadata_path':str(d/'metadata.json'),'source_mode':True,'sources':sources,'parameters':{'roomWidth':6.,'roomDepth':4.,'roomHeight':3.,'srcX':3.,'srcY':1.,'srcZ':1.6,'lisX':3.,'lisY':3.,'lisZ':1.6,'dryWet':1.,'modulation':.3,'randomizeIsm':1.,'earlyLateMix':.7},'input_sha256':hashlib.sha256(input.read_bytes()).hexdigest(),'purpose':name}
 p=d/'config.json';p.write_text(json.dumps(c,indent=2));cases.append((name,p))
manifest={'renderer_sha256':hashlib.sha256(binary.read_bytes()).hexdigest(),'input_sha256':hashlib.sha256(input.read_bytes()).hexdigest(),'cases':[]}
def run(item):
 name,p=item;t=time.monotonic();x=subprocess.run([str(binary),str(p)],capture_output=True,text=True);result={'id':name,'exit_code':x.returncode,'seconds':time.monotonic()-t,'stdout':x.stdout,'stderr':x.stderr};(p.parent/'status.json').write_text(json.dumps(result,indent=2));return result
with concurrent.futures.ThreadPoolExecutor(max_workers=2)as ex:
 for result in ex.map(run,cases):manifest['cases'].append(result);print(json.dumps(result),flush=True)
(output/'nos-render-manifest.json').write_text(json.dumps(manifest,indent=2))
