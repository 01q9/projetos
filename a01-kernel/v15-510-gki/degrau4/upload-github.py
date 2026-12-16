#!/usr/bin/env python3
"""Sobe source/docs do degrau 4 pro 01q9/projetos (a01-kernel/v15-510-gki/).
Sem binário, sem deletar nada: PUT contents com sha atual quando existe."""
import base64, json, pathlib, subprocess, sys, tempfile

ROOT = pathlib.Path.home() / "workspace/a01-kernel-510-gki"
HELPER = pathlib.Path.home() / "workspace/custom-connectors/custom.github/bin/github_api.py"
BASE = "a01-kernel/v15-510-gki"

def call(*args):
    out = subprocess.run(["python3", str(HELPER), *args],
                         capture_output=True, text=True, timeout=180)
    return json.loads(out.stdout)

def put(local: pathlib.Path, dest: str):
    data = local.read_bytes()
    assert len(data) < 900_000, (local, len(data))
    cur = call("get", f"/repos/01q9/projetos/contents/{dest}")
    payload = {"message": f"a01-kernel v15-510-gki degrau4: {dest.split('/')[-1]}",
               "content": base64.b64encode(data).decode()}
    if cur["status"] == 200:
        if cur["body"]["size"] == len(data):
            # confere conteúdo via blob sha git
            import hashlib
            blob = b"blob " + str(len(data)).encode() + b"\0" + data
            if hashlib.sha1(blob).hexdigest() == cur["body"]["sha"]:
                print("skip (igual)", dest); return
        payload["sha"] = cur["body"]["sha"]
    with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False) as f:
        json.dump(payload, f); tmp = f.name
    res = call("put-json", f"/repos/01q9/projetos/contents/{dest}", tmp)
    print(res["status"], dest)
    if res["status"] not in (200, 201):
        print(json.dumps(res)[:500]); sys.exit(1)

FILES = [
    (ROOT/"degrau4/a01q-510-degrau4.fragment", f"{BASE}/a01q-510-degrau4.fragment"),
    (ROOT/"degrau4/0004-degrau4-charging-pmi632-wifi.patch", f"{BASE}/degrau4/0004-degrau4-charging-pmi632-wifi.patch"),
    (ROOT/"degrau4/RELATORIO-DEGRAU4.md", f"{BASE}/degrau4/RELATORIO-DEGRAU4.md"),
    (ROOT/"degrau4/ROTEIRO-IDENTIDADE-4.9.md", f"{BASE}/degrau4/ROTEIRO-IDENTIDADE-4.9.md"),
    (ROOT/"degrau4/dts/msm8937.dtsi", f"{BASE}/degrau4/dts/msm8937.dtsi"),
    (ROOT/"degrau4/dts/sdm439.dtsi", f"{BASE}/degrau4/dts/sdm439.dtsi"),
    (ROOT/"degrau4/dts/samsung-a01q.dts", f"{BASE}/degrau4/dts/samsung-a01q.dts"),
    (ROOT/"degrau4/dts/pmi632.dtsi", f"{BASE}/degrau4/dts/pmi632.dtsi"),
    (ROOT/"degrau4/integrate-degrau4.py", f"{BASE}/degrau4/integrate-degrau4.py"),
    (ROOT/"degrau4/repack-510-degrau4.py", f"{BASE}/degrau4/repack-510-degrau4.py"),
    (ROOT/"degrau4/upload-github.py", f"{BASE}/degrau4/upload-github.py"),
]
if __name__ == "__main__":
    for local, dest in FILES:
        put(local, dest)
    print("upload ok")
