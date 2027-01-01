"""python assets/get.py   downloads the free (CC0) scans of Poly Haven that the scenes use to assets/NAME/. Finished files are left alone, sizes and md5 are checked."""
import concurrent.futures as cf, hashlib, json, os, urllib.request
HERE = os.path.dirname(os.path.abspath(__file__))
MODELS = "fir_tree_01 fir_sapling_medium tree_small_02 island_tree_02 dead_tree_trunk_02 coastal_cliff_01 coastal_cliff_02 coastal_cliff_04 rock_face_01 rock_face_02 rock_face_03 mountainside grass_medium_01 fern_02 shrub_03 shrub_04 gothic_statue".split()
TEXTURES = "rock_face rock_face_03 cliff_side marble_cliff_04 mossy_rock rock_pitted_mossy aerial_grass_rock forest_ground_05 castle_wall_slates medieval_blocks_05 medieval_wall_02 mossy_stone_wall defense_wall roof_slates_02 roof_slates_03 grey_roof_tiles_02".split()
SKIES = "kloppenheim_07_puresky overcast_soil_puresky kloofendal_overcast_puresky snow_field_2_puresky".split()
def web(u): return urllib.request.urlopen(urllib.request.Request(u, headers={"User-Agent": "generic-client/1.0"}), timeout=600).read()
def one(job):
    path, f = job
    if not (os.path.exists(path) and os.path.getsize(path) == f["size"]):
        assert f["url"].startswith("https://dl.polyhaven.org/"), f["url"]
        os.makedirs(os.path.dirname(path), exist_ok=True); b = web(f["url"]); assert hashlib.md5(b).hexdigest() == f["md5"], path; open(path, "wb").write(b)
    return f["size"]
jobs = []
for a in MODELS:
    x = json.loads(web("https://api.polyhaven.com/files/" + a))["blend"]["2k"]["blend"]; jobs.append((f"{HERE}/{a}/{a}.blend", x)); jobs += [(f"{HERE}/{a}/{k}", v) for k, v in x["include"].items()]
for a in TEXTURES:
    d = json.loads(web("https://api.polyhaven.com/files/" + a))
    for k in ("Diffuse", "nor_gl", "Rough", "Displacement", "AO"):
        x = d[k].get("4k") or d[k]["2k"]; jobs.append((f"{HERE}/{'t_' + a}/{k}.jpg", x.get("jpg") or x["png"]))
for a in SKIES: jobs.append((f"{HERE}/sky/{a}.hdr", json.loads(web("https://api.polyhaven.com/files/" + a))["hdri"]["16k"]["hdr"]))
assert all(".." not in p for p, _ in jobs)
with cf.ThreadPoolExecutor(6) as ex: print(len(jobs), "files", round(sum(ex.map(one, jobs)) / 1e6), "MB")
