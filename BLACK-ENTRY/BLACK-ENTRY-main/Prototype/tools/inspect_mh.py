import json
import numpy as np

mh = r"C:\BLACK_ENTRY\Prototype\assets\makehuman"
with open(mh + r"\default.mhskel") as f:
    sk = json.load(f)

print("mhskel top keys:", list(sk.keys()))
bones = sk["bones"]
for b in ["root", "pelvis.L", "pelvis.R", "spine05", "spine04", "spine03", "spine02", "spine01",
          "neck01", "neck02", "neck03", "head", "jaw", "eye.L", "eye.R",
          "clavicle.L", "shoulder01.L", "upperarm01.L", "upperarm02.L",
          "lowerarm01.L", "lowerarm02.L", "wrist.L",
          "upperleg01.L", "upperleg02.L", "lowerleg01.L", "lowerleg02.L", "foot.L"]:
    if b in bones:
        print(f"{b:16s} parent={bones[b]['parent']} head={bones[b]['head']}")

if "joints" in sk:
    print("joints count:", len(sk["joints"]))
    for k in list(sk["joints"].keys())[:5]:
        print(" joint:", k, sk["joints"][k])

with open(mh + r"\default_weights.mhw") as f:
    w = json.load(f)["weights"]
print("head weight sample:", w["head"][:5])
print("eye.L weight sample:", w["eye.L"][:5])

ev, euv, ef = 0, 0, 0
ebbox = []
with open(mh + r"\eyes_lowpoly.obj") as f:
    for line in f:
        if line.startswith("v "):
            ebbox.append([float(x) for x in line.split()[1:4]])
            ev += 1
        elif line.startswith("vt "):
            euv += 1
        elif line.startswith("f "):
            ef += 1
eb = np.array(ebbox)
print("eyes_lowpoly:", ev, "verts,", euv, "uvs,", ef, "faces, min=", eb.min(0), "max=", eb.max(0))

# Check face/head region in base.obj
verts = []
uvs = []
with open(mh + r"\base.obj") as f:
    for line in f:
        if line.startswith("v "):
            verts.append([float(x) for x in line.split()[1:4]])
        elif line.startswith("vt "):
            uvs.append([float(x) for x in line.split()[1:3]])
verts = np.array(verts)
uvs = np.array(uvs)
print("UV min:", uvs.min(0), "UV max:", uvs.max(0))
print("Head verts (y > 6.5) count:", np.sum(verts[:, 1] > 6.5))
