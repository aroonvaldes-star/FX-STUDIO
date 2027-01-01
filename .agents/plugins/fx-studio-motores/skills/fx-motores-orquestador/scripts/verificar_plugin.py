#!/usr/bin/env python3
"""
Valida la estructura, manifiesto, reglas, agentes, skills, enlaces y motores.json
del plugin Antigravity `fx-studio-motores`.
"""

from __future__ import annotations

import json
import py_compile
import re
import struct
import sys
from pathlib import Path

REQUIRED_ROLES = {
    "director-motor",
    "auditor-motor",
    "ingeniero-motor",
    "co1-integracion",
    "co2-calidad-cross",
}
REQUIRED_SOURCES = {"DEV_LOCAL", "REPOSITORIO", "GRAPHIFY"}


def fail(msg: str) -> None:
    print(f"FAIL: {msg}", file=sys.stderr)
    raise SystemExit(1)


def parse_frontmatter(md_path: Path) -> str:
    text = md_path.read_text(encoding="utf-8")
    m = re.match(r"^---\n(.*?)\n---\n", text, re.DOTALL)
    if not m:
        fail(f"Frontmatter YAML faltante o mal formado en {md_path}")
    return m.group(1)


def main() -> int:
    script_path = Path(__file__).resolve()
    plugin_root = script_path.parents[3]
    repo_root = plugin_root.parents[2]

    # 1. plugin.json
    manifest_path = plugin_root / "plugin.json"
    if not manifest_path.is_file():
        fail(f"Falta {manifest_path}")
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    for field in ["name", "displayName", "version", "description", "logo", "suggestedPrompts", "author"]:
        if not manifest.get(field):
            fail(f"plugin.json: falta campo requerido '{field}'")
    if not re.fullmatch(r"[a-z0-9]+(-[a-z0-9]+)*", manifest["name"]):
        fail(f"plugin.json: 'name' debe ser kebab-case, recibido {manifest['name']!r}")
    if len(manifest["description"]) > 160:
        fail(f"plugin.json: 'description' excede 160 caracteres ({len(manifest['description'])})")
    prompts = manifest["suggestedPrompts"]
    if not isinstance(prompts, list) or not (1 <= len(prompts) <= 3):
        fail("plugin.json: 'suggestedPrompts' debe tener entre 1 y 3 elementos")

    # 2. Logo PNG cuadrado >= 128x128
    logo = plugin_root / manifest["logo"]
    if not logo.is_file():
        fail(f"Logo faltante: {logo}")
    hdr = logo.read_bytes()[:26]
    if hdr[:8] != b"\x89PNG\r\n\x1a\n":
        fail("Logo no es un PNG válido")
    w, h = struct.unpack(">II", hdr[16:24])
    if w != h or w < 128:
        fail(f"Logo debe ser cuadrado y >=128x128, actual: {w}x{h}")

    # 3. rules/AGENTS.md (< 24,000 bytes)
    rules_md = plugin_root / "rules" / "AGENTS.md"
    if not rules_md.is_file():
        fail(f"Falta {rules_md}")
    if rules_md.stat().st_size > 24000:
        fail(f"rules/AGENTS.md supera el límite de 24,000 bytes ({rules_md.stat().st_size})")

    # 4. config/motores.json
    motores_path = plugin_root / "config" / "motores.json"
    if not motores_path.is_file():
        fail(f"Falta {motores_path}")
    cfg = json.loads(motores_path.read_text(encoding="utf-8"))
    if set(cfg.get("fuentes_director", {}).keys()) != REQUIRED_SOURCES:
        fail("motores.json: fuentes_director debe incluir DEV_LOCAL, REPOSITORIO y GRAPHIFY")
    role_ids = {r["id"] for r in cfg.get("roles_por_motor", [])}
    if role_ids != REQUIRED_ROLES:
        fail(f"motores.json: roles_por_motor incompletos: {role_ids}")
    motores = cfg.get("motores", [])
    if not motores:
        fail("motores.json: lista de motores vacía")
    motor_ids = {m["id"] for m in motores}
    for m in motores:
        for rel in m["motores_relacionados"]:
            if rel not in motor_ids:
                fail(f"motores.json: motor '{m['id']}' referencia motor inexistente '{rel}'")
        for ruta in m["rutas_repo"]:
            if not (repo_root / ruta).exists():
                fail(f"motores.json: ruta '{ruta}' del motor '{m['id']}' no existe en {repo_root}")

    # 5. agents/*.md
    agents_dir = plugin_root / "agents"
    found_agents: set[str] = set()
    for ag in sorted(agents_dir.glob("*.md")):
        fm = parse_frontmatter(ag)
        name_m = re.search(r"^name:\s*([^\s]+)\s*$", fm, re.MULTILINE)
        desc_m = re.search(r"^description:\s*.+$", fm, re.MULTILINE)
        if not name_m or not desc_m:
            fail(f"Agente inválido (falta name/description): {ag}")
        found_agents.add(name_m.group(1))
    if found_agents != REQUIRED_ROLES:
        fail(f"Agentes en agents/ no coinciden con los 5 roles requeridos: {found_agents}")

    # 6. skills/*/SKILL.md y enlaces relativos
    skills_dir = plugin_root / "skills"
    skill_dirs = sorted(p for p in skills_dir.iterdir() if p.is_dir())
    if not skill_dirs:
        fail("No se encontraron skills en skills/")
    for sdir in skill_dirs:
        sfile = sdir / "SKILL.md"
        if not sfile.is_file():
            fail(f"Falta SKILL.md en {sdir}")
        fm = parse_frontmatter(sfile)
        name_m = re.search(r"^name:\s*([a-z0-9-]+)\s*$", fm, re.MULTILINE)
        if not name_m or name_m.group(1) != sdir.name:
            fail(f"SKILL.md name debe coincidir con carpeta {sdir.name}")
        if not re.search(r"^description:", fm, re.MULTILINE):
            fail(f"SKILL.md sin description en {sfile}")
        body = sfile.read_text(encoding="utf-8")
        for link in re.findall(r"\[[^\]]+\]\((\./[^)]+|\.\./[^)]+)\)", body):
            target = (sfile.parent / link).resolve()
            if not target.exists():
                fail(f"Enlace roto '{link}' en {sfile}")

    # 7. Compilar scripts Python incluidos
    py_scripts = sorted(plugin_root.rglob("*.py"))
    for pyf in py_scripts:
        py_compile.compile(str(pyf), doraise=True)

    print(
        f"PASS: Plugin '{manifest['name']}' v{manifest['version']} válido "
        f"({len(found_agents)} agentes, {len(skill_dirs)} skills, {len(motores)} motores, {len(py_scripts)} scripts)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
