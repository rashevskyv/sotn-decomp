"""half size copies of the photographs (t_NAME/half/KIND.jpg) and of the skies: a quarter of the memory. scan.image takes them unless FINAL=1"""
import glob, os, cv2
from concurrent.futures import ThreadPoolExecutor
def one(f):
    o = os.path.join(os.path.dirname(f), "half", os.path.basename(f)); os.makedirs(os.path.dirname(o), exist_ok=True)
    if not os.path.exists(o): im = cv2.imread(f, cv2.IMREAD_UNCHANGED); cv2.imwrite(o, cv2.resize(im, None, fx=.5, fy=.5, interpolation=cv2.INTER_AREA), [cv2.IMWRITE_JPEG_QUALITY, 94])
os.chdir(os.path.dirname(os.path.abspath(__file__)))
with ThreadPoolExecutor(3) as p: list(p.map(one, [f for f in glob.glob("t_*/*.jpg") if os.path.basename(f) in ("Diffuse.jpg", "Rough.jpg", "Displacement.jpg", "nor_gl.jpg")]))
print("half", len(glob.glob("t_*/half/*.jpg")))
