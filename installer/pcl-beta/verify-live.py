from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
from urllib.request import Request,urlopen
from urllib.error import HTTPError
import hashlib,json,sys,collections,re
site=Path(sys.argv[1] if len(sys.argv)>1 else 'site')
root='https://esp.vietphuong.io.vn/'
jobs=[]
for p in sorted(site.rglob('*')):
 if not p.is_file():continue
 rel=p.relative_to(site).as_posix()
 if rel in ('_worker.js','_routes.json','_headers','_redirects'):continue
 path=rel[:-10] if rel.endswith('index.html') else rel
 jobs.append((p,path,'Mozilla/5.0',rel.startswith('fw-noi-bo/')))
for name in ('firmware.bin','ota-manifest.json','web-manifest.json'):
 jobs.append((site/('ota-test/canon/0.9.15-beta1/'+name if name!='web-manifest.json' else 'firmware/canon/'+name),'firmware/canon/'+name,'ESP32 HTTP Client/1.0',False))
def one(job):
 p,path,ua,protected=job
 expect=hashlib.sha256(p.read_bytes()).hexdigest()
 try:
  with urlopen(Request(root+path,headers={'User-Agent':ua,'Cache-Control':'no-cache','Accept-Encoding':'identity'}),timeout=45) as r:
   data=r.read()
   if p.suffix=='.html':
    data=re.sub(rb"<!-- Cloudflare Pages Analytics --><script defer src='https://static\.cloudflareinsights\.com/beacon\.min\.js' data-cf-beacon='\{[^']*\}'></script><!-- Cloudflare Pages Analytics -->",b'',data)
   actual=hashlib.sha256(data).hexdigest()
   return [path,ua,'MATCH' if (actual==expect and not protected) else 'DIFF',expect,actual,r.status]
 except HTTPError as e:
  return [path,ua,'PROTECTED' if protected and e.code==401 else 'ERROR',expect,None,e.code]
 except Exception as e:
  return [path,ua,'ERROR',expect,None,str(e)]
with ThreadPoolExecutor(max_workers=12) as pool:
 result=list(pool.map(one,jobs))
Path('live-results.json').write_text(json.dumps(result,indent=2))
print(collections.Counter(r[2] for r in result),flush=True)
for row in result:
 if row[2] not in ('MATCH','PROTECTED'): print(row,flush=True)
if any(r[2] not in ('MATCH','PROTECTED') for r in result):sys.exit(1)
