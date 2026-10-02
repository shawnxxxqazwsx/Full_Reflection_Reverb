#!/usr/bin/env python3
"""Build a console probe against the already-built actual ProcessorAudit objects.
Usage: python build_local_processor_tool.py BUILD_DIR SOURCE_CPP OUTPUT
The regular CMake target must be up to date first. No source substitutions occur.
"""
import sys,shlex,subprocess,json,hashlib
from pathlib import Path
build=Path(sys.argv[1]).resolve();src=Path(sys.argv[2]).resolve();out=Path(sys.argv[3]).resolve();out.parent.mkdir(parents=True,exist_ok=True)
flags={}
for line in (build/'CMakeFiles/ProcessorAuditRegression.dir/flags.make').read_text().splitlines():
 if ' = ' in line:k,v=line.split(' = ',1);flags[k]=shlex.split(v)
obj=out.with_suffix('.o');cmd=['/usr/bin/c++']+flags['CXX_DEFINES']+flags['CXX_INCLUDES']+flags['CXX_FLAGS']+['-c',str(src),'-o',str(obj)];subprocess.run(cmd,check=True)
link=shlex.split((build/'CMakeFiles/ProcessorAuditRegression.dir/link.txt').read_text());changed=False
for i,v in enumerate(link):
 if v.endswith('Tests/ProcessorAuditRegression.cpp.o'):link[i]=str(obj);changed=True
assert changed
link[link.index('-o')+1]=str(out);subprocess.run(link,cwd=build,check=True)
manifest={'source':str(src),'source_sha256':hashlib.sha256(src.read_bytes()).hexdigest(),'compile':cmd,'link':link,'objects':{str((build/v).resolve()):hashlib.sha256((build/v).read_bytes()).hexdigest()for v in link if v.endswith('.o')}}
out.with_suffix('.build.json').write_text(json.dumps(manifest,indent=2))
print(out)
