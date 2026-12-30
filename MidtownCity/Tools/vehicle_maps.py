"""Pack the original Artec scan's five 8K maps into three mipmapped 4K inputs."""
from pathlib import Path
from PIL import Image, ImageOps
import zipfile
folder=Path(__file__).resolve().parents[2]/'MergeTools'
with zipfile.ZipFile(folder/'car_pbr.zip') as z:
    def read(channel,mode):
        with z.open('car/textures/Model_'+channel+'.png') as fp:
            im=Image.open(fp)
            return im.convert(mode).resize((4096,4096),Image.Resampling.LANCZOS)
    read('BaseColor','RGB').save(folder/'Coupe_Albedo.png',compress_level=2)
    normal=read('Normal','RGB')
    r,g,b=normal.split()
    Image.merge('RGB',(r,ImageOps.invert(g),b)).save(folder/'Coupe_Normal.png',compress_level=2)
    Image.merge('RGB',tuple(read(x,'L') for x in ['AO','Roughness','Metallic'])).save(folder/'Coupe_ORM.png',compress_level=2)
print('4096 x 4096 PBR source maps prepared')
