"""Verify the shipping assets, then build one local Windows archive."""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED, ZIP_STORED
from hashlib import sha256
import struct

from glb import load
from look_models import LOOKS

ROOT=Path(__file__).resolve().parents[1]
DIST=ROOT/'dist'
ARCHIVE=DIST/'GeminiCursor-Windows-x64.zip'


def check(condition,message):
    if not condition:
        raise ValueError(message)


def assemble():
    exe=DIST/'GeminiCursor.exe'
    program=exe.read_bytes()
    pe=struct.unpack_from('<I',program,60)[0]
    check(program[pe:pe+6]==b'PE\x00\x00d\x86','Expected Windows AMD64 binary')
    native=(ROOT/'build/gemini.bin').read_bytes()
    check(native and native in program,'Recompile after changing the model')
    for sound in ('click','meow','spin'):
        check((ROOT/f'art/{sound}.wav').read_bytes() in program,f'Stale {sound} sound')
    _,vertices,indices,joints,clips=struct.unpack_from('<4s4I',native)
    check((joints,clips)==(49,16),'Wrong rig version')
    payload=[(exe,exe.name),(DIST/'Gemini-cursor.mp4','Gemini-cursor.mp4'),
             (DIST/'Gemini-looks.png','Gemini-looks.png'),
             (ROOT/'art/Gemini-turnaround.png','Art/Gemini-turnaround.png'),
             (ROOT/'docs/Studio.png','Art/Studio.png'),(ROOT/'docs/Skeleton.png','Art/Skeleton.png'),
             (ROOT/'models/Gemini.blend','Models/Gemini.blend')]
    glbs=[ROOT/'models/Gemini.glb']+[
        DIST/f'looks/{i:02}-Gemini-{name}.glb' for i,(name,_) in enumerate(LOOKS,1)]
    base=None
    for path in glbs:
        doc,data=load(path)
        skin=doc['skins'][0]
        rig=[doc['nodes'][i]['name'] for i in skin['joints']]
        motions=[a['name'] for a in doc['animations']]
        check(len(rig)==joints and len(motions)==clips,'Wrong bone or motion count')
        attrs=doc['meshes'][0]['primitives'][0]
        positions=doc['accessors'][attrs['attributes']['POSITION']]
        check(positions['count']==vertices and doc['accessors'][attrs['indices']]['count']==indices,
              f'Stale topology in {path}')
        signature=rig,motions,bytes(data[:vertices*12])
        if base is None:
            base=signature
        else:
            check(base==signature,f'Stale preset {path}')
        payload.append((path,'Models/'+path.name))
    guide=(ROOT/'docs/Guide.txt').read_text(encoding='utf-8').replace('\n','\r\n').encode('utf-8-sig')
    temp=ARCHIVE.with_suffix('.part')
    with ZipFile(temp,'w',compression=ZIP_DEFLATED,compresslevel=6) as package:
        for path,target in payload:
            check(path.stat().st_size>0,f'Empty file {path}')
            kind=ZIP_STORED if path.suffix in {'.png','.mp4','.blend'} else ZIP_DEFLATED
            package.write(path,'GeminiCursor/'+target,compress_type=kind)
        package.writestr('GeminiCursor/使用說明.txt',guide)
    with ZipFile(temp) as package:
        check(package.testzip() is None,'Damaged archive')
        check(package.read('GeminiCursor/'+exe.name)==program,'Mismatched executable')
        print(f'{len(package.namelist())} files, {vertices:,} vertices, {indices//3:,} triangles')
    temp.replace(ARCHIVE)
    for path in (exe,ARCHIVE):
        print(f'{sha256(path.read_bytes()).hexdigest()}  {path.name}')


if __name__=='__main__':
    assemble()
