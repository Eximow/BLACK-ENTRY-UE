import json
import numpy as np

mh = r"C:\BLACK_ENTRY\Prototype\assets\makehuman"
verts, uvs = [], []
body_faces = []
tights_faces = []
cur_g = ""
with open(mh + r"\base.obj") as f:
    for line in f:
        if line.startswith("v "):
            verts.append([float(x) for x in line.split()[1:4]])
        elif line.startswith("vt "):
            uvs.append([float(x) for x in line.split()[1:3]])
        elif line.startswith("g "):
            cur_g = line.strip()
        elif line.startswith("f "):
            if cur_g == "g body":
                body_faces.append([tuple(int(x) - 1 for x in t.split("/")) for t in line.split()[1:]])
            elif cur_g == "g helper-tights":
                tights_faces.append([tuple(int(x) - 1 for x in t.split("/")) for t in line.split()[1:]])

verts = np.array(verts)
uvs = np.array(uvs)

# Map each vertex in g body to its UV(s)
v_to_uv = {}
for f in body_faces:
    for vi, ti in f:
        v_to_uv.setdefault(vi, []).append(uvs[ti])

# Find UV bbox of head (y > 6.3), nose tip (max z near y=6.95), lips (y ~ 6.55..6.75, z > 1.3), eyes (y ~ 7.25, |x| ~ 0.32, z > 1.2)
def uv_stats(mask_fn, label):
    pts = []
    for vi, uv_list in v_to_uv.items():
        if mask_fn(verts[vi]):
            pts.extend(uv_list)
    pts = np.array(pts)
    print(f"{label:20s}: n={len(pts):5d} uv_min={pts.min(0).round(3)} uv_max={pts.max(0).round(3)} mean={pts.mean(0).round(3)}")

uv_stats(lambda p: p[1] > 6.2, "Head+Neck")
uv_stats(lambda p: p[1] > 7.15 and p[1] < 7.35 and abs(p[0]) < 0.55 and p[2] > 1.2, "Eye Region")
uv_stats(lambda p: p[1] > 6.85 and p[1] < 7.20 and abs(p[0]) < 0.22 and p[2] > 1.4, "Nose")
uv_stats(lambda p: p[1] > 6.55 and p[1] < 6.78 and abs(p[0]) < 0.32 and p[2] > 1.35, "Lips/Mouth")
uv_stats(lambda p: p[1] > 6.90 and p[1] < 7.50 and abs(p[0]) > 0.72, "Ears")
uv_stats(lambda p: p[1] > 0.0 and p[1] < 5.8 and abs(p[0]) < 2.2, "Torso")
uv_stats(lambda p: abs(p[0]) > 3.8, "Hands")

# Check bones needed for full body animation
with open(mh + r"\default_weights.mhw") as f:
    w = json.load(f)["weights"]
for b in sorted(w.keys()):
    if len(w[b]) > 0 and not any(x in b for x in ["finger", "toe"]):
        print(f"weight bone: {b:20s} entries={len(w[b])}")
