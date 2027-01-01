#!/usr/bin/env python3
"""
Inspecciona las 3 fuentes obligatorias del Director de Motor en FX STUDIO:
  1. REPOSITORIO (Git / código fuente en aroonvaldes-star/FX-STUDIO)
  2. DEV_LOCAL   (carpeta local o paquete .zip, p. ej. FXStudioWPF-win-x64.zip)
  3. GRAPHIFY    (graphify-out/graph.json y GRAPH_REPORT.md)

Uso:
  python3 inspeccionar_fuentes.py --motor wpf-sync --dev-local /ruta/FXStudioWPF-win-x64.zip
  python3 inspeccionar_fuentes.py --motor all
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path
from typing import Any

TEXT_EXTS = {
    ".py", ".cs", ".xaml", ".axaml", ".csproj", ".cpp", ".cc", ".c", ".h", ".hpp",
    ".js", ".ts", ".mjs", ".html", ".css", ".json", ".xml", ".yml", ".yaml",
    ".ps1", ".bat", ".sh", ".rs", ".toml", ".gradle", ".java", ".kt", ".md", ".txt",
}
NOISE_SEGMENTS = {".git", "node_modules", "bin", "obj", "target", "__pycache__", ".gradle", "build"}
MARKER_RE = re.compile(r"(?:(?://|#|<!--|\*)\s*TODO\b|\bTODO\s*[:(]|\b(?:FIXME|HACK|XXX|NotImplementedError|NotImplementedException)\b)")


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def is_noise_path(rel_posix: str) -> bool:
    parts = Path(rel_posix).parts
    return any(part in NOISE_SEGMENTS for part in parts)


def run_git(repo_root: Path, *args: str) -> str:
    try:
        res = subprocess.run(
            ["git", "-C", str(repo_root), *args],
            capture_output=True,
            text=True,
            check=True,
            timeout=10,
        )
        return res.stdout.strip()
    except Exception:
        return "desconocido"


def collect_repo_files(repo_root: Path, rutas_repo: list[str]) -> list[Path]:
    files: list[Path] = []
    seen: set[Path] = set()
    for rel in rutas_repo:
        target = (repo_root / rel).resolve()
        if not target.exists():
            continue
        if target.is_file():
            if target not in seen:
                seen.add(target)
                files.append(target)
        elif target.is_dir():
            for p in sorted(target.rglob("*")):
                if not p.is_file():
                    continue
                rel_p = p.relative_to(repo_root).as_posix()
                if is_noise_path(rel_p):
                    continue
                if p not in seen:
                    seen.add(p)
                    files.append(p)
    return files


def scan_markers(path: Path, repo_root: Path) -> list[dict[str, Any]]:
    if path.suffix.lower() not in TEXT_EXTS:
        return []
    try:
        text = path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return []
    hits: list[dict[str, Any]] = []
    for idx, line in enumerate(text.splitlines(), start=1):
        m = MARKER_RE.search(line)
        if m:
            hits.append({
                "archivo": path.relative_to(repo_root).as_posix(),
                "linea": idx,
                "marcador": m.group(0).strip(),
                "extracto": line.strip()[:120],
            })
    return hits


def inspect_repositorio(repo_root: Path, motor: dict[str, Any]) -> dict[str, Any]:
    files = collect_repo_files(repo_root, motor["rutas_repo"])
    total_lines = 0
    markers: list[dict[str, Any]] = []
    missing_rutas = [r for r in motor["rutas_repo"] if not (repo_root / r).exists()]
    file_hashes: dict[str, str] = {}

    for p in files:
        rel = p.relative_to(repo_root).as_posix()
        try:
            raw = p.read_bytes()
            file_hashes[rel] = sha256_bytes(raw)
            if p.suffix.lower() in TEXT_EXTS:
                total_lines += raw.count(b"\n") + (1 if raw and not raw.endswith(b"\n") else 0)
                markers.extend(scan_markers(p, repo_root))
        except OSError:
            continue

    return {
        "estado": "OK" if not missing_rutas else "RUTAS_FALTANTES",
        "rama": run_git(repo_root, "rev-parse", "--abbrev-ref", "HEAD"),
        "commit": run_git(repo_root, "log", "-1", "--oneline"),
        "archivos_totales": len(files),
        "lineas_codigo_texto": total_lines,
        "rutas_faltantes": missing_rutas,
        "marcadores_pendientes_total": len(markers),
        "marcadores_muestra": markers[:15],
        "_hashes": file_hashes,
    }


def read_dev_local(dev_local_path: Path) -> tuple[dict[str, str], list[str]]:
    """Devuelve (mapa_relpath_a_sha256, lista_artefactos_ruido_detectados)."""
    clean_hashes: dict[str, str] = {}
    noise_files: list[str] = []

    if dev_local_path.is_file() and dev_local_path.suffix.lower() == ".zip":
        with zipfile.ZipFile(dev_local_path, "r") as zf:
            for info in zf.infolist():
                if info.is_dir():
                    continue
                norm = info.filename.replace("\\", "/").lstrip("./")
                if is_noise_path(norm):
                    noise_files.append(norm)
                    continue
                clean_hashes[norm] = sha256_bytes(zf.read(info.filename))
    elif dev_local_path.is_dir():
        for p in sorted(dev_local_path.rglob("*")):
            if not p.is_file():
                continue
            norm = p.relative_to(dev_local_path).as_posix()
            if is_noise_path(norm):
                noise_files.append(norm)
                continue
            clean_hashes[norm] = sha256_bytes(p.read_bytes())

    return clean_hashes, noise_files


def inspect_dev_local(
    dev_local_arg: str | None,
    motor: dict[str, Any],
    repo_hashes: dict[str, str],
) -> dict[str, Any]:
    candidate = dev_local_arg or os.environ.get("FX_STUDIO_DEV_LOCAL")
    if not candidate:
        return {
            "estado": "NO_PROPORCIONADO",
            "detalle": "Pasa --dev-local <carpeta_o_zip> o define FX_STUDIO_DEV_LOCAL para contrastar DEV_LOCAL.",
        }
    p = Path(candidate).expanduser().resolve()
    if not p.exists():
        return {"estado": "NO_ENCONTRADO", "ruta": str(p)}

    local_hashes, noise_files = read_dev_local(p)

    # Normalizar nombres del repo quitando el prefijo principal del motor (ej. wpf-app/)
    repo_norm: dict[str, tuple[str, str]] = {}
    prefixes = [r.rstrip("/") + "/" for r in motor["rutas_repo"] if not Path(r).suffix]
    for repo_rel, h in repo_hashes.items():
        short = repo_rel
        for pref in prefixes:
            if repo_rel.startswith(pref):
                short = repo_rel[len(pref):]
                break
        repo_norm[short] = (repo_rel, h)

    solo_dev_local: list[str] = []
    modificados: list[str] = []
    iguales: list[str] = []

    for loc_rel, loc_h in sorted(local_hashes.items()):
        if loc_rel in repo_norm:
            _, rep_h = repo_norm[loc_rel]
            if loc_h == rep_h:
                iguales.append(loc_rel)
            else:
                modificados.append(loc_rel)
        elif loc_rel in repo_hashes:
            if loc_h == repo_hashes[loc_rel]:
                iguales.append(loc_rel)
            else:
                modificados.append(loc_rel)
        else:
            solo_dev_local.append(loc_rel)

    solo_repo = sorted(k for k in repo_norm if k not in local_hashes)

    return {
        "estado": "OK",
        "ruta": str(p),
        "tipo": "zip" if p.is_file() else "directorio",
        "archivos_limpios_dev_local": len(local_hashes),
        "artefactos_ruido_detectados": len(noise_files),
        "ejemplo_ruido": noise_files[:10],
        "iguales": len(iguales),
        "modificados": modificados,
        "solo_en_dev_local": solo_dev_local,
        "solo_en_repositorio_total": len(solo_repo),
        "solo_en_repositorio_muestra": solo_repo[:20],
    }


def inspect_graphify(repo_root: Path, motor: dict[str, Any]) -> dict[str, Any]:
    graph_dir = repo_root / "graphify-out"
    graph_json = graph_dir / "graph.json"
    graph_report = graph_dir / "GRAPH_REPORT.md"
    cli_available = shutil.which("graphify") is not None

    if not graph_json.is_file():
        return {
            "estado": "NO_GENERADO",
            "cli_disponible": cli_available,
            "accion_recomendada": "pip install graphifyy && graphify ." if not cli_available else "graphify .",
            "nota": "Sin graphify-out/graph.json aún; el Director debe ejecutar fx-graphify-sync o usar análisis estático de respaldo.",
        }

    try:
        data = json.loads(graph_json.read_text(encoding="utf-8"))
    except Exception as exc:
        return {"estado": "ERROR_LECTURA", "detalle": str(exc)}

    nodes = data.get("nodes", [])
    links = data.get("links", data.get("edges", []))
    rutas = [r.rstrip("/") for r in motor["rutas_repo"]]

    motor_node_ids: set[str] = set()
    for n in nodes:
        src = str(n.get("source_file", n.get("file", n.get("path", "")))).replace("\\", "/")
        if any(src == r or src.startswith(r + "/") for r in rutas):
            nid = str(n.get("id", ""))
            if nid:
                motor_node_ids.add(nid)

    internal_edges = 0
    cross_edges = 0
    for e in links:
        s = str(e.get("source", ""))
        t = str(e.get("target", ""))
        in_s = s in motor_node_ids
        in_t = t in motor_node_ids
        if in_s and in_t:
            internal_edges += 1
        elif in_s or in_t:
            cross_edges += 1

    return {
        "estado": "ACTIVO",
        "cli_disponible": cli_available,
        "reporte_md_presente": graph_report.is_file(),
        "nodos_totales_repo": len(nodes),
        "aristas_totales_repo": len(links),
        "nodos_del_motor": len(motor_node_ids),
        "aristas_internas_motor": internal_edges,
        "aristas_cruzadas_otros_motores": cross_edges,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="Inspección de las 3 fuentes del Director de Motor (FX STUDIO).")
    parser.add_argument("--motor", default="all", help="ID del motor (o 'all' para todos).")
    parser.add_argument("--dev-local", default=None, help="Ruta a carpeta local o .zip de DEV_LOCAL.")
    parser.add_argument("--repo-root", default=None, help="Raíz del repositorio FX-STUDIO.")
    parser.add_argument("--json", action="store_true", help="Emitir salida en JSON puro.")
    args = parser.parse_args()

    script_path = Path(__file__).resolve()
    plugin_root = script_path.parents[3]
    repo_root = Path(args.repo_root).resolve() if args.repo_root else plugin_root.parents[2]
    config_path = plugin_root / "config" / "motores.json"

    cfg = json.loads(config_path.read_text(encoding="utf-8"))
    motores = cfg["motores"]
    if args.motor != "all":
        motores = [m for m in motores if m["id"] == args.motor]
        if not motores:
            valid = ", ".join(m["id"] for m in cfg["motores"])
            print(f"ERROR: Motor '{args.motor}' no existe. Motores válidos: {valid}", file=sys.stderr)
            return 2

    results: list[dict[str, Any]] = []
    for motor in motores:
        repo_info = inspect_repositorio(repo_root, motor)
        repo_hashes = repo_info.pop("_hashes")
        dev_info = inspect_dev_local(args.dev_local, motor, repo_hashes)
        graph_info = inspect_graphify(repo_root, motor)
        results.append({
            "motor_id": motor["id"],
            "nombre": motor["nombre"],
            "motores_relacionados": motor["motores_relacionados"],
            "REPOSITORIO": repo_info,
            "DEV_LOCAL": dev_info,
            "GRAPHIFY": graph_info,
        })

    if args.json:
        print(json.dumps({"proyecto": cfg["proyecto"], "resultados": results}, indent=2, ensure_ascii=False))
        return 0

    print(f"=== INSPECCIÓN 3 FUENTES — {cfg['proyecto']} ===")
    for item in results:
        print(f"\n[{item['motor_id']}] {item['nombre']}")
        print(f"  Motores relacionados : {', '.join(item['motores_relacionados'])}")
        r = item["REPOSITORIO"]
        print(f"  1. REPOSITORIO       : {r['estado']} | rama={r['rama']} | archivos={r['archivos_totales']} | líneas={r['lineas_codigo_texto']} | marcadores(TODO/FIXME)={r['marcadores_pendientes_total']}")
        d = item["DEV_LOCAL"]
        if d["estado"] == "OK":
            print(
                f"  2. DEV_LOCAL         : {d['estado']} ({d['tipo']}) | limpios={d['archivos_limpios_dev_local']} | "
                f"iguales={d['iguales']} | modificados={len(d['modificados'])} | "
                f"solo_dev_local={len(d['solo_en_dev_local'])} | ruido(bin/obj)={d['artefactos_ruido_detectados']}"
            )
            if d["modificados"]:
                print(f"     · Modificados     : {', '.join(d['modificados'][:8])}")
            if d["solo_en_dev_local"]:
                print(f"     · Solo DEV_LOCAL  : {', '.join(d['solo_en_dev_local'][:8])}")
        else:
            print(f"  2. DEV_LOCAL         : {d['estado']} ({d.get('detalle') or d.get('ruta')})")
        g = item["GRAPHIFY"]
        if g["estado"] == "ACTIVO":
            print(
                f"  3. GRAPHIFY          : {g['estado']} | nodos_motor={g['nodos_del_motor']} | "
                f"aristas_internas={g['aristas_internas_motor']} | aristas_cruzadas={g['aristas_cruzadas_otros_motores']}"
            )
        else:
            print(f"  3. GRAPHIFY          : {g['estado']} | acción={g.get('accion_recomendada', '')}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
