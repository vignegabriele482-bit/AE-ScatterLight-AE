"""Exercise the built binary and save previews from its actual native renderer."""
from pathlib import Path
import ctypes as c
import concurrent.futures
import json
import time
import numpy as np
from PIL import Image, ImageDraw

ROOT=Path(__file__).resolve().parent.parent
class Options(c.Structure):
    _fields_=[(n,c.c_int32) for n in ['type','seed','transparent','quality']]+[(n,c.c_float) for n in ['center_x','center_y','density','length','sharpness','core','speed','evolution','rotation','brightness','color_r','color_g','color_b','chroma','glow','glow_radius','opacity','seconds']]

def defaults():
    return Options(0,7,1,1,.5,.5,100,82,64,1,.55,0,0,1.4,1,1,1,0,.8,90,1,0)

lib=c.CDLL(str(ROOT/'ScatterLight.aex'))
fn=lib.ScatterLight_TestRender
fn.argtypes=[c.c_int,c.c_int,c.POINTER(Options),c.POINTER(c.c_float)]
fn.restype=c.c_int

def render(o,w=480,h=480):
    data=np.zeros((h,w,4),np.float32)
    code=fn(w,h,c.byref(o),data.ctypes.data_as(c.POINTER(c.c_float)))
    assert code==0,code
    assert np.isfinite(data).all()
    assert (data>=0).all()
    assert (data[:,:,3]<=1).all()
    return data

def preview(data):
    # Exposure-map HDR values for a view against black. The plugin keeps linear HDR in 32 bpc.
    a=np.maximum(data[:,:,:3],0)
    rgb=1-np.exp(-a)
    return Image.fromarray(np.uint8(np.clip(rgb,0,1)*255))

start=time.perf_counter();o=defaults();a=render(o);b=render(o)
assert np.array_equal(a,b),'Non-deterministic default rendering'
o.seconds=.75;animated=render(o)
assert np.mean(np.abs(a-animated))>.005,'Animation is static'
with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
    parallel=list(pool.map(lambda _:render(defaults(),160,96),range(2)))
assert np.array_equal(*parallel),'Concurrent frames differ'
dark=defaults();dark.opacity=0
assert not render(dark,64,64).any(),'Zero-opacity image is not empty'
solid=defaults();solid.transparent=0
assert (render(solid,64,64)[:,:,3]==1).all(),'Black background is not opaque'
bad=defaults();bad.density=float('nan');bad.brightness=float('inf');bad.length=-100;bad.core=300
render(bad,64,64)

out=ROOT/'previews';out.mkdir(exist_ok=True)
sheet=Image.new('RGB',(1440,535),(16,17,21));draw=ImageDraw.Draw(sheet)
for i,t in enumerate([0,.75,1.5]):
    settings=defaults();settings.seconds=t
    frame=preview(render(settings));frame.save(out/f'fractal_{i}.png')
    sheet.paste(frame,(480*i,30));draw.text((480*i+14,12),f'Fractal Rays | t={t:.2f}s',fill='white')
sheet.save(out/'motion-contact-sheet.png')
for mode in [1,2]:
    settings=defaults();settings.type=mode;settings.chroma=35;settings.seconds=.5
    preview(render(settings)).save(out/f'type_{mode+1}.png')
rgba=render(defaults(),960,960)
# A delivery example with conventional premultiplied-to-straight conversion for PNG.
rgb=1-np.exp(-rgba[:,:,:3]);alpha=rgb.max(axis=2)
straight=np.divide(rgb,alpha[:,:,None],out=np.zeros_like(rgb),where=alpha[:,:,None]>0)
Image.fromarray(np.uint8(np.clip(np.dstack([straight,alpha]),0,1)*255)).save(out/'scatter-transparent.png')
report={'binary_loaded':True,'deterministic':True,'animation_changes':True,'concurrency':True,'zero_opacity':True,'opaque_background':True,'non_finite_parameters_sanitized':True,'tests_seconds':round(time.perf_counter()-start,3)}
(ROOT/'native-test-report.json').write_text(json.dumps(report,indent=2))
print(json.dumps(report,indent=2))
