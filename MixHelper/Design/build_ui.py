# Arma MixHelper/UI/index.html desde Design/src.html (fuentes e imágenes embebidas en base64).
# Uso: python3 MixHelper/Design/build_ui.py
import base64, json, os

D = os.path.dirname(os.path.abspath(__file__))
b64 = lambda p: base64.b64encode(open(os.path.join(D, p), "rb").read()).decode()

s = open(os.path.join(D, "src.html"), encoding="utf-8").read()
s = s.replace("__PS2P__", b64("fonts/PressStart2P.woff2"))
s = s.replace("__VT323__", b64("fonts/VT323.woff2"))

imgs = {}
for k in ["kick", "snare", "toms", "oh", "room", "bajo", "guitarra", "voz", "keys"]:
    imgs[k] = "data:image/jpeg;base64," + b64(f"img/{k}.jpg")
s = s.replace("/*__IMGS__*/", "const IMGS=" + json.dumps(imgs) + ";")

open(os.path.join(D, "..", "UI", "index.html"), "w", encoding="utf-8").write(s)
print("UI/index.html listo")
