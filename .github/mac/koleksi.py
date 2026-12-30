# Koleksi scene contoh dan pengaturan OBS untuk uji otomatis di Mac.
import json, math, os, struct, sys, wave
cfg, hasil = sys.argv[1], sys.argv[2]
wav = os.path.join(hasil, "bicara.wav")
with wave.open(wav, "wb") as w:
    w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)
    w.writeframes(b"".join(struct.pack("<hh", *([int(8000 * math.sin(i * 0.03) * (i // 24000 % 2))] * 2)) for i in range(48000 * 8)))

def src(id, name, uuid, settings, **more):
    return dict(id=id, versioned_id=id, name=name, uuid=uuid, settings=settings, mixers=255, volume=1.0,
                enabled=True, muted=False, balance=0.5, monitoring_type=0, **more)
def item(n, name, uuid):
    return dict(id=n, name=name, source_uuid=uuid, visible=True, locked=False, rot=0.0, pos=dict(x=0.0, y=0.0),
                scale=dict(x=1.0, y=1.0), align=5, bounds_type=0, bounds_align=0, bounds=dict(x=0.0, y=0.0))
def color(name, uuid, c):
    return src("color_source_v3", name, uuid, dict(color=c, width=1280, height=720))
def scene(name, uuid, *items):
    return src("scene", name, uuid, dict(id_counter=len(items), custom_size=False, items=list(items)))
U = ["00000000-0000-4000-8000-00000000000%d" % i for i in range(6)]
data = dict(
    name="Uji", current_scene="Utama", current_program_scene="Utama", scene_order=[dict(name="Utama"), dict(name="Slide")],
    sources=[color("Kamera Depan", U[0], 0xFF7A8F1B), color("Kamera Sisi", U[1], 0xFF3C5AC8),
             src("ffmpeg_source", "Mic Kajian", U[2], dict(local_file=wav, looping=True)),
             scene("Utama", U[3], item(1, "Kamera Depan", U[0]), item(2, "Mic Kajian", U[2])),
             scene("Slide", U[4], item(1, "Kamera Sisi", U[1]))],
    modules={"el-qurra-studio": dict(folder=os.path.join(hasil, "rekaman"), encoder="auto", quality="balanced", guide=U[2],
             min_free_gb=1, iso_sources=[dict(uuid=U[0]), dict(uuid=U[1])],
             outputs=[dict(name="Proyektor", scene=U[4], screen="")])})
os.makedirs(cfg + "/basic/scenes", exist_ok=True)
json.dump(data, open(cfg + "/basic/scenes/Uji.json", "w"))
ini = """[General]
FirstRun=true
MacOSPermissionsDialogLastShown=99
Pre31Migrated=true
Language=id-ID
EnableAutoUpdates=false

[Basic]
SceneCollection=Uji
SceneCollectionFile=Uji
"""
for n in ("global.ini", "user.ini"):
    open(os.path.join(cfg, n), "w").write(ini)
