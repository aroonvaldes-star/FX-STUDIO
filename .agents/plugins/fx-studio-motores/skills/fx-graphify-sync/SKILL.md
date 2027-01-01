---
name: fx-graphify-sync
description: >-
  Prepara, actualiza y consulta las 3 fuentes de referencia del Director de Motor en FX STUDIO: DEV_LOCAL, REPOSITORIO y GRAPHIFY (grafo de conocimiento de código). Úsala antes de auditar un motor o tras cambios estructurales importantes.
---

# Sincronización de Referencias (`DEV_LOCAL` · `REPOSITORIO` · `GRAPHIFY`)

Esta skill equipa al **`director-motor`** (y al equipo de auditoría/ingeniería) para mantener sincronizadas sus 3 fuentes de referencia en **FX STUDIO**.

## 1. Verificar o Construir `GRAPHIFY`

Comprueba si existe el grafo del repositorio (`graphify-out/graph.json` y `graphify-out/GRAPH_REPORT.md`):

```bash
ls -la graphify-out/ 2>/dev/null || echo "GRAPHIFY no generado aún"
```

Si no existe o está desactualizado tras cambios importantes:
1. Verifica si `graphify` está instalado (`command -v graphify`).
2. Si no está instalado en el entorno actual, instala el paquete oficial de Graphify:
   ```bash
   pip install graphifyy
   ```
3. Genera o actualiza el grafo determinístico AST del repositorio:
   ```bash
   graphify .
   ```
4. Confirma que `graphify-out/graph.json` y `graphify-out/GRAPH_REPORT.md` se crearon correctamente y no los subas al repositorio si `.gitignore` los excluye (son índices de análisis local/sesión, salvo que el usuario pida versionarlos).

## 2. Registrar y Contrastar `DEV_LOCAL` vs `REPOSITORIO`

El desarrollador puede tener avances locales (por ejemplo, una carpeta local en Windows o un paquete como `FXStudioWPF-win-x64.zip`). Usa el script de inspección del plugin para compararlo sin alterar archivos:

```bash
python3 .agents/plugins/fx-studio-motores/skills/fx-motores-orquestador/scripts/inspeccionar_fuentes.py \
  --motor wpf-sync \
  --dev-local "/ruta/a/FXStudioWPF-win-x64.zip"
```

También se puede configurar la variable de entorno `FX_STUDIO_DEV_LOCAL` apuntando a la carpeta o archivo `.zip` local para que el script la detecte automáticamente.

## 3. Validación de Referencias

Una sincronización se considera lista para el Director de Motor cuando el reporte de `inspeccionar_fuentes.py` indica:
- Estado de `REPOSITORIO` (rama, último commit, archivos y tamaño del motor).
- Estado de `DEV_LOCAL` (archivos solo en local, solo en repo y modificados entre ambos; o marcado explícitamente como `NO_PROPORCIONADO`).
- Estado de `GRAPHIFY` (nodos/aristas relevantes del motor desde `graphify-out/graph.json`, o mapa de dependencias AST de respaldo si `graphify-out/` aún no existe).
