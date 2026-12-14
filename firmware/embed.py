# 编译时打包仓库内的同一份平台与工作台，不维护第二套网页。
Import("env")
import gzip
from pathlib import Path
root = Path(env["PROJECT_DIR"]).parent
target = Path(env.subst("$BUILD_DIR"))
target.mkdir(parents=True, exist_ok=True)
with (target / "pages.h").open("w") as out:
    for name, file in [("dashboard", next(root.glob("光*.html"))), ("lab", root/"tools/lab/index.html")]:
        data = gzip.compress(file.read_bytes(), mtime=0)
        out.write("static const uint8_t %s[] PROGMEM = {%s};\n" % (name, ",".join(map(str,data))))
env.Append(CPPPATH=[str(target)])
