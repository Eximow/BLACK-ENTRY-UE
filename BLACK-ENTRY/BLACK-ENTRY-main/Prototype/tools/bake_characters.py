import json
import math
import os
import struct
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ASSET_DIR = Path(__file__).resolve().parents[1] / "assets"
MH_DIR = str(ASSET_DIR / "makehuman")
OUT_DIR = str(ASSET_DIR / "characters")
os.makedirs(OUT_DIR, exist_ok=True)


def load_obj(path):
    verts, uvs = [], []
    groups = {}
    cur_g = "default"
    with open(path, "r") as f:
        for line in f:
            if line.startswith("v "):
                verts.append([float(x) for x in line.split()[1:4]])
            elif line.startswith("vt "):
                uvs.append([float(x) for x in line.split()[1:3]])
            elif line.startswith("g "):
                cur_g = line.strip()[2:].strip()
            elif line.startswith("f "):
                face = []
                for tok in line.split()[1:]:
                    parts = tok.split("/")
                    vi = int(parts[0]) - 1
                    ti = int(parts[1]) - 1 if len(parts) > 1 and parts[1] else vi
                    face.append((vi, ti))
                groups.setdefault(cur_g, []).append(face)
    return np.array(verts, dtype=np.float32), np.array(uvs, dtype=np.float32), groups


def load_target(path, num_verts):
    delta = np.zeros((num_verts, 3), dtype=np.float32)
    if not os.path.exists(path):
        print("WARNING missing target:", path)
        return delta
    with open(path, "r") as f:
        for line in f:
            s = line.strip()
            if not s or s.startswith("#"):
                continue
            parts = s.split()
            if len(parts) >= 4:
                vi = int(parts[0])
                if 0 <= vi < num_verts:
                    delta[vi, 0] = float(parts[1])
                    delta[vi, 1] = float(parts[2])
                    delta[vi, 2] = float(parts[3])
    return delta


def compute_vertex_normals(verts, tris):
    n = np.zeros_like(verts)
    v0 = verts[tris[:, 0]]
    v1 = verts[tris[:, 1]]
    v2 = verts[tris[:, 2]]
    fn = np.cross(v1 - v0, v2 - v0)
    np.add.at(n, tris[:, 0], fn)
    np.add.at(n, tris[:, 1], fn)
    np.add.at(n, tris[:, 2], fn)
    ln = np.linalg.norm(n, axis=1, keepdims=True)
    return n / np.maximum(ln, 1e-6)


# 23-bone compact GPU skeleton
BONE_NAMES = [
    "root",        # 0
    "pelvis",      # 1
    "spine01",     # 2 (lower)
    "spine02",     # 3 (chest)
    "neck",        # 4
    "head",        # 5
    "jaw",         # 6
    "eye.L",       # 7
    "eye.R",       # 8
    "clavicle.L",  # 9
    "upperarm.L",  # 10
    "forearm.L",   # 11
    "hand.L",      # 12
    "clavicle.R",  # 13
    "upperarm.R",  # 14
    "forearm.R",   # 15
    "hand.R",      # 16
    "thigh.L",     # 17
    "calf.L",      # 18
    "foot.L",      # 19
    "thigh.R",     # 20
    "calf.R",      # 21
    "foot.R",      # 22
]
BONE_PARENTS = [
    -1,  # 0 root
    0,   # 1 pelvis
    1,   # 2 spine01
    2,   # 3 spine02
    3,   # 4 neck
    4,   # 5 head
    5,   # 6 jaw
    5,   # 7 eye.L
    5,   # 8 eye.R
    3,   # 9 clavicle.L
    9,   # 10 upperarm.L
    10,  # 11 forearm.L
    11,  # 12 hand.L
    3,   # 13 clavicle.R
    13,  # 14 upperarm.R
    14,  # 15 forearm.R
    15,  # 16 hand.R
    1,   # 17 thigh.L
    17,  # 18 calf.L
    18,  # 19 foot.L
    1,   # 20 thigh.R
    20,  # 21 calf.R
    21,  # 22 foot.R
]


def map_mh_bone(name):
    if name == "root": return 0
    if name.startswith("pelvis"): return 1
    if name in ("spine05", "spine04"): return 2
    if name in ("spine03", "spine02", "spine01", "breast.L", "breast.R"): return 3
    if name.startswith("neck"): return 4
    if name == "jaw" or name.startswith("tongue"): return 6
    if name == "eye.L": return 7
    if name == "eye.R": return 8
    if name in ("clavicle.L", "shoulder01.L"): return 9
    if name.startswith("upperarm") and name.endswith(".L"): return 10
    if name.startswith("lowerarm") and name.endswith(".L"): return 11
    if (name.startswith("wrist") or name.startswith("metacarpal") or name.startswith("finger")) and name.endswith(".L"): return 12
    if name in ("clavicle.R", "shoulder01.R"): return 13
    if name.startswith("upperarm") and name.endswith(".R"): return 14
    if name.startswith("lowerarm") and name.endswith(".R"): return 15
    if (name.startswith("wrist") or name.startswith("metacarpal") or name.startswith("finger")) and name.endswith(".R"): return 16
    if name.startswith("upperleg") and name.endswith(".L"): return 17
    if name.startswith("lowerleg") and name.endswith(".L"): return 18
    if (name.startswith("foot") or name.startswith("toe")) and name.endswith(".L"): return 19
    if name.startswith("upperleg") and name.endswith(".R"): return 20
    if name.startswith("lowerleg") and name.endswith(".R"): return 21
    if (name.startswith("foot") or name.startswith("toe")) and name.endswith(".R"): return 22
    return 5  # head & facial detail bones


def build_bone_weights(num_verts, mhw_path):
    with open(mhw_path, "r") as f:
        wdata = json.load(f)["weights"]
    per_vert = [{} for _ in range(num_verts)]
    for mh_bone, entries in wdata.items():
        bi = map_mh_bone(mh_bone)
        for vi, wt in entries:
            if 0 <= vi < num_verts and wt > 1e-4:
                per_vert[vi][bi] = per_vert[vi].get(bi, 0.0) + wt

    b_idx = np.zeros((num_verts, 4), dtype=np.uint8)
    b_wgt = np.zeros((num_verts, 4), dtype=np.float32)
    for vi in range(num_verts):
        items = sorted(per_vert[vi].items(), key=lambda kv: -kv[1])[:4]
        if not items:
            b_idx[vi, 0] = 5
            b_wgt[vi, 0] = 1.0
        else:
            tot = sum(w for _, w in items)
            for k, (bi, w) in enumerate(items):
                b_idx[vi, k] = bi
                b_wgt[vi, k] = w / tot
    return b_idx, b_wgt


