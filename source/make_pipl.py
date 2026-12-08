"""Generate the Windows PiPL resource. Layout follows virtualritz/pipl (MIT)."""
from pathlib import Path
import struct

def u32(n):return struct.pack('<I',n)
def four(s):return s.encode('ascii')[::-1]
def text(s,pascal=True):
    b=s.encode('gbk');v=(bytes([len(b)])+b) if pascal else b+b'\0'
    return v+b'\0'*((-len(v))%4)
flags=(1<<2)|(1<<25)
flags2=(1<<10)|(1<<12)|(1<<7)
# AE CC 2019 (16.0) reports effect API 13.16. Only the legacy Render
# and original SmartFX callbacks are used by this build.
props=[('kind',four('eFKT')),('name',text('散射光 Scatter Light')),('catg',text('礼物光效')),
       ('8664',text('EffectMain',False)),('ePVR',struct.pack('<HH',2,0)),
       ('eSVR',struct.pack('<HH',13,16)),('eVER',u32((1<<19)|(3<<11)|(3<<9)|4)),
       ('eINF',u32(0)),('eGLO',u32(flags)),('eGL2',u32(flags2)),
       ('eMNA',text('GiftFX ScatterLight')),('aeFL',u32(8))]
b=b'\x01\x00'+u32(0)+u32(len(props))
for key,value in props:b+=four('8BIM')+four(key)+u32(0)+u32(len(value))+value
root=Path(__file__).parent
(root/'ScatterLight.pipl').write_bytes(b)
(root/'ScatterLight.rc').write_text('16000 PiPL "ScatterLight.pipl"\n')
print('PiPL resource:',len(b),'bytes')
