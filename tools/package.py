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


def check_model(program,native_path,model_paths):
    native=native_path.read_bytes()
    magic,vertices,indices,joints,clips=struct.unpack_from('<4s4I',native)
    check(magic==b'GMC2' and clips==16,f'Wrong native model version in {native_path}')
    check(native in program,f'Recompile after changing {native_path.name}')
    # Each 40-byte vertex precedes the triangle indices and 48-byte joint records.
    index_start=20+vertices*40
    joint_start=index_start+indices*4
    bones=[struct.unpack_from('<i12x32s',native,joint_start+i*48) for i in range(joints)]
    rig=[name.rstrip(b'\0').decode('ascii') for _,name in bones]
    parents={rig[i]:rig[parent] if parent>=0 else None for i,(parent,_) in enumerate(bones)}
    if native_path.stem=='gemini':
        check(joints==49,'Wrong Gemini rig version')
    else:
        rig_joints={'Tail.4':'Tail.3','Tail.5':'Tail.4','Pad.R':'Hand.R','Pad.L':'Hand.L'}
        if native_path.stem=='dragon':
            for side in ('.L','.R'):
                rig_joints['Wing'+side]='Chest'
                rig_joints['WingTip'+side]='Wing'+side
        check(all(parents.get(bone)==parent for bone,parent in rig_joints.items()),
              f'Wrong {native_path.stem} rig version')

    base=None
    for path in model_paths:
        doc,data=load(path)
        skin=doc['skins'][0]
        nodes=[doc['nodes'][i] for i in skin['joints']]
        gltf_rig=[node['name'] for node in nodes]
        gltf_parents=dict.fromkeys(gltf_rig)
        for node in nodes:
            for child in node.get('children',[]):
                gltf_parents[doc['nodes'][child]['name']]=node['name']
        motions=[a['name'] for a in doc['animations']]
        check(gltf_rig==rig and gltf_parents==parents and len(motions)==clips,f'Wrong rig or clips in {path}')
        primitive=doc['meshes'][0]['primitives'][0]
        pos=doc['accessors'][primitive['attributes']['POSITION']]
        idx=doc['accessors'][primitive['indices']]
        index_view=doc['bufferViews'][idx['bufferView']]
        offset=index_view['byteOffset']
        check(pos['count']==vertices and idx['count']==indices and
              data[offset:offset+index_view['byteLength']]==native[index_start:joint_start],
              f'Stale topology in {path}')
        signature=motions,bytes(data[:vertices*12])
        if base is None:
            base=signature
        else:
            check(base==signature,f'Stale preset {path}')
    return vertices,indices,base[0]


def assemble():
    exe=DIST/'GeminiCursor.exe'
    program=exe.read_bytes()
    pe=struct.unpack_from('<I',program,60)[0]
    check(program[pe:pe+6]==b'PE\x00\x00d\x86','Expected Windows AMD64 binary')
    for sound in ('click','meow','spin','pat','bubble'):
        check((ROOT/f'art/{sound}.wav').read_bytes() in program,f'Stale {sound} sound')
    whale=[ROOT/'art'/f'DeepSeek{pose}.png' for pose in ('','-rest','-turn')]
    for png in whale:
        check(png.read_bytes() in program,f'Stale artwork in executable: {png.name}')
    glbs=[ROOT/'models/Gemini.glb']+[
        DIST/f'looks/{i:02}-Gemini-{name}.glb' for i,(name,_) in enumerate(LOOKS,1)]
    cat=ROOT/'models/GeminiCat.glb'
    dragon=ROOT/'models/WhiteDragon.glb'
    vertices,indices,motions=check_model(program,ROOT/'build/gemini.bin',glbs)
    cat_vertices,cat_indices,cat_motions=check_model(program,ROOT/'build/cat.bin',[cat])
    dragon_vertices,dragon_indices,dragon_motions=check_model(program,ROOT/'build/dragon.bin',[dragon])
    check(cat_motions==motions,'Cat clips must match Gemini in name and order')
    check(dragon_motions==motions,'Dragon clips must match Gemini in name and order')
    payload=[(exe,exe.name),(DIST/'Gemini-cursor.mp4','Gemini-cursor.mp4'),
             (ROOT/'docs/GeminiCat.mp4','GeminiCat.mp4'),
             (ROOT/'docs/DeepSeek.mp4','DeepSeek.mp4'),
             (DIST/'Gemini-looks.png','Gemini-looks.png'),
             (ROOT/'art/Gemini-turnaround.png','Art/Gemini-turnaround.png'),
             (ROOT/'docs/Studio.png','Art/Studio.png'),(ROOT/'docs/Skeleton.png','Art/Skeleton.png'),
             (ROOT/'docs/WhiteDragon.png','Art/WhiteDragon.png'),
             (ROOT/'models/Gemini.blend','Models/Gemini.blend'),
             (cat.with_suffix('.blend'),'Models/GeminiCat.blend'),
             (dragon.with_suffix('.blend'),'Models/WhiteDragon.blend')]
    dragons=[ROOT/'art'/name for name in ('WhiteDragon-2D-chibi.png','WhiteDragon-chibi.png')]
    payload.extend((path,'Art/'+path.name) for path in whale+dragons)
    payload.extend((path,'Models/'+path.name) for path in [*glbs,cat,dragon])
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
        print(f'{len(package.namelist())} files, '
              f'Gemini {vertices:,} vertices / {indices//3:,} triangles, '
              f'cat {cat_vertices:,} vertices / {cat_indices//3:,} triangles, '
              f'dragon {dragon_vertices:,} vertices / {dragon_indices//3:,} triangles')
    temp.replace(ARCHIVE)
    for path in (exe,ARCHIVE):
        print(f'{sha256(path.read_bytes()).hexdigest()}  {path.name}')


if __name__=='__main__':
    assemble()