def rasterize_face_skin_maps(uv_tris, uv_coords, pos3d, norm3d, spec, size=1024):
    """
    Rasterizes invariant base-mesh 3D positions & morphed normals into UV space so
    every facial pixel has sub-millimeter anatomical landmark precision regardless
    of character height or macrodetail morphs.
    """
    pos_map = np.zeros((size, size, 3), dtype=np.float32)
    norm_map = np.zeros((size, size, 3), dtype=np.float32)
    mask = np.zeros((size, size), dtype=bool)

    # Rasterize triangles via scanline bounding boxes in NumPy
    for tri_v, tri_uv in uv_tris:
        u0, v0 = uv_coords[tri_uv[0]]
        u1, v1 = uv_coords[tri_uv[1]]
        u2, v2 = uv_coords[tri_uv[2]]
        x0, y0 = u0 * (size - 1), (1.0 - v0) * (size - 1)
        x1, y1 = u1 * (size - 1), (1.0 - v1) * (size - 1)
        x2, y2 = u2 * (size - 1), (1.0 - v2) * (size - 1)

        minx = max(0, int(math.floor(min(x0, x1, x2))) - 1)
        maxx = min(size - 1, int(math.ceil(max(x0, x1, x2))) + 1)
        miny = max(0, int(math.floor(min(y0, y1, y2))) - 1)
        maxy = min(size - 1, int(math.ceil(max(y0, y1, y2))) + 1)
        if minx > maxx or miny > maxy:
            continue

        denom = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
        if abs(denom) < 1e-6:
            continue
        inv_d = 1.0 / denom

        xs = np.arange(minx, maxx + 1, dtype=np.float32)[None, :]
        ys = np.arange(miny, maxy + 1, dtype=np.float32)[:, None]
        w0 = ((y1 - y2) * (xs - x2) + (x2 - x1) * (ys - y2)) * inv_d
        w1 = ((y2 - y0) * (xs - x2) + (x0 - x2) * (ys - y2)) * inv_d
        w2 = 1.0 - w0 - w1
        inside = (w0 >= -0.05) & (w1 >= -0.05) & (w2 >= -0.05)
        if not np.any(inside):
            continue

        p0, p1, p2 = pos3d[tri_v[0]], pos3d[tri_v[1]], pos3d[tri_v[2]]
        n0, n1, n2 = norm3d[tri_v[0]], norm3d[tri_v[1]], norm3d[tri_v[2]]

        sub_p = pos_map[miny:maxy + 1, minx:maxx + 1]
        sub_n = norm_map[miny:maxy + 1, minx:maxx + 1]
        sub_m = mask[miny:maxy + 1, minx:maxx + 1]

        w0c = w0[inside][:, None]
        w1c = w1[inside][:, None]
        w2c = w2[inside][:, None]
        sub_p[inside] = w0c * p0 + w1c * p1 + w2c * p2
        sub_n[inside] = w0c * n0 + w1c * n1 + w2c * n2
        sub_m[inside] = True

    # Normalize interpolated normals
    nlen = np.linalg.norm(norm_map, axis=2, keepdims=True)
    norm_map = norm_map / np.maximum(nlen, 1e-5)

    # Procedural multi-scale pores & subtle skin grain
    rng = np.random.default_rng(spec["seed"])
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    pore_noise = rng.normal(0.0, 1.0, (size, size)).astype(np.float32)
    pore_fine = np.array(Image.fromarray(np.clip(pore_noise * 35 + 128, 0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.8)), dtype=np.float32) / 255.0 - 0.5
    pore_med = np.array(Image.fromarray(np.clip(rng.normal(0.0, 1.0, (size // 4, size // 4)) * 55 + 128, 0, 255).astype(np.uint8)).resize((size, size), Image.BILINEAR), dtype=np.float32) / 255.0 - 0.5
    blotch = np.array(Image.fromarray(np.clip(rng.normal(0.0, 1.0, (size // 16, size // 16)) * 60 + 128, 0, 255).astype(np.uint8)).resize((size, size), Image.BILINEAR), dtype=np.float32) / 255.0 - 0.5

    px = pos_map[:, :, 0]
    py = pos_map[:, :, 1]
    pz = pos_map[:, :, 2]

    # Anatomical base skin color
    base_col = np.array(spec["skin_rgb"], dtype=np.float32)
    albedo = np.ones((size, size, 3), dtype=np.float32) * base_col[None, None, :]
    rough = np.full((size, size), 0.50, dtype=np.float32)
    ao = np.full((size, size), 0.96, dtype=np.float32)
    height = np.full((size, size), 0.50, dtype=np.float32)

    # Subtle melanin & hemoglobin regional warmth (cheeks, nose, ears, neck)
    albedo += blotch[:, :, None] * np.array([0.045, 0.028, 0.022])
    albedo += pore_med[:, :, None] * np.array([0.022, 0.018, 0.016])
    albedo += pore_fine[:, :, None] * 0.018
    height += pore_fine * 0.14 + pore_med * 0.08

    # Face coordinate region masks (in MakeHuman 10cm coords relative to head)
    eye_lx, eye_ly, eye_lz = spec["eye_l"]
    eye_rx, eye_ry, eye_rz = spec["eye_r"]
    nose_tip = spec["nose_tip"]
    mouth_c = spec["mouth_c"]

    is_head = (py > 6.0)
    # Cheek apples warmth & subtle healthy cheekbone glow
    d_cheek_l = np.sqrt(((px - (eye_lx + 0.14)) / 0.34) ** 2 + ((py - (eye_ly - 0.30)) / 0.26) ** 2)
    d_cheek_r = np.sqrt(((px - (eye_rx - 0.14)) / 0.34) ** 2 + ((py - (eye_ry - 0.30)) / 0.26) ** 2)
    cheek_warm = np.exp(-np.minimum(d_cheek_l, d_cheek_r) ** 2 * 1.45) * (pz > 0.72) * is_head
    blush_str = 1.35 if spec.get("female") else 1.0
    albedo += cheek_warm[:, :, None] * np.array([0.055, -0.008, -0.015]) * blush_str
    # Subtle natural cheekbone & nose-bridge satin highlight (reduces roughness smoothly)
    d_cb_l = np.sqrt(((px - (eye_lx + 0.20)) / 0.22) ** 2 + ((py - (eye_ly - 0.18)) / 0.12) ** 2)
    d_cb_r = np.sqrt(((px - (eye_rx - 0.20)) / 0.22) ** 2 + ((py - (eye_ry - 0.18)) / 0.12) ** 2)
    cheek_hi = np.exp(-np.minimum(d_cb_l, d_cb_r) ** 2 * 1.8) * (pz > 0.85) * is_head
    rough -= cheek_hi * 0.08
    albedo += cheek_hi[:, :, None] * 0.025

    # Nose bridge & tip warmth + T-zone natural oiliness (lower roughness)
    d_nose = np.sqrt(((px - nose_tip[0]) / 0.18) ** 2 + ((py - (nose_tip[1] + 0.08)) / 0.30) ** 2)
    nose_mask = np.exp(-d_nose ** 2 * 1.5) * (pz > 1.25)
    albedo += nose_mask[:, :, None] * np.array([0.045, -0.008, -0.015])
    rough -= nose_mask * 0.14

    # Forehead subtle T-zone sheen & age lines
    forehead_mask = np.clip(1.0 - np.abs(px) / 0.55, 0.0, 1.0) * np.clip(1.0 - np.abs(py - 7.72) / 0.32, 0.0, 1.0) * (pz > 0.9)
    rough -= forehead_mask * 0.10
    if spec["age"] > 0.4:
        wrinkle = np.sin((py - 7.55) * 42.0 + pore_med * 3.0) * 0.5 + 0.5
        w_mask = forehead_mask * (wrinkle ** 3) * spec["age"]
        albedo -= w_mask[:, :, None] * 0.045
        height -= w_mask * 0.18

    # Nostrils subtle natural cavity occlusion
    d_nos_l = np.sqrt(((px - 0.082) / 0.055) ** 2 + ((py - (nose_tip[1] - 0.09)) / 0.045) ** 2 + ((pz - (nose_tip[2] - 0.14)) / 0.08) ** 2)
    d_nos_r = np.sqrt(((px + 0.082) / 0.055) ** 2 + ((py - (nose_tip[1] - 0.09)) / 0.045) ** 2 + ((pz - (nose_tip[2] - 0.14)) / 0.08) ** 2)
    nostril = np.exp(-np.minimum(d_nos_l, d_nos_r) ** 2 * 2.5) * (py < nose_tip[1] - 0.03)
    albedo *= (1.0 - nostril[:, :, None] * 0.55)
    ao *= (1.0 - nostril * 0.65)

    # Under-eye fatigue / orbital socket subtle AO (multiplicative so darker skin tones remain natural)
    d_undereye_l = np.sqrt(((px - eye_lx) / 0.22) ** 2 + ((py - (eye_ly - 0.12)) / 0.09) ** 2)
    d_undereye_r = np.sqrt(((px - eye_rx) / 0.22) ** 2 + ((py - (eye_ry - 0.12)) / 0.09) ** 2)
    undereye = np.exp(-np.minimum(d_undereye_l, d_undereye_r) ** 2 * 1.8) * (pz > 1.15)
    albedo *= (1.0 - undereye[:, :, None] * np.array([0.08, 0.11, 0.09])[None, None, :] * (0.6 + 0.6 * spec["age"]))

    # Delicate orbital shading & tapered curved lashline + upper crease + tear duct
    for ex, ey, ez, sgn in [(eye_lx, eye_ly, eye_lz, 1.0), (eye_rx, eye_ry, eye_rz, -1.0)]:
        front_eye = (pz > 1.20).astype(np.float32)
        u_rel = (px - ex) * sgn
        eye_arch = 0.036 - 0.028 * (u_rel / 0.16) ** 2 + 0.008 * np.clip(u_rel / 0.16, 0.0, 1.0)
        d_lash = np.sqrt((u_rel / 0.165) ** 2 + ((py - (ey + eye_arch)) / 0.022) ** 2)
        lash = np.exp(-d_lash ** 2 * 3.4) * front_eye
        albedo *= (1.0 - lash[:, :, None] * 0.48)
        ao *= (1.0 - lash * 0.42)

        # Subtle lower lashline outer corner framing for expressive attractive eyes
        d_low = np.sqrt(((u_rel - 0.03) / 0.14) ** 2 + ((py - (ey - 0.038 + 0.016 * (u_rel / 0.15) ** 2)) / 0.018) ** 2)
        low_l = np.exp(-d_low ** 2 * 3.2) * front_eye
        albedo *= (1.0 - low_l[:, :, None] * (0.26 if spec.get("female") else 0.16))

        d_crease = np.sqrt((u_rel / 0.18) ** 2 + ((py - (ey + 0.098 - 0.018 * (u_rel / 0.18) ** 2)) / 0.022) ** 2)
        crease = np.exp(-d_crease ** 2 * 2.6) * front_eye
        albedo *= (1.0 - crease[:, :, None] * 0.24)
        ao *= (1.0 - crease * 0.22)

        # Warm inner tear duct
        d_tear = np.sqrt(((px - (ex - sgn * 0.142)) / 0.034) ** 2 + ((py - (ey - 0.008)) / 0.026) ** 2)
        tear = np.exp(-d_tear ** 2 * 3.0) * front_eye
        albedo += tear[:, :, None] * np.array([0.075, -0.020, -0.015])

    # Sculpted tapered Eyebrows (clean inner head -> natural arch peak -> tapered tail)
    brow_col = np.array(spec["brow_rgb"], dtype=np.float32)
    brow_arch = spec.get("brow_arch", 0.045)
    brow_thk = spec.get("brow_thick", 0.036)
    for ex, ey, sgn in [(eye_lx, eye_ly, 1.0), (eye_rx, eye_ry, -1.0)]:
        bx_rel = (px - (ex + sgn * 0.01)) * sgn
        # Taper brow height toward outer tail
        taper = np.clip(1.0 - np.maximum(0.0, bx_rel - 0.04) * 2.6, 0.35, 1.0)
        brow_center_y = ey + 0.175 + brow_arch * np.exp(-((bx_rel - 0.05) / 0.14) ** 2) - 0.032 * np.maximum(0.0, bx_rel)
        d_brow = np.sqrt((bx_rel / 0.215) ** 2 + ((py - brow_center_y) / (brow_thk * taper)) ** 2)
        brow_env = np.clip(1.0 - d_brow ** 2.2, 0.0, 1.0) * (pz > 1.15)
        strand = np.sin(bx_rel * 165.0 + (py - brow_center_y) * 75.0 + pore_fine * 5.0) * 0.5 + 0.5
        brow_alpha = np.clip(brow_env * (0.50 + 0.50 * strand), 0.0, 0.92) * spec["brow_density"]
        albedo = albedo * (1.0 - brow_alpha[:, :, None]) + brow_col[None, None, :] * brow_alpha[:, :, None]
        height += brow_alpha * 0.14
        rough += brow_alpha * 0.12

    # Sculpted Lips (crisp cupid's bow, natural blush warmth, delicate parting line)
    mx, my, mz = mouth_c
    mw = 0.245
    dx_m = (px - mx) / mw
    cupid = 0.022 * np.cos(dx_m * 6.283) - 0.012 * (dx_m ** 2)
    upper_lip = np.exp(-((py - (my + 0.040 + cupid)) / 0.038) ** 2 * 2.3) * np.exp(-(dx_m ** 2) * 1.45) * (pz > 1.15)
    lower_lip = np.exp(-((py - (my - 0.046 + 0.014 * dx_m ** 2)) / 0.048) ** 2 * 2.1) * np.exp(-(dx_m ** 2) * 1.65) * (pz > 1.15)
    lip_mask = np.clip(upper_lip + lower_lip, 0.0, 1.0)
    lip_tint = spec.get("lip_tint", [0.88, 0.58, 0.58])
    lip_tone = base_col * np.array(lip_tint, dtype=np.float32) + np.array([0.13, 0.00, 0.01])
    lip_crease_tex = np.sin(px * 185.0 + pore_fine * 4.0) * 0.014
    albedo = albedo * (1.0 - lip_mask[:, :, None] * 0.80) + (lip_tone[None, None, :] + lip_crease_tex[:, :, None]) * (lip_mask[:, :, None] * 0.80)
    albedo *= (1.0 - upper_lip[:, :, None] * 0.12)
    # Subtle lower-lip fullness highlight
    albedo += np.exp(-dx_m ** 2 * 3.5)[:, :, None] * lower_lip[:, :, None] * 0.035
    rough = rough * (1.0 - lip_mask) + 0.42 * lip_mask

    # Lip parting line + subtle oral commissure corners
    mouth_line = np.exp(-((py - my) / 0.012) ** 2 * 2.9) * np.exp(-(dx_m ** 2) * 1.50) * (pz > 1.15)
    albedo *= (1.0 - mouth_line[:, :, None] * 0.55)
    ao *= (1.0 - mouth_line * 0.58)

    # Nasolabial fold shadows (subtle on young, deeper on older sergeant)
    for sgn in [1.0, -1.0]:
        nl_x = sgn * (0.14 + np.clip(my + 0.18 - py, -0.2, 0.5) * 0.38)
        d_nl = np.abs(px - nl_x) / 0.042
        nl_y = np.exp(-((py - (my + 0.08)) / 0.24) ** 2)
        nl = np.exp(-d_nl ** 2 * 1.5) * nl_y * (pz > 1.15)
        albedo *= (1.0 - nl[:, :, None] * (0.06 + 0.15 * spec["age"]))
        height -= nl * (0.05 + 0.10 * spec["age"])

    # Tailored Facial Hair Styles (none | stubble | goatee | trimmed_beard | salt_mustache)
    beard_style = spec.get("beard_style", "none")
    if beard_style != "none" and spec["stubble"] > 0.01:
        stubble_dots = np.clip(pore_noise * 0.5 + 0.5, 0.0, 1.0)
        hair_tex = np.clip(np.sin(px * 190.0 + py * 40.0 + pore_fine * 5.0) * 0.25 + 0.75, 0.4, 1.0)
        mustache = np.exp(-((py - (my + 0.11)) / 0.052) ** 2 * 1.8) * np.exp(-((px - mx) / 0.27) ** 2 * 1.6) * (pz > 1.15)
        chin_go = np.exp(-((py - (my - 0.22)) / 0.17) ** 2 * 1.6) * np.exp(-((px - mx) / 0.24) ** 2 * 1.5) * (pz > 0.90)
        jaw_y = np.clip((6.78 - py) / 0.42, 0.0, 1.0) * np.clip((py - 6.18) / 0.22, 0.0, 1.0)
        jaw_z = np.clip((pz - 0.35) / 0.65, 0.0, 1.0)
        cheek_cut = np.clip(1.0 - np.exp(-((py - (my + 0.14)) / 0.14) ** 2) * np.exp(-((np.abs(px) - 0.24) / 0.24) ** 2), 0.25, 1.0)
        full_jaw = jaw_y * jaw_z * cheek_cut

        if beard_style == "stubble":
            b_mask = np.clip(full_jaw * 0.55 + mustache * 0.40, 0.0, 1.0) * (0.35 + 0.65 * stubble_dots) * spec["stubble"]
            b_col = np.maximum(np.array(spec["brow_rgb"], dtype=np.float32) * 0.85, base_col * 0.46)
        elif beard_style == "goatee":
            b_mask = np.clip((mustache * 0.92 + chin_go * 0.90) * hair_tex, 0.0, 0.88) * spec["stubble"]
            b_col = np.array(spec["hair_rgb"], dtype=np.float32) * 0.85
        elif beard_style == "salt_mustache":
            b_mask = np.clip((mustache * 0.98 + chin_go * 0.55) * hair_tex, 0.0, 0.92) * spec["stubble"]
            b_col = np.array(spec["hair_rgb"], dtype=np.float32) * 0.56
        else:  # trimmed_beard
            b_mask = np.clip((full_jaw * 0.82 + mustache * 0.88 + chin_go * 0.85) * hair_tex, 0.0, 0.85) * spec["stubble"]
            b_col = np.maximum(np.array(spec["hair_rgb"], dtype=np.float32), base_col * 0.24)

        b_mask *= (1.0 - lip_mask * 0.96)
        albedo = albedo * (1.0 - b_mask[:, :, None]) + b_col[None, None, :] * b_mask[:, :, None]
        height += b_mask * 0.08
        rough += b_mask * 0.20

    # Soft hairline / temple root transition matching base-mesh hairline (wraps seamlessly down around ears)
    ear_side = np.clip((np.abs(px) - 0.46) / 0.28, 0.0, 1.0)
    hl_front = 7.66 + np.maximum(0.0, pz - 0.24) * 0.16 - ear_side * 0.62
    hl_back = 6.42 + np.clip((pz + 0.40) / 0.64, 0.0, 1.0) * 0.66 - ear_side * 0.25
    hl_tex = np.where(pz > 0.24, hl_front, hl_back)
    scalp = np.clip((py - hl_tex) * 5.0, 0.0, 1.0) * (py > 6.38)
    hair_col = np.array(spec["hair_rgb"], dtype=np.float32)
    albedo = albedo * (1.0 - scalp[:, :, None] * 0.90) + hair_col[None, None, :] * (scalp[:, :, None] * 0.90)

    # Ear inner cartilage & concha shading
    ear_mask = (np.abs(px) > 0.73) * (py > 6.85) * (py < 7.52)
    ear_cavity = ear_mask * np.clip(0.5 - norm_map[:, :, 0] * np.sign(px) * 0.5, 0.0, 1.0)
    albedo *= (1.0 - ear_cavity[:, :, None] * 0.28)
    ao *= (1.0 - ear_cavity * 0.35)

    # Hands subtle knuckle warmth & nails
    hand_mask = (np.abs(px) > 3.85)
    albedo += (hand_mask * (norm_map[:, :, 2] > 0.3))[:, :, None] * np.array([0.025, -0.008, -0.012])

    # Dilate masked pixels outward by 3px to prevent mipmap seam bleeding
    alb_u8 = np.clip(albedo * 255.0, 0, 255).astype(np.uint8)
    rgh_u8 = np.clip(rough * 255.0, 0, 255).astype(np.uint8)
    ao_u8 = np.clip(ao * 255.0, 0, 255).astype(np.uint8)
    h_u8 = np.clip(height * 255.0, 0, 255).astype(np.uint8)

    # Fill empty UV background with mean skin color for clean mipmaps
    bg = np.clip(base_col * 255.0, 0, 255).astype(np.uint8)
    alb_u8[~mask] = bg
    rgh_u8[~mask] = 128
    ao_u8[~mask] = 245

    # Normal map from heightfield
    hf = height
    dx = (np.roll(hf, -1, axis=1) - np.roll(hf, 1, axis=1)) * 2.4
    dy = (np.roll(hf, -1, axis=0) - np.roll(hf, 1, axis=0)) * 2.4
    nx = -dx
    ny = -dy
    nz = np.ones_like(hf)
    inv_l = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz)
    n_u8 = np.stack([
        np.clip((nx * inv_l * 0.5 + 0.5) * 255.0, 0, 255),
        np.clip((ny * inv_l * 0.5 + 0.5) * 255.0, 0, 255),
        np.clip((nz * inv_l * 0.5 + 0.5) * 255.0, 0, 255),
    ], axis=2).astype(np.uint8)

    arm_u8 = np.stack([ao_u8, rgh_u8, np.zeros_like(ao_u8)], axis=2)
    return Image.fromarray(alb_u8), Image.fromarray(n_u8), Image.fromarray(arm_u8)


def bake_uniform_textures(size=512):
    rng = np.random.default_rng(777)
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    u = xx / size
    v = yy / size
    weave = (((xx.astype(int) % 3) == 0) ^ ((yy.astype(int) % 3) == 0)).astype(np.float32) * 0.015
    fold = np.array(Image.fromarray(np.clip(rng.normal(0.0, 1.0, (size // 8, size // 8)) * 45 + 128, 0, 255).astype(np.uint8)).resize((size, size), Image.BILINEAR), dtype=np.float32) / 255.0 - 0.5

    # Navy police uniform gabardine cloth (sRGB values decoded as sRGB in D3D11)
    alb = np.zeros((size, size, 3), dtype=np.float32)
    alb[:, :, 0] = 0.095 + weave + fold * 0.024
    alb[:, :, 1] = 0.132 + weave + fold * 0.028
    alb[:, :, 2] = 0.215 + weave + fold * 0.036

    h = 0.5 + weave * 3.5 + fold * 0.38
    dx = (np.roll(h, -1, axis=1) - np.roll(h, 1, axis=1)) * 2.0
    dy = (np.roll(h, -1, axis=0) - np.roll(h, 1, axis=0)) * 2.0
    nz = np.ones_like(h)
    inv_l = 1.0 / np.sqrt(dx * dx + dy * dy + nz * nz)
    n_u8 = np.stack([
        np.clip((-dx * inv_l * 0.5 + 0.5) * 255.0, 0, 255),
        np.clip((-dy * inv_l * 0.5 + 0.5) * 255.0, 0, 255),
        np.clip((nz * inv_l * 0.5 + 0.5) * 255.0, 0, 255),
    ], axis=2).astype(np.uint8)
    arm_u8 = np.stack([
        np.full((size, size), 240, dtype=np.uint8),
        np.full((size, size), 218, dtype=np.uint8),
        np.zeros((size, size), dtype=np.uint8),
    ], axis=2)

    Image.fromarray(np.clip(alb * 255, 0, 255).astype(np.uint8)).save(os.path.join(OUT_DIR, "uniform_albedo.png"))
    Image.fromarray(n_u8).save(os.path.join(OUT_DIR, "uniform_normal.png"))
    Image.fromarray(arm_u8).save(os.path.join(OUT_DIR, "uniform_arm.png"))


def bake_eye_textures():
    img = Image.open(os.path.join(MH_DIR, "brown_eye.png")).convert("RGB").resize((512, 512), Image.LANCZOS)
    arr = np.array(img, dtype=np.float32) / 255.0
    yy, xx = np.mgrid[0:512, 0:512].astype(np.float32)
    # Enhance iris clarity + crisp dark limbal ring + subtle radial fibers for lifelike eyes
    lum = arr.mean(axis=2)
    iris_mask = (lum < 0.72) & (lum > 0.07)
    # Find center of iris pixels
    iy, ix = np.where(iris_mask)
    cy, cx = float(iy.mean()), float(ix.mean())
    r_iris = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2)
    r_max = float(np.percentile(r_iris[iris_mask], 96)) if np.any(iris_mask) else 64.0
    rn = r_iris / max(r_max, 1.0)
    limbal = iris_mask & (rn > 0.78)
    ang = np.arctan2(yy - cy, xx - cx)
    fibers = 0.90 + 0.14 * np.sin(ang * 38.0 + rn * 8.0)

    brown = arr.copy()
    brown[iris_mask] = np.clip(brown[iris_mask] * np.array([1.15, 0.98, 0.82]) * fibers[iris_mask, None], 0.0, 1.0)
    brown[limbal] *= 0.62
    Image.fromarray(np.clip(brown * 255, 0, 255).astype(np.uint8)).save(os.path.join(OUT_DIR, "eye_brown.png"))

    blue = arr.copy()
    blue[iris_mask, 0] *= 0.42
    blue[iris_mask, 1] = np.clip(blue[iris_mask, 1] * 0.94 + 0.06, 0.0, 1.0)
    blue[iris_mask, 2] = np.clip(blue[iris_mask, 2] * 1.65 + 0.18, 0.0, 1.0)
    blue[iris_mask] = np.clip(blue[iris_mask] * fibers[iris_mask, None], 0.0, 1.0)
    blue[limbal] *= 0.56
    Image.fromarray(np.clip(blue * 255, 0, 255).astype(np.uint8)).save(os.path.join(OUT_DIR, "eye_blue.png"))

    dark = arr.copy()
    dark[iris_mask] = np.clip(dark[iris_mask] * 0.72 * fibers[iris_mask, None], 0.0, 1.0)
    dark[limbal] *= 0.55
    Image.fromarray(np.clip(dark * 255, 0, 255).astype(np.uint8)).save(os.path.join(OUT_DIR, "eye_dark.png"))


def rotation_between(a, b):
    a = np.asarray(a, dtype=np.float64); b = np.asarray(b, dtype=np.float64)
    a /= max(np.linalg.norm(a), 1e-9); b /= max(np.linalg.norm(b), 1e-9)
    v = np.cross(a, b); c = float(np.dot(a, b)); k = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    if c < -0.9999:
        axis = np.cross(a, [0, 1, 0] if abs(a[1]) < 0.8 else [1, 0, 0]); axis /= np.linalg.norm(axis)
        return 2 * np.outer(axis, axis) - np.eye(3)
    return np.eye(3) + k + k @ k / (1.0 + c)


def rotation_z(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]], dtype=np.float64)


def rotation_y(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]], dtype=np.float64)


def relaxed_rig(joints):
    """Bake the A-pose out of the mesh and joints; animation starts at a neutral human pose."""
    rots = [np.eye(3) for _ in BONE_NAMES]
    for shoulder, elbow, wrist, side in [(10, 11, 12, 1), (14, 15, 16, -1)]:
        upper = joints[elbow] - joints[shoulder]
        fore = joints[wrist] - joints[elbow]
        target_upper = np.array([side * 0.28, -2.25, 0.09])
        rots[shoulder] = rotation_between(upper, target_upper)
        target_fore = np.array([side * 0.15, -2.00, 0.48])
        rots[elbow] = rotation_between(rots[shoulder] @ fore, target_fore) @ rots[shoulder]
        # The forearm rotation is local to the upper arm; replace with its relative rotation.
        rots[elbow] = rots[shoulder].T @ rots[elbow]
    for b, side in [(17, 1), (20, -1)]:
        rots[b] = rotation_z(-side * 0.065)
    for b, side in [(19, 1), (22, -1)]:
        rots[b] = rotation_y(-side * 0.055)

    global_m = [None] * len(joints)
    skin = [None] * len(joints)
    rest = [None] * len(joints)
    for b, par in enumerate(BONE_PARENTS):
        if par < 0:
            global_m[b] = np.eye(4); global_m[b][:3, 3] = joints[b]
        else:
            local = np.eye(4); local[:3, 3] = joints[b] - joints[par]; local[:3, :3] = rots[b]
            global_m[b] = global_m[par] @ local
        skin[b] = global_m[b].copy(); skin[b][:3, 3] -= global_m[b][:3, :3] @ joints[b]
        rest[b] = global_m[b][:3, 3]
    rest[0] = np.array([0.0, 0.0, 0.0])
    return skin, rest


def deform_rest(points, normals, indices, weights, matrices):
    out = np.zeros_like(points); nout = np.zeros_like(normals)
    for slot in range(4):
        b = indices[:, slot]
        w = weights[:, slot]
        for bone in range(len(matrices)):
            mask = (b == bone) & (w > 1e-6)
            if not np.any(mask): continue
            m = matrices[bone]
            out[mask] += (points[mask] @ m[:3, :3].T + m[:3, 3]) * w[mask, None]
            nout[mask] += (normals[mask] @ m[:3, :3].T) * w[mask, None]
    nout /= np.maximum(np.linalg.norm(nout, axis=1, keepdims=True), 1e-6)
    return out, nout


def main():
    print("Loading MakeHuman base.obj...")
    base_v, base_uv, groups = load_obj(os.path.join(MH_DIR, "base.obj"))
    num_base_v = len(base_v)
    b_idx, b_wgt = build_bone_weights(num_base_v, os.path.join(MH_DIR, "default_weights.mhw"))

    with open(os.path.join(MH_DIR, "default.mhskel"), "r") as f:
        skel = json.load(f)

    # Load targets (macrodetails + asymmetries + expressions + 34 facial sculpt targets)
    targets = {}
    for name, rel in [
        ("cmy", "targets/macrodetails/caucasian-male-young.target"),
        ("cmo", "targets/macrodetails/caucasian-male-old.target"),
        ("amy", "targets/macrodetails/african-male-young.target"),
        ("asy", "targets/macrodetails/asian-male-young.target"),
        ("cfy", "targets/macrodetails/caucasian-female-young.target"),
        ("asym_eye", "targets/asym/asym-eye-1-l.target"),
        ("asym_nose", "targets/asym/asym-nose-1-r.target"),
        ("asym_jaw", "targets/asym/asym-jaw-1-l.target"),
        ("asym_mouth", "targets/asym/asym-mouth-1-r.target"),
        ("asym_cheek", "targets/asym/asym-cheek-1-l.target"),
        ("asym_ear", "targets/asym/asym-ear-1-l.target"),
        ("blink_l", "targets/expression/eye-left-closure.target"),
        ("blink_r", "targets/expression/eye-right-closure.target"),
        ("brow_l", "targets/expression/eyebrows-left-up.target"),
        ("brow_r", "targets/expression/eyebrows-right-up.target"),
        ("mouth_open", "targets/expression/mouth-open.target"),
        ("mouth_smile", "targets/expression/mouth-corner-puller.target"),
        ("h_square", "targets/head/head-square.target"),
        ("h_oval", "targets/head/head-oval.target"),
        ("h_diamond", "targets/head/head-diamond.target"),
        ("h_rect", "targets/head/head-rectangular.target"),
        ("h_invtri", "targets/head/head-invertedtriangular.target"),
        ("h_lean", "targets/head/head-fat-decr.target"),
        ("h_young", "targets/head/head-age-decr.target"),
        ("h_old", "targets/head/head-age-incr.target"),
        ("chin_wide", "targets/chin/chin-bones-incr.target"),
        ("chin_narrow", "targets/chin/chin-bones-decr.target"),
        ("chin_cleft", "targets/chin/chin-cleft-incr.target"),
        ("chin_tall", "targets/chin/chin-height-incr.target"),
        ("chk_l_hi", "targets/cheek/l-cheek-bones-incr.target"),
        ("chk_r_hi", "targets/cheek/r-cheek-bones-incr.target"),
        ("chk_l_lean", "targets/cheek/l-cheek-volume-decr.target"),
        ("chk_r_lean", "targets/cheek/r-cheek-volume-decr.target"),
        ("n_greek", "targets/nose/nose-greek-incr.target"),
        ("n_hump", "targets/nose/nose-hump-incr.target"),
        ("n_up", "targets/nose/nose-point-up.target"),
        ("n_down", "targets/nose/nose-point-down.target"),
        ("n_narrow", "targets/nose/nose-scale-horiz-decr.target"),
        ("n_wide", "targets/nose/nose-scale-horiz-incr.target"),
        ("n_deep", "targets/nose/nose-scale-depth-incr.target"),
        ("n_pinch", "targets/nose/nose-nostrils-width-decr.target"),
        ("eb_dn", "targets/eyebrows/eyebrows-angle-down.target"),
        ("eb_up", "targets/eyebrows/eyebrows-angle-up.target"),
        ("eb_low", "targets/eyebrows/eyebrows-trans-down.target"),
        ("m_cupid", "targets/mouth/mouth-cupidsbow-incr.target"),
        ("m_lowvol", "targets/mouth/mouth-lowerlip-volume-incr.target"),
        ("m_smileup", "targets/mouth/mouth-angles-up.target"),
        ("e_l_big", "targets/eyes/l-eye-scale-incr.target"),
        ("e_r_big", "targets/eyes/r-eye-scale-incr.target"),
        ("e_l_tilt", "targets/eyes/l-eye-corner2-up.target"),
        ("e_r_tilt", "targets/eyes/r-eye-corner2-up.target"),
    ]:
        targets[name] = load_target(os.path.join(MH_DIR, rel), num_base_v)

    blink_delta_all = targets["blink_l"] + targets["blink_r"]
    brow_delta_all = targets["brow_l"] + targets["brow_r"]
    mouth_delta_all = targets["mouth_open"] * 0.42 + targets["mouth_smile"] * 0.35

    # Load eyes_lowpoly.obj
    eye_v, eye_uv, eye_groups = load_obj(os.path.join(MH_DIR, "eyes_lowpoly.obj"))
    eye_faces = []
    for gfs in eye_groups.values():
        eye_faces.extend(gfs)

    # 6 unmistakably distinct, expressive officer identities
    officer_specs = [
        {   # 0: Reception Officer (Square-jaw Caucasian, Greek nose, cleft chin, blue eyes, Peaked Police Cap)
            "seed": 101,
            "morphs": [
                ("cmy", 0.90), ("h_square", 0.55), ("h_lean", 0.35),
                ("chin_wide", 0.45), ("chin_cleft", 0.45),
                ("chk_l_hi", 0.40), ("chk_r_hi", 0.40),
                ("n_greek", 0.45), ("n_narrow", 0.25),
                ("eb_dn", 0.22), ("m_cupid", 0.25),
                ("asym_eye", 0.28), ("asym_cheek", 0.22),
            ],
            "skin_rgb": [0.78, 0.59, 0.48],
            "brow_rgb": [0.16, 0.12, 0.09],
            "hair_rgb": [0.15, 0.11, 0.08],
            "lip_tint": [0.88, 0.60, 0.60],
            "brow_arch": 0.036, "brow_thick": 0.034,
            "beard_style": "stubble", "stubble": 0.28, "age": 0.16, "brow_density": 0.88,
            "eye_tex": 1, "hair_style": 0, "hat": "peaked", "female": False, "height": 1.79,
        },
        {   # 1: Main Office Seated Detective (Diamond-face Asian/Hispanic, high cheekbones, neat mustache/goatee, jet black hair)
            "seed": 202,
            "morphs": [
                ("asy", 0.82), ("cmy", 0.18), ("h_diamond", 0.50), ("h_lean", 0.30),
                ("chk_l_hi", 0.62), ("chk_r_hi", 0.62), ("chk_l_lean", 0.30), ("chk_r_lean", 0.30),
                ("n_deep", 0.35), ("n_up", 0.18), ("e_l_tilt", 0.30), ("e_r_tilt", 0.30),
                ("m_cupid", 0.35), ("asym_jaw", 0.26), ("asym_mouth", 0.22),
            ],
            "skin_rgb": [0.68, 0.49, 0.37],
            "brow_rgb": [0.09, 0.08, 0.08],
            "hair_rgb": [0.07, 0.06, 0.07],
            "lip_tint": [0.85, 0.56, 0.56],
            "brow_arch": 0.042, "brow_thick": 0.036,
            "beard_style": "goatee", "stubble": 0.88, "age": 0.24, "brow_density": 0.92,
            "eye_tex": 2, "hair_style": 0, "hat": "none", "female": False, "height": 1.76,
        },
        {   # 2: Main Office Conversing A (Youthful inverted-triangle lean Caucasian, warm amber eyes, clean-shaven, Peaked Police Cap)
            "seed": 303,
            "morphs": [
                ("cmy", 0.92), ("h_invtri", 0.35), ("h_lean", 0.30), ("h_young", 0.15),
                ("chin_tall", 0.36), ("chin_narrow", 0.22),
                ("chk_l_hi", 0.48), ("chk_r_hi", 0.48),
                ("n_up", 0.25), ("n_narrow", 0.35), ("n_pinch", 0.30),
                ("m_lowvol", 0.28), ("m_smileup", 0.24),
                ("e_l_big", 0.08), ("e_r_big", 0.08),
                ("asym_nose", 0.22), ("asym_ear", 0.28),
            ],
            "skin_rgb": [0.82, 0.63, 0.54],
            "brow_rgb": [0.27, 0.20, 0.14],
            "hair_rgb": [0.28, 0.21, 0.14],
            "lip_tint": [0.90, 0.60, 0.62],
            "brow_arch": 0.048, "brow_thick": 0.030,
            "beard_style": "none", "stubble": 0.0, "age": 0.08, "brow_density": 0.82,
            "eye_tex": 0, "hair_style": 0, "hat": "peaked", "female": False, "height": 1.81,
        },
        {   # 3: Main Office Conversing B (Strong rectangular African-American, chiseled cheeks, crisp trimmed beard, close fade)
            "seed": 404,
            "morphs": [
                ("amy", 0.95), ("h_rect", 0.42), ("h_lean", 0.35),
                ("chin_wide", 0.40), ("chk_l_hi", 0.52), ("chk_r_hi", 0.52),
                ("chk_l_lean", 0.28), ("chk_r_lean", 0.28),
                ("n_wide", 0.18), ("m_lowvol", 0.28), ("eb_dn", 0.18),
                ("asym_cheek", 0.24), ("asym_eye", 0.20),
            ],
            "skin_rgb": [0.51, 0.35, 0.26],
            "brow_rgb": [0.09, 0.07, 0.06],
            "hair_rgb": [0.08, 0.07, 0.07],
            "lip_tint": [0.80, 0.54, 0.54],
            "brow_arch": 0.038, "brow_thick": 0.036,
            "beard_style": "trimmed_beard", "stubble": 0.85, "age": 0.20, "brow_density": 0.92,
            "eye_tex": 2, "hair_style": 2, "hat": "none", "female": False, "height": 1.86,
        },
        {   # 4: Senior Sergeant (Mature rectangular face, aquiline nose hump, silver-grey swept hair & mustache, steel-blue eyes)
            "seed": 505,
            "morphs": [
                ("cmo", 0.72), ("cmy", 0.28), ("h_rect", 0.38), ("h_old", 0.32),
                ("n_hump", 0.58), ("n_down", 0.32), ("n_deep", 0.30),
                ("chin_wide", 0.38), ("eb_low", 0.28), ("eb_dn", 0.20),
                ("asym_jaw", 0.32), ("asym_eye", 0.24),
            ],
            "skin_rgb": [0.75, 0.56, 0.47],
            "brow_rgb": [0.38, 0.36, 0.34],
            "hair_rgb": [0.46, 0.44, 0.42],
            "lip_tint": [0.86, 0.58, 0.58],
            "brow_arch": 0.032, "brow_thick": 0.038,
            "beard_style": "salt_mustache", "stubble": 0.86, "age": 0.75, "brow_density": 0.86,
            "eye_tex": 1, "hair_style": 1, "hat": "none", "female": False, "height": 1.78,
        },
        {   # 5: Corridor Patrol Officer (Oval-heart young female, large expressive eyes, delicate nose, cupid's bow lips, Patrol Cap)
            "seed": 606,
            "morphs": [
                ("cfy", 0.95), ("h_oval", 0.32), ("h_young", 0.10), ("h_lean", 0.18),
                ("chk_l_hi", 0.55), ("chk_r_hi", 0.55),
                ("n_narrow", 0.42), ("n_pinch", 0.38), ("n_up", 0.26),
                ("e_l_big", 0.08), ("e_r_big", 0.08), ("e_l_tilt", 0.12), ("e_r_tilt", 0.12),
                ("m_cupid", 0.46), ("m_lowvol", 0.34), ("m_smileup", 0.22),
                ("eb_up", 0.22), ("asym_eye", 0.16), ("asym_mouth", 0.18),
            ],
            "skin_rgb": [0.82, 0.64, 0.55],
            "brow_rgb": [0.16, 0.11, 0.09],
            "hair_rgb": [0.14, 0.10, 0.08],
            "lip_tint": [0.94, 0.58, 0.62],
            "brow_arch": 0.056, "brow_thick": 0.025,
            "beard_style": "none", "stubble": 0.0, "age": 0.06, "brow_density": 0.84,
            "eye_tex": 1, "hair_style": 3, "hat": "patrol", "female": True, "height": 1.72,
        },
    ]

    bake_uniform_textures()
    bake_eye_textures()

    # Joint vertex lists from default.mhskel
    joint_map = {
        "root": "root____head",
        "pelvis": "pelvis.L____head",
        "spine01": "spine04____head",
        "spine02": "spine02____head",
        "neck": "neck01____head",
        "head": "neck03____head",
        "jaw": "jaw____head",
        "eye.L": "eye.L____head",
        "eye.R": "eye.R____head",
        "clavicle.L": "clavicle.L____head",
        "upperarm.L": "upperarm01.L____head",
        "forearm.L": "lowerarm01.L____head",
        "hand.L": "wrist.L____head",
        "clavicle.R": "clavicle.R____head",
        "upperarm.R": "upperarm01.R____head",
        "forearm.R": "lowerarm01.R____head",
        "hand.R": "wrist.R____head",
        "thigh.L": "upperleg01.L____head",
        "calf.L": "lowerleg01.L____head",
        "foot.L": "foot.L____head",
        "thigh.R": "upperleg01.R____head",
        "calf.R": "lowerleg01.R____head",
        "foot.R": "foot.R____head",
    }

    body_faces = groups["body"]
    tights_faces = groups["helper-tights"]
    lash_faces = groups.get("helper-l-eyelashes-1", []) + groups.get("helper-r-eyelashes-1", [])
    teeth_faces = groups.get("helper-upper-teeth", []) + groups.get("helper-lower-teeth", [])

    # Pre-split g body into Skin (head, upper neck, hands/wrists) vs Uniform Shirt/Trousers/Boots
    wrist_l_base = base_v[skel["joints"]["wrist.L____head"]].mean(0)
    wrist_r_base = base_v[skel["joints"]["wrist.R____head"]].mean(0)
    elbow_l_base = base_v[skel["joints"]["lowerarm01.L____head"]].mean(0)
    elbow_r_base = base_v[skel["joints"]["lowerarm01.R____head"]].mean(0)
    arm_dir_l = wrist_l_base - elbow_l_base; arm_dir_l /= max(np.linalg.norm(arm_dir_l), 1e-5)
    arm_dir_r = wrist_r_base - elbow_r_base; arm_dir_r /= max(np.linalg.norm(arm_dir_r), 1e-5)

    def is_hand_vert(p):
        # The arm axis also projects onto the outer toes in the A-pose; restrict it to the upper body.
        if p[1] < 0.8: return False
        if float(np.dot(p - wrist_l_base, arm_dir_l)) > -0.06 and p[0] > 3.5: return True
        if float(np.dot(p - wrist_r_base, arm_dir_r)) > -0.06 and p[0] < -3.5: return True
        return False

    def skin_score(p):
        # Continuous U-shaped neckline; the front sits slightly lower than the back.
        neckline = min(5.85, 5.68 + 0.12 * (abs(p[0]) / 0.55) ** 2 + 0.05 * max(0.0, -p[2]) / 0.4)
        head = p[1] - neckline
        left = min(float(np.dot(p - wrist_l_base, arm_dir_l)) + 0.06, p[1] - 0.8, p[0] - 3.5)
        right = min(float(np.dot(p - wrist_r_base, arm_dir_r)) + 0.06, p[1] - 0.8, -p[0] - 3.5)
        return max(head, left, right)

    # Precompute invariant base landmarks for 1024x1024 face skin baker
    base_eye_l_lm = base_v[skel["joints"]["eye.L____head"]].mean(0)
    base_eye_r_lm = base_v[skel["joints"]["eye.R____head"]].mean(0)
    bf_mask = (np.abs(base_v[:, 0]) < 0.15) & (base_v[:, 1] > 6.7) & (base_v[:, 1] < 7.3)
    b_nose_idx = np.where(bf_mask)[0][np.argmax(base_v[bf_mask, 2])]
    base_nose_lm = base_v[b_nose_idx]
    base_mouth_lm = np.array([0.0, 6.66 + (base_nose_lm[1] - 6.95) * 0.5, base_nose_lm[2] - 0.25], dtype=np.float32)

    out_bin = os.path.join(OUT_DIR, "officers.bin")
    with open(out_bin, "wb") as bf:
        # Header: magic "BEO1", numOfficers=6, numBones=23
        bf.write(b"BEO1")
        bf.write(struct.pack("<II", len(officer_specs), len(BONE_NAMES)))
        bf.write(struct.pack("<23i", *BONE_PARENTS))

        for oi, spec in enumerate(officer_specs):
            print(f"Baking Officer {oi}...")
            v = base_v.copy()
            for tname, weight in spec["morphs"]:
                v += targets[tname] * weight

            # The MakeHuman source is an A-pose. Bake a relaxed human rest pose into geometry and joints.
            raw_joints = np.array([v[skel["joints"][joint_map[bn]]].mean(0) for bn in BONE_NAMES])
            rest_matrices, rest_joints = relaxed_rig(raw_joints)
            raw_normals = compute_vertex_normals(v, np.array([[f[0][0], f[1][0], f[2][0]] for f in body_faces if len(f) >= 3], dtype=np.int32))
            v, raw_normals = deform_rest(v, raw_normals, b_idx, b_wgt, rest_matrices)
            body_ids = list({vi for f in body_faces for vi, _ in f})
            y_floor = float(v[body_ids, 1].min())
            head_top = float(v[body_ids, 1].max())
            unit_scale = spec.get("height", 1.78) / max(head_top - y_floor, 1e-4)

            # Extract landmarks on morphed base mesh (for eyeball bone alignment), and use base landmarks for UV painting
            eye_l_pos = v[skel["joints"]["eye.L____head"]].mean(0)
            eye_r_pos = v[skel["joints"]["eye.R____head"]].mean(0)
            spec["eye_l"] = base_eye_l_lm
            spec["eye_r"] = base_eye_r_lm
            spec["nose_tip"] = base_nose_lm
            spec["mouth_c"] = base_mouth_lm

            # Compute body triangles for normal & UV rasterization
            body_tris = []
            for f in body_faces:
                if len(f) == 4:
                    body_tris.append((f[0], f[1], f[2]))
                    body_tris.append((f[0], f[2], f[3]))
                elif len(f) == 3:
                    body_tris.append((f[0], f[1], f[2]))
            body_tri_v = np.array([[a[0], b[0], c[0]] for a, b, c in body_tris], dtype=np.int32)
            body_tri_uv = np.array([[a[1], b[1], c[1]] for a, b, c in body_tris], dtype=np.int32)
            body_normals = compute_vertex_normals(v, body_tri_v)

            # Bake 1024x1024 anatomical facial/skin texture using invariant base_v coordinates for exact facial landmark lock!
            uv_pairs = [((a[0], b[0], c[0]), (a[1], b[1], c[1])) for a, b, c in body_tris]
            alb_img, nrm_img, arm_img = rasterize_face_skin_maps(uv_pairs, base_uv, base_v, body_normals, spec, size=1024)
            alb_img.save(os.path.join(OUT_DIR, f"officer_{oi}_face_albedo.png"))
            nrm_img.save(os.path.join(OUT_DIR, f"officer_{oi}_face_normal.png"))
            arm_img.save(os.path.join(OUT_DIR, f"officer_{oi}_face_arm.png"))

            # Build combined vertex + index buffers for this officer:
            # Material IDs (matType stored in vertex or submesh):
            # 0 = Face/Skin (uses officer_X_face), 1 = Uniform Navy, 2 = Tactical Belt/Boots,
            # 3 = Metallic Badge, 4 = Eyeball (eye_tex), 5 = Hair/Lashes, 6 = Teeth
            out_verts = []
            out_indices = []

            def add_vertex(pos, norm, uv, bi4, bw4, blink3, brow3, mouth3, mat_id):
                idx = len(out_verts)
                # Convert MH 10cm units -> meters, bottom at Y=0
                pm = ((pos[0]) * unit_scale, (pos[1] - y_floor) * unit_scale, (pos[2]) * unit_scale)
                out_verts.append((
                    pm[0], pm[1], pm[2],
                    norm[0], norm[1], norm[2],
                    uv[0], 1.0 - uv[1],  # flip V for DirectX
                    int(bi4[0]), int(bi4[1]), int(bi4[2]), int(bi4[3]),
                    float(bw4[0]), float(bw4[1]), float(bw4[2]), float(bw4[3]),
                    blink3[0] * unit_scale, blink3[1] * unit_scale, blink3[2] * unit_scale,
                    brow3[0] * unit_scale, brow3[1] * unit_scale, brow3[2] * unit_scale,
                    mouth3[0] * unit_scale, mouth3[1] * unit_scale, mouth3[2] * unit_scale,
                    int(mat_id)
                ))
                return idx

            def add_tri(i0, i1, i2):
                p0 = np.array(out_verts[i0][:3], dtype=np.float32)
                p1 = np.array(out_verts[i1][:3], dtype=np.float32)
                p2 = np.array(out_verts[i2][:3], dtype=np.float32)
                n_avg = (np.array(out_verts[i0][3:6], dtype=np.float32) +
                         np.array(out_verts[i1][3:6], dtype=np.float32) +
                         np.array(out_verts[i2][3:6], dtype=np.float32))
                if np.dot(np.cross(p1 - p0, p2 - p0), n_avg) >= 0.0:
                    out_indices.extend([i0, i1, i2])
                else:
                    out_indices.extend([i0, i2, i1])

            # Split body triangles exactly at the neckline and wrist seams instead of assigning whole triangles.
            scores = np.array([skin_score(p) for p in base_v], dtype=np.float64)
            point_cache = {}

            def point_info(key):
                if key in point_cache: return point_cache[key]
                if len(key) == 2:
                    vi, ti = key
                    info = {"base": base_v[vi], "pos": v[vi], "normal": body_normals[vi], "uv": base_uv[ti],
                            "bi": b_idx[vi], "bw": b_wgt[vi], "blink": blink_delta_all[vi],
                            "brow": brow_delta_all[vi], "mouth": mouth_delta_all[vi], "score": scores[vi]}
                else:
                    ka, kb = key[1], key[2]
                    a, b = point_info(ka), point_info(kb)
                    t = a["score"] / (a["score"] - b["score"])
                    blend = lambda x, y: x * (1.0 - t) + y * t
                    weights = {}
                    for bone, weight in zip(a["bi"], a["bw"]):
                        if weight > 0: weights[int(bone)] = weights.get(int(bone), 0.0) + weight * (1.0 - t)
                    for bone, weight in zip(b["bi"], b["bw"]):
                        if weight > 0: weights[int(bone)] = weights.get(int(bone), 0.0) + weight * t
                    top = sorted(weights.items(), key=lambda x: (-x[1], x[0]))[:4]
                    total = sum(w for _, w in top)
                    bi = [bone for bone, _ in top] + [0] * (4 - len(top))
                    bw = [w / total for _, w in top] + [0.0] * (4 - len(top))
                    normal = blend(a["normal"], b["normal"])
                    normal /= max(np.linalg.norm(normal), 1e-6)
                    info = {"base": blend(a["base"], b["base"]), "pos": blend(a["pos"], b["pos"]),
                            "normal": normal, "uv": blend(a["uv"], b["uv"]), "bi": bi, "bw": bw,
                            "blink": blend(a["blink"], b["blink"]), "brow": blend(a["brow"], b["brow"]),
                            "mouth": blend(a["mouth"], b["mouth"]), "score": 0.0}
                point_cache[key] = info
                return info

            def edge_point(a, b):
                if point_info(a)["score"] == 0.0: return a
                if point_info(b)["score"] == 0.0: return b
                return ("edge", min(a, b), max(a, b))

            def clip_polygon(poly, positive):
                out = []
                prev = poly[-1]
                prev_in = (point_info(prev)["score"] >= 0.0) == positive
                for cur in poly:
                    cur_in = (point_info(cur)["score"] >= 0.0) == positive
                    if cur_in != prev_in:
                        p = edge_point(prev, cur)
                        if not out or out[-1] != p: out.append(p)
                    if cur_in and (not out or out[-1] != cur): out.append(cur)
                    prev, prev_in = cur, cur_in
                if len(out) > 1 and out[0] == out[-1]: out.pop()
                return [(out[0], out[i], out[i + 1]) for i in range(1, len(out) - 1)]

            skin_tris, cloth_tris, cloth_original_tris = [], [], []
            for a, b, c in body_tris:
                tri = (a, b, c)
                if any(scores[k[0]] < 0.0 for k in tri): cloth_original_tris.append(tri)
                skin_tris.extend(clip_polygon(tri, True))
                cloth_tris.extend(clip_polygon(tri, False))

            # A) Exposed Skin (Head, Neck, Hands) from g body
            skin_vert_cache = {}
            for tri in skin_tris:
                tri_out = []
                for key in tri:
                    if key not in skin_vert_cache:
                        p = point_info(key)
                        skin_vert_cache[key] = add_vertex(p["pos"], p["normal"], p["uv"], p["bi"], p["bw"],
                                                           p["blink"], p["brow"], p["mouth"], 0)
                    tri_out.append(skin_vert_cache[key])
                add_tri(tri_out[0], tri_out[1], tri_out[2])

            # B) Tailored Police Uniform Shell (Button-Down Shirt, Trousers, Boots + Garment Drape)
            adj = {}
            for a, b, c in cloth_original_tris:
                va, vb, vc = a[0], b[0], c[0]
                adj.setdefault(va, set()).update([vb, vc])
                adj.setdefault(vb, set()).update([va, vc])
                adj.setdefault(vc, set()).update([va, vb])

            # Precompute torso front envelope & straight-cut waist/hips to prevent naked contours
            chest_mask_b = (base_v[:, 1] > 2.8) & (base_v[:, 1] < 4.9) & (base_v[:, 2] > 0.25) & (np.abs(base_v[:, 0]) < 1.15)
            max_chest_z = float(v[chest_mask_b, 2].max()) if np.any(chest_mask_b) else 1.25

            cloth_pos = v.copy()
            for vi in adj.keys():
                pb = base_v[vi]
                py_b = pb[1]
                # Straight tailored uniform shirt & trouser thickness
                if py_b < -7.15:
                    extrude = 0.13  # leather boot shell
                elif py_b < 0.85:
                    extrude = 0.13  # tailored trousers; retain the original leg anatomy
                elif py_b < 2.6:
                    extrude = 0.15  # modest shirt blousing above duty belt
                elif py_b < 5.0:
                    extrude = 0.13  # shirt torso & shoulders
                else:
                    extrude = 0.10  # covered shoulder traps & neckline

                seam_blend = min(1.0, max(0.0, -scores[vi] / 0.15))
                p_out = v[vi] + body_normals[vi] * (extrude * seam_blend)

                # Gentle tailored front: preserve chest/rib anatomy, only soften extreme local detail.
                if 2.4 < py_b < 4.85 and pb[2] > 0.15 and abs(pb[0]) < 1.15:
                    band_z = max_chest_z + 0.10 - max(0.0, 3.0 - py_b) * 0.06 - (abs(pb[0]) ** 1.7) * 0.13
                    if p_out[2] < band_z:
                        p_out[2] = p_out[2] * 0.62 + band_z * 0.38

                # Avoid a pinched waist without flattening the natural hip/seat silhouette.
                if 0.65 < py_b < 2.65 and abs(pb[0]) < 1.20:
                    if pb[2] > 0.10:
                        p_out[2] = max(p_out[2], max_chest_z * 0.78)
                    if pb[2] < -0.15:
                        p_out[2] = min(p_out[2], -0.78)
                if -0.85 < py_b < 0.75 and pb[2] < -0.10 and abs(pb[0]) < 0.55:
                    p_out[2] = min(p_out[2], -0.91)
                if py_b < -7.15:
                    p_out[1] = max(p_out[1], y_floor + 0.015)

                cloth_pos[vi] = p_out

            # Light smoothing preserves anatomy and avoids collapsing shoulders, knees, and elbows.
            for it in range(4):
                nxt = cloth_pos.copy()
                for vi, nbrs in adj.items():
                    pb = base_v[vi]
                    if scores[vi] >= 0.0 or (pb[1] > 5.35 and abs(pb[0]) < 0.75) or pb[1] < -7.20 or is_hand_vert(pb):
                        continue
                    if abs(pb[0]) > 4.1:
                        continue
                    avg = np.mean(cloth_pos[list(nbrs)], axis=0)
                    w_nbr = 0.20 if (-0.5 < pb[1] < 5.0 and abs(pb[0]) < 1.65) else 0.15
                    nxt[vi] = cloth_pos[vi] * (1.0 - w_nbr) + avg * w_nbr
                cloth_pos = nxt

            # Guarantee NO cloth vertex sinks beneath the skin mesh away from the exact seams.
            for vi in adj.keys():
                if scores[vi] > -0.15: continue
                d_out = float(np.dot(cloth_pos[vi] - v[vi], body_normals[vi]))
                if d_out < 0.075:
                    cloth_pos[vi] += body_normals[vi] * (0.075 - d_out)

            cloth_tri_v = np.array([[a[0], b[0], c[0]] for a, b, c in cloth_original_tris], dtype=np.int32)
            cloth_normals = compute_vertex_normals(cloth_pos, cloth_tri_v)

            cloth_cache = {}
            for tri in cloth_tris:
                tri_out = []
                cy = sum(point_info(k)["base"][1] for k in tri) / 3.0
                if cy < -7.95:
                    mat_id = 8  # Rubber boot sole
                elif cy < -7.15:
                    mat_id = 7  # Leather tactical boot upper
                else:
                    mat_id = 1  # Navy police uniform shirt / trousers

                for point in tri:
                    key = (point, mat_id)
                    if key not in cloth_cache:
                        p = point_info(point)
                        if len(point) == 2:
                            vi = point[0]
                            pos_c = cloth_pos[vi]
                            blend = min(1.0, max(0.0, -scores[vi] / 0.15))
                            norm = body_normals[vi] * (1.0 - blend) + cloth_normals[vi] * blend
                            norm /= max(np.linalg.norm(norm), 1e-6)
                        else:
                            pos_c, norm = p["pos"], p["normal"]
                        cloth_cache[key] = add_vertex(pos_c, norm, p["uv"], p["bi"], p["bw"],
                                                      (0, 0, 0), (0, 0, 0), (0, 0, 0), mat_id)
                    tri_out.append(cloth_cache[key])
                add_tri(tri_out[0], tri_out[1], tri_out[2])

            # Helper: add oriented 3D box bound rigidly to a bone index
            def add_bone_box(center_mh, half_mh, bone_id, mat_id, yaw=0.0):
                cy_r, sy_r = math.cos(yaw), math.sin(yaw)
                corners = [(-1,-1,-1), (1,-1,-1), (1,1,-1), (-1,1,-1), (-1,-1,1), (1,-1,1), (1,1,1), (-1,1,1)]
                quads = [
                    ((4,5,6,7), (0,0,1)), ((1,0,3,2), (0,0,-1)),
                    ((5,1,2,6), (1,0,0)), ((0,4,7,3), (-1,0,0)),
                    ((7,6,2,3), (0,1,0)), ((0,1,5,4), (0,-1,0)),
                ]
                pts_w = []
                for sx, sy, sz in corners:
                    lx, ly, lz = sx * half_mh[0], sy * half_mh[1], sz * half_mh[2]
                    wx = center_mh[0] + lx * cy_r + lz * sy_r
                    wy = center_mh[1] + ly
                    wz = center_mh[2] - lx * sy_r + lz * cy_r
                    pts_w.append((wx, wy, wz))
                for (q0, q1, q2, q3), (nx, ny, nz) in quads:
                    nrm = (nx * cy_r + nz * sy_r, ny, -nx * sy_r + nz * cy_r)
                    uvs = [(0,0), (1,0), (1,1), (0,1)]
                    vi4 = [add_vertex(pts_w[qi], nrm, uvs[ui], [bone_id,0,0,0], [1,0,0,0], (0,0,0), (0,0,0), (0,0,0), mat_id)
                           for ui, qi in enumerate((q0, q1, q2, q3))]
                    add_tri(vi4[0], vi4[1], vi4[2])
                    add_tri(vi4[0], vi4[2], vi4[3])

            # C) 3D Police Uniform Details: Snug Structured Shirt Collar + Pointed Flaps + Undershirt + Ties + Badges + Duty Belt
            def surf_front(x_target, y_target, min_z=0.1):
                m = (np.abs(base_v[:, 0] - x_target) < 0.25) & (np.abs(base_v[:, 1] - y_target) < 0.25) & (base_v[:, 2] > min_z)
                if np.any(m):
                    cands = np.where(m)[0]
                    best = cands[np.argmax(cloth_pos[cands, 2])]
                    return cloth_pos[best], cloth_normals[best]
                return np.array([x_target, y_target, 1.3], dtype=np.float32), np.array([0, 0, 1], dtype=np.float32)

            # 1. Tailored Dress Shirt Collar Stand + Folded Collar Points flush onto chest (NO floating white block!)
            nk_m = (base_v[:, 1] > 5.55) & (base_v[:, 1] < 5.95) & (np.abs(base_v[:, 0]) < 0.65)
            if np.any(nk_m):
                nk_pts = v[nk_m]
                nk_c = nk_pts.mean(axis=0)
                rx_n = max(0.52, float((nk_pts[:, 0].max() - nk_pts[:, 0].min()) * 0.5))
                rz_n = max(0.53, float((nk_pts[:, 2].max() - nk_pts[:, 2].min()) * 0.5))
                col_segs = 26
                out_lo, out_hi, in_hi = [], [], []
                for s in range(col_segs + 1):
                    ang = (s / col_segs) * 2.0 * math.pi
                    ca, sa = math.cos(ang), math.sin(ang)
                    front_f = max(0.0, sa)
                    # Wide flared base embeds deeply into shoulders/clavicles so zero skin seam ever shows
                    p_olo = (nk_c[0] + rx_n * 1.72 * ca, nk_c[1] - 0.55 - front_f * 0.12, nk_c[2] + rz_n * 1.50 * sa + front_f * 0.08)
                    p_ohi = (nk_c[0] + rx_n * 1.18 * ca, nk_c[1] + 0.10 - front_f * 0.08, nk_c[2] + rz_n * 1.15 * sa)
                    p_ihi = (nk_c[0] + rx_n * 0.94 * ca, nk_c[1] + 0.09 - front_f * 0.08, nk_c[2] + rz_n * 0.94 * sa)
                    n_out = (ca, 0.22, sa)
                    n_top = (0.0, 1.0, 0.0)
                    out_lo.append(add_vertex(p_olo, n_out, (s / col_segs, 0.0), [3, 4, 0, 0], [0.65, 0.35, 0, 0], (0,0,0), (0,0,0), (0,0,0), 1))
                    out_hi.append(add_vertex(p_ohi, n_out, (s / col_segs, 0.8), [4, 0, 0, 0], [1.0, 0, 0, 0], (0,0,0), (0,0,0), (0,0,0), 1))
                    in_hi.append(add_vertex(p_ihi, n_top, (s / col_segs, 1.0), [4, 0, 0, 0], [1.0, 0, 0, 0], (0,0,0), (0,0,0), (0,0,0), 1))
                for s in range(col_segs):
                    add_tri(out_lo[s], out_lo[s + 1], out_hi[s])
                    add_tri(out_lo[s + 1], out_hi[s + 1], out_hi[s])
                    add_tri(out_hi[s], out_hi[s + 1], in_hi[s])
                    add_tri(out_hi[s + 1], in_hi[s + 1], in_hi[s])

                # Crisp folded front dress-shirt collar flaps hugging the chest surface beside the tie knot
                cf_c, _ = surf_front(0.0, 5.10)
                for sgn_c in (-1.0, 1.0):
                    cf_mid, _ = surf_front(sgn_c * 0.45, 4.95)
                    cf_side, _ = surf_front(sgn_c * 0.68, 5.20)
                    p_tl = (nk_c[0] + sgn_c * 0.14, nk_c[1] + 0.06, float(cf_c[2]) + 0.03)
                    p_tr = (cf_side[0], nk_c[1] - 0.12, float(cf_side[2]) + 0.05)
                    p_tip = (cf_mid[0], float(cf_mid[1]) - 0.20, float(cf_mid[2]) + 0.06)
                    n_lap = (sgn_c * 0.18, 0.24, 0.95)
                    vs_l = [add_vertex(p, n_lap, (0.5, 0.5), [3, 4, 0, 0], [0.75, 0.25, 0, 0], (0,0,0), (0,0,0), (0,0,0), 1) for p in (p_tl, p_tr, p_tip)]
                    add_tri(vs_l[0], vs_l[1], vs_l[2])
                    add_tri(vs_l[0], vs_l[2], vs_l[1])
                    # Brass collar pin
                    add_bone_box((p_tip[0] - sgn_c * 0.04, p_tip[1] + 0.10, p_tip[2] + 0.025), (0.042, 0.042, 0.022), 3, 3, yaw=sgn_c * 0.22)

            # 2. Dark Necktie & Front Button Placket (bound to chest spine02=3)
            tie_top, _ = surf_front(0.0, 5.10)
            tie_mid, _ = surf_front(0.0, 3.85)
            tie_bot, _ = surf_front(0.0, 2.55)
            add_bone_box((0.0, float(tie_top[1]) + 0.02, float(tie_top[2]) + 0.06), (0.115, 0.13, 0.065), 3, 2) # Tie knot
            add_bone_box((0.0, float(tie_mid[1]), float(tie_mid[2]) + 0.050), (0.115, 0.95, 0.038), 3, 2) # Tie blade
            add_bone_box((0.0, float(tie_bot[1]) + 0.10, float(tie_bot[2]) + 0.045), (0.10, 0.42, 0.036), 3, 2) # Tie tip

            # Two Breast Pockets + Pocket Buttons + Metallic Left-Chest Police Shield Badge
            for px_p in [-0.72, 0.72]:
                pc_p, pn_p = surf_front(px_p, 4.05)
                add_bone_box((pc_p[0], 3.92, float(pc_p[2]) + 0.03), (0.34, 0.34, 0.045), 3, 1, yaw=px_p * 0.16)
                add_bone_box((pc_p[0], 4.22, float(pc_p[2]) + 0.045), (0.35, 0.09, 0.050), 3, 1, yaw=px_p * 0.16) # Pocket flap
                add_bone_box((pc_p[0], 4.17, float(pc_p[2]) + 0.078), (0.042, 0.042, 0.025), 3, 3, yaw=px_p * 0.16) # Brass button

            # Nameplate right chest (Mat 3) + Police Shield Badge left chest (Mat 3)
            bc_n, _ = surf_front(-0.72, 4.46)
            add_bone_box((bc_n[0], 4.48, float(bc_n[2]) + 0.055), (0.24, 0.075, 0.025), 3, 3, yaw=-0.12) # Nameplate on wearer's right
            bc_b, _ = surf_front(0.74, 4.66)
            add_bone_box((bc_b[0], 4.68, float(bc_b[2]) + 0.065), (0.19, 0.23, 0.032), 3, 3, yaw=0.14)  # Shield badge on left chest

            # Shoulder Epaulettes (left=9, right=13)
            for sgn_e, eb_id in [(1.0, 9), (-1.0, 13)]:
                ep_m = (base_v[:, 1] > 4.9) & (base_v[:, 1] < 5.5) & (base_v[:, 0] * sgn_e > 0.75) & (base_v[:, 0] * sgn_e < 1.55)
                if np.any(ep_m):
                    ep_p = cloth_pos[ep_m]
                    top_p = ep_p[np.argmax(ep_p[:, 1])]
                    add_bone_box((top_p[0], top_p[1] + 0.03, top_p[2]), (0.34, 0.04, 0.16), eb_id, 1, yaw=0.0)

            # 3. 3D Leather Tactical Duty Belt + Silver Buckle + Right Holster + Left Radio Pouch (spine01=2 / pelvis=1)
            belt_m = (base_v[:, 1] > 0.65) & (base_v[:, 1] < 1.05) & (np.abs(base_v[:, 0]) < 1.5)
            if np.any(belt_m):
                bm_p = cloth_pos[belt_m]
                bx0, bx1 = float(bm_p[:, 0].min()) - 0.06, float(bm_p[:, 0].max()) + 0.06
                bz0, bz1 = float(bm_p[:, 2].min()) - 0.06, float(bm_p[:, 2].max()) + 0.06
                bc_x = (bx0 + bx1) * 0.5
                bc_z = (bz0 + bz1) * 0.5
                rx_b = (bx1 - bx0) * 0.5 + 0.04
                rz_b = (bz1 - bz0) * 0.5 + 0.04
                cy_belt = float(bm_p[:, 1].mean())
                segs_b = 20
                b_lo, b_hi = [], []
                for s in range(segs_b + 1):
                    ang = (s / segs_b) * 2.0 * math.pi
                    ca, sa = math.cos(ang), math.sin(ang)
                    px_b = bc_x + rx_b * ca
                    pz_b = bc_z + rz_b * sa
                    nrm = (ca, 0.0, sa)
                    b_lo.append(add_vertex((px_b, cy_belt - 0.18, pz_b), nrm, (s / segs_b, 0), [1, 0, 0, 0], [1, 0, 0, 0], (0,0,0), (0,0,0), (0,0,0), 2))
                    b_hi.append(add_vertex((px_b, cy_belt + 0.18, pz_b), nrm, (s / segs_b, 1), [1, 0, 0, 0], [1, 0, 0, 0], (0,0,0), (0,0,0), (0,0,0), 2))
                for s in range(segs_b):
                    add_tri(b_lo[s], b_lo[s + 1], b_hi[s])
                    add_tri(b_lo[s + 1], b_hi[s + 1], b_hi[s])
                # Silver Duty Belt Buckle (front center)
                add_bone_box((bc_x, cy_belt, bz1 + 0.05), (0.20, 0.19, 0.045), 1, 3)
                # Right-hip holster (bound to pelvis=1, x = -rx_b)
                add_bone_box((bx0 - 0.10, cy_belt - 0.36, bc_z + 0.06), (0.14, 0.44, 0.24), 1, 2)
                # Left-hip radio/cuff pouch
                add_bone_box((bx1 + 0.09, cy_belt - 0.04, bc_z + 0.12), (0.13, 0.24, 0.18), 1, 2)
                add_bone_box((bx1 + 0.08, cy_belt - 0.02, bc_z - 0.26), (0.12, 0.22, 0.16), 1, 2)

            # D) 3D Eyeballs (eyes_lowpoly.obj mapped into each officer's morphed eye sockets!)
            base_eye_l = base_v[skel["joints"]["eye.L____head"]].mean(0)
            base_eye_r = base_v[skel["joints"]["eye.R____head"]].mean(0)
            eye_tris = []
            for f in eye_faces:
                if len(f) == 4:
                    eye_tris.append((f[0], f[1], f[2]))
                    eye_tris.append((f[0], f[2], f[3]))
                elif len(f) == 3:
                    eye_tris.append((f[0], f[1], f[2]))
            eye_tri_v = np.array([[a[0], b[0], c[0]] for a, b, c in eye_tris], dtype=np.int32)
            eye_norms = compute_vertex_normals(eye_v, eye_tri_v)
            eye_cache = {}
            for a, b, c in eye_tris:
                is_left = (eye_v[a[0], 0] > 0.0)
                shift = (eye_l_pos - base_eye_l) if is_left else (eye_r_pos - base_eye_r)
                ebone = 7 if is_left else 8
                tri_out = []
                for vi, ti in (a, b, c):
                    key = (vi, ti)
                    if key not in eye_cache:
                        eye_cache[key] = add_vertex(
                            eye_v[vi] + shift, eye_norms[vi], eye_uv[ti],
                            [ebone, 0, 0, 0], [1, 0, 0, 0],
                            (0, 0, 0), (0, 0, 0), (0, 0, 0),
                            4
                        )
                    tri_out.append(eye_cache[key])
                add_tri(tri_out[0], tri_out[1], tri_out[2])

            # E) 3D Teeth (omit helper eyelashes; 1024x1024 face texture renders clean lashlines without z-fighting)
            for lset, mat_l in [(teeth_faces, 6)]:
                ltris = []
                for f in lset:
                    if len(f) == 4: ltris.extend([(f[0], f[1], f[2]), (f[0], f[2], f[3])])
                    elif len(f) == 3: ltris.append((f[0], f[1], f[2]))
                for a, b, c in ltris:
                    tri_out = []
                    for vi, ti in (a, b, c):
                        bone_use = [6, 0, 0, 0] if base_v[vi, 1] < 6.70 else [5, 0, 0, 0]
                        tri_out.append(add_vertex(
                            v[vi], body_normals[vi], base_uv[ti],
                            bone_use, [1, 0, 0, 0],
                            (0, 0, 0), (0, 0, 0), (0, 0, 0),
                            mat_l
                        ))
                    add_tri(tri_out[0], tri_out[1], tri_out[2])

            # F) Realistic Sculpted Hair Cap (smoothly wrapping forehead, temples, down behind/around ears, and nape)
            def hairline_y(px_h, pz_h, style_id):
                ear_side = min(1.0, max(0.0, (abs(px_h) - 0.46) / 0.28))
                if pz_h > 0.24:
                    h = 7.66 + (pz_h - 0.24) * 0.16 - ear_side * 0.62
                    if style_id == 1:
                        h += 0.08 * max(0.0, abs(px_h) - 0.25)
                    return h
                t_back = max(0.0, min(1.0, (pz_h + 0.40) / 0.64))
                return 6.42 + t_back * 0.66 - ear_side * 0.25

            hair_cache = {}
            style = spec["hair_style"]
            hat_type = spec.get("hat", "none")
            hc_m = v[skel["joints"]["head____head"]].mean(0)
            for a, b, c in body_tris:
                va, vb, vc = a[0], b[0], c[0]
                p_avg = (base_v[va] + base_v[vb] + base_v[vc]) / 3.0
                # Skip only outer auricle ear shell so hair flows cleanly behind & above ears without any bare notch
                if abs(p_avg[0]) > 0.87 and 6.82 < p_avg[1] < 7.42 and -0.18 < p_avg[2] < 0.20:
                    continue
                hl_y = hairline_y(p_avg[0], p_avg[2], style)
                in_sideburn = (abs(p_avg[0]) > 0.56 and 6.95 < p_avg[1] <= 7.65 and 0.10 <= p_avg[2] < 0.42)
                if not in_sideburn and p_avg[1] < hl_y:
                    continue
                if p_avg[1] < 6.36:
                    continue
                tri_out = []
                for vi, ti in (a, b, c):
                    if vi not in hair_cache:
                        n = body_normals[vi]
                        thick = 0.070 if style == 2 else (0.135 if style == 0 else 0.115)
                        hl_v = hairline_y(base_v[vi, 0], base_v[vi, 2], style)
                        dist_hl = max(0.0, base_v[vi, 1] - hl_v)
                        thick *= min(1.0, dist_hl * 2.5 + 0.24)
                        if hat_type != "none" and base_v[vi, 1] > 7.55:
                            thick *= 0.22  # flatten scalp hair under police cap so nothing clips crown
                        pos_h = v[vi] + n * thick
                        uv_h = (math.atan2(v[vi, 0] - hc_m[0], v[vi, 2] - hc_m[2]) / (2.0 * math.pi) + 0.5,
                                (base_v[vi, 1] - 6.3) / 2.4)
                        hair_cache[vi] = add_vertex(
                            pos_h, n, uv_h,
                            [5, 0, 0, 0], [1, 0, 0, 0],
                            (0, 0, 0), (0, 0, 0), (0, 0, 0),
                            5
                        )
                    tri_out.append(hair_cache[vi])
                add_tri(tri_out[0], tri_out[1], tri_out[2])

            # Tied-back hair bun at nape for female officer (style 3)
            if style == 3:
                bun_c = np.array([hc_m[0], hc_m[1] - 0.10, hc_m[2] - 0.98], dtype=np.float32)
                segs_u, stacks_u = 12, 8
                b_rings = []
                for st in range(stacks_u + 1):
                    phi = (st / stacks_u) * math.pi
                    row = []
                    for sg in range(segs_u + 1):
                        th = (sg / segs_u) * 2.0 * math.pi
                        nx = math.sin(phi) * math.cos(th)
                        ny = math.cos(phi)
                        nz = math.sin(phi) * math.sin(th)
                        p_b = (bun_c[0] + nx * 0.28, bun_c[1] + ny * 0.24, bun_c[2] + nz * 0.24)
                        row.append(add_vertex(p_b, (nx, ny, nz), (sg / segs_u, st / stacks_u), [5,0,0,0], [1,0,0,0], (0,0,0), (0,0,0), (0,0,0), 5))
                    b_rings.append(row)
                for st in range(stacks_u):
                    for sg in range(segs_u):
                        add_tri(b_rings[st][sg], b_rings[st][sg+1], b_rings[st+1][sg])
                        add_tri(b_rings[st][sg+1], b_rings[st+1][sg+1], b_rings[st+1][sg])

            # G) Police Headgear ("peaked" service cap for Officers 0 & 2, "patrol" cap for Officer 5)
            if hat_type != "none":
                skull_top_y = float(v[list({vi for f in body_faces for vi, _ in f}), 1].max())
                hc = v[skel["joints"]["head____head"]].mean(0)
                brim_y = skull_top_y - 0.78
                skull_m = (v[:, 1] > brim_y - 0.10) & (v[:, 1] < brim_y + 0.28) & (np.abs(v[:, 0]) < 0.84)
                s_pts = v[skull_m] if np.any(skull_m) else np.array([hc])
                sc_x = float((s_pts[:, 0].min() + s_pts[:, 0].max()) * 0.5)
                sc_z = float((s_pts[:, 2].min() + s_pts[:, 2].max()) * 0.5)
                sr_x = max(0.71, float((s_pts[:, 0].max() - s_pts[:, 0].min()) * 0.5) + 0.035)
                sr_z = max(0.80, float((s_pts[:, 2].max() - s_pts[:, 2].min()) * 0.5) + 0.035)

                if hat_type == "peaked":
                    # Classic Police Peaked Service Cap: glossy black strap band, flared front navy crown, curved leather visor & gold shield
                    segs = 22
                    # Band bottom, band top (black leather mat=2), flared crown bell, flat-tilted top (navy mat=1)
                    band_rings = [(0.99, 0.0, 2), (1.00, 0.20, 2)]
                    crown_rings = [(1.00, 0.20), (1.055, 0.43), (1.02, 0.69), (0.62, 0.83), (0.0, 0.86)]

                    b_rows = []
                    for scale_r, dy, m_id in band_rings:
                        row = []
                        for s in range(segs + 1):
                            ang = (s / segs) * 2.0 * math.pi
                            ca, sa = math.cos(ang), math.sin(ang)
                            px_c = sc_x + sr_x * scale_r * ca
                            pz_c = sc_z + sr_z * scale_r * sa
                            py_c = brim_y + dy
                            nrm = np.array([ca, 0.08, sa], dtype=np.float32); nrm /= np.linalg.norm(nrm)
                            row.append(add_vertex((px_c, py_c, pz_c), nrm, (s / segs, dy), [5,0,0,0], [1,0,0,0], (0,0,0), (0,0,0), (0,0,0), m_id))
                        b_rows.append(row)
                    for s in range(segs):
                        add_tri(b_rows[0][s], b_rows[0][s+1], b_rows[1][s])
                        add_tri(b_rows[0][s+1], b_rows[1][s+1], b_rows[1][s])

                    c_rows = []
                    for scale_r, dy in crown_rings:
                        row = []
                        for s in range(segs + 1):
                            ang = (s / segs) * 2.0 * math.pi
                            ca, sa = math.cos(ang), math.sin(ang)
                            front_lift = max(0.0, sa) * 0.10 if dy > 0.30 else 0.0
                            px_c = sc_x + sr_x * scale_r * ca
                            pz_c = sc_z + sr_z * scale_r * sa
                            py_c = brim_y + dy + front_lift
                            nrm = np.array([ca * scale_r, 0.35 + dy, sa * scale_r], dtype=np.float32)
                            nrm /= max(np.linalg.norm(nrm), 1e-5)
                            row.append(add_vertex((px_c, py_c, pz_c), nrm, (s / segs, dy), [5,0,0,0], [1,0,0,0], (0,0,0), (0,0,0), (0,0,0), 1))
                        c_rows.append(row)
                    for ri in range(len(crown_rings) - 1):
                        for s in range(segs):
                            add_tri(c_rows[ri][s], c_rows[ri][s+1], c_rows[ri+1][s])
                            add_tri(c_rows[ri][s+1], c_rows[ri+1][s+1], c_rows[ri+1][s])

                    # Bold gold police cap shield emblem centered on raised front crown (Mat 3)
                    add_bone_box((sc_x, brim_y + 0.38, sc_z + sr_z * 1.075), (0.14, 0.17, 0.025), 5, 3)
                    # Curved glossy black leather peak visor (+Z)
                    for s in range(10):
                        a0 = -0.82 + (s / 10.0) * 1.64
                        a1 = -0.82 + ((s + 1) / 10.0) * 1.64
                        p0 = (sc_x + sr_x * 0.96 * math.sin(a0), brim_y + 0.02, sc_z + sr_z * 0.98 * math.cos(a0))
                        p1 = (sc_x + sr_x * 0.96 * math.sin(a1), brim_y + 0.02, sc_z + sr_z * 0.98 * math.cos(a1))
                        p2 = (sc_x + sr_x * 1.08 * math.sin(a1), brim_y - 0.12, sc_z + sr_z * 1.43 * math.cos(a1))
                        p3 = (sc_x + sr_x * 1.08 * math.sin(a0), brim_y - 0.12, sc_z + sr_z * 1.43 * math.cos(a0))
                        q = [add_vertex(p, (0, 1, 0.25), (0.5, 0.5), [5, 0, 0, 0], [1, 0, 0, 0], (0,0,0), (0,0,0), (0,0,0), 2) for p in (p0, p1, p2, p3)]
                        out_indices.extend([q[0], q[1], q[2], q[0], q[2], q[3], q[0], q[2], q[1], q[0], q[3], q[2]])
                else:
                    # Tactical Police Patrol Cap (Officer 5)
                    segs = 20
                    rings = [(1.00, 0.0), (1.015, 0.20), (0.92, 0.48), (0.52, 0.72), (0.0, 0.82)]
                    ring_ids = []
                    for scale_r, dy in rings:
                        row = []
                        for s in range(segs + 1):
                            ang = (s / segs) * 2.0 * math.pi
                            ca, sa = math.cos(ang), math.sin(ang)
                            px_c = sc_x + sr_x * scale_r * ca
                            pz_c = sc_z + sr_z * scale_r * sa
                            py_c = brim_y + dy
                            nrm = np.array([ca * scale_r, 0.35 + dy, sa * scale_r], dtype=np.float32)
                            nrm /= max(np.linalg.norm(nrm), 1e-5)
                            row.append(add_vertex((px_c, py_c, pz_c), nrm, (s / segs, dy + 0.2), [5,0,0,0], [1,0,0,0], (0,0,0), (0,0,0), (0,0,0), 1))
                        ring_ids.append(row)
                    for ri in range(len(rings) - 1):
                        for s in range(segs):
                            add_tri(ring_ids[ri][s], ring_ids[ri][s + 1], ring_ids[ri + 1][s])
                            add_tri(ring_ids[ri][s + 1], ring_ids[ri + 1][s + 1], ring_ids[ri + 1][s])
                    add_bone_box((sc_x, brim_y + 0.24, sc_z + sr_z * 1.025), (0.10, 0.12, 0.025), 5, 3)
                    for s in range(8):
                        a0 = -0.75 + (s / 8.0) * 1.50
                        a1 = -0.75 + ((s + 1) / 8.0) * 1.50
                        p0 = (sc_x + sr_x * 0.94 * math.sin(a0), brim_y + 0.01, sc_z + sr_z * 0.98 * math.cos(a0))
                        p1 = (sc_x + sr_x * 0.94 * math.sin(a1), brim_y + 0.01, sc_z + sr_z * 0.98 * math.cos(a1))
                        p2 = (sc_x + sr_x * 1.06 * math.sin(a1), brim_y - 0.10, sc_z + sr_z * 1.40 * math.cos(a1))
                        p3 = (sc_x + sr_x * 1.06 * math.sin(a0), brim_y - 0.10, sc_z + sr_z * 1.40 * math.cos(a0))
                        q = [add_vertex(p, (0, 0.32, 0.94), (0.5, 0.5), [5, 0, 0, 0], [1, 0, 0, 0], (0,0,0), (0,0,0), (0,0,0), 2) for p in (p0, p1, p2, p3)]
                        out_indices.extend([q[0], q[1], q[2], q[0], q[2], q[3], q[0], q[2], q[1], q[0], q[3], q[2]])

            # Compute rest joint positions in meters, matching the baked relaxed mesh.
            joints_m = []
            for bi, jp in enumerate(rest_joints):
                if bi == 0:
                    joints_m.append((0.0, 0.0, 0.0))
                else:
                    joints_m.append((jp[0] * unit_scale, (jp[1] - y_floor) * unit_scale, jp[2] * unit_scale))

            # Write officer binary chunk
            bf.write(struct.pack("<IIII", len(out_verts), len(out_indices), spec["eye_tex"], 0))
            bf.write(struct.pack("<3f", *spec["hair_rgb"]))
            for jm in joints_m:
                bf.write(struct.pack("<3f", *jm))
            for vt in out_verts:
                bf.write(struct.pack("<8f4B13fI", *vt))
            bf.write(struct.pack(f"<{len(out_indices)}I", *out_indices))
            print(f"  Officer {oi}: {len(out_verts)} verts, {len(out_indices)//3} tris")

    print("Done! Saved to", OUT_DIR)


if __name__ == "__main__":
    main()
