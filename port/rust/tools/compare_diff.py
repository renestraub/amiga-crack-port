import sys
from PIL import Image
import numpy as np
for f in sys.argv[1].split(','):
    js=np.frombuffer(open(f'/tmp/js_{f}.rgba','rb').read(),np.uint8).reshape(200,320,4)[:,:,:3].astype(int)
    rs=np.array(Image.open(f'/tmp/rust_{f}.png').convert('RGB')).astype(int)
    d=(abs(js-rs).sum(2)>0)
    ys,xs=np.nonzero(d)
    print(f, 'diff pixels',d.sum(), ('bbox x%d-%d y%d-%d'%(xs.min(),xs.max(),ys.min(),ys.max()) if d.sum() else ''))
