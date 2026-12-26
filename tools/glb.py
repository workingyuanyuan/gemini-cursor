"""Common binary layout for the rig exporter and the optional look presets."""
import json
from pathlib import Path
import struct

import numpy as np


def write(path: Path, doc: dict, data: bytearray):
    head=json.dumps(doc,separators=(',',':')).encode()
    head+=b' '*(-len(head)%4)
    padded=data+b'\0'*(-len(data)%4)
    path.write_bytes(struct.pack('<4sII',b'glTF',2,len(head)+len(padded)+28)
                     +struct.pack('<I4s',len(head),b'JSON')+head
                     +struct.pack('<I4s',len(padded),b'BIN\0')+padded)


def load(path: Path):
    raw=path.read_bytes()
    magic,version,size,length,tag=struct.unpack_from('<4sIII4s',raw)
    if (magic,version,size,tag)!=(b'glTF',2,len(raw),b'JSON'):
        raise ValueError('Expected the local glTF 2.0 export')
    doc=json.loads(raw[20:20+length])
    chunk,kind=struct.unpack_from('<I4s',raw,20+length)
    if kind!=b'BIN\0' or 28+length+chunk!=len(raw):
        raise ValueError('Missing or incomplete GLB binary chunk')
    return doc,bytearray(raw[28+length:])


def floats(doc,data,index):
    """A writable view of one tightly packed float attribute from our exporter."""
    attr=doc['accessors'][index]
    view=doc['bufferViews'][attr['bufferView']]
    if attr['componentType']!=5126 or 'byteStride' in view:
        raise ValueError('Expected tightly packed floats')
    return np.frombuffer(data,dtype='<f4',count=view['byteLength']//4,
                         offset=view['byteOffset']).reshape(attr['count'],-1)


def linear_rgb(rgb):
    return np.where(rgb<.04045,rgb/12.92,((rgb+.055)/1.055)**2.4)
