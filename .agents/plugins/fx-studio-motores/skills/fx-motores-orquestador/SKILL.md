---
name: fx-motores-orquestador
description: >-
  Orquesta el equipo completo de 5 agentes por motor en FX STUDIO (Director de Motor con DEV_LOCAL/REPOSITORIO/GRAPHIFY, Auditor, Ingeniero, Co-1 y Co-2 con enlace inter-motor). Úsala cuando el usuario pida auditar, reparar, optimizar o coordinar uno o varios motores de FX STUDIO.
---

# Orquestador de Motores — FX STUDIO

Ejecuta el ciclo completo de gobernanza multi-agente por **MOTOR** en **FX STUDIO**, garantizando que cada motor tenga su responsable, auditoría exhaustiva, corrección dirigida con apoyo de `Co-1` y `Co-2`, coordinación inter-motor y **Reporte Final del Director**.

## Recursos del Flujo

- Catálogo de motores y contratos: [motores.json](../../config/motores.json)
- Protocolo de colaboración entre `Co-1`/`Co-2` de distintos motores: [protocolo-inter-motor.md](./references/protocolo-inter-motor.md)
- Plantillas oficiales de reportes: [plantillas-reportes.md](./references/plantillas-reportes.md)
- Script de inspección de las 3 fuentes (`DEV_LOCAL`, `REPOSITORIO`, `GRAPHIFY`): [inspeccionar_fuentes.py](./scripts/inspeccionar_fuentes.py)

## Procedimiento Paso a Paso

### Fase 1 — Director de Motor: Estudio de las 3 Fuentes
1. Identifica el/los motor(es) objetivo en `config/motores.json` (`audio-dsp`, `panel-bridge`, `ui-web`, `wpf-sync`, `desktop-hosts`, `stems-ia`, `android-mobile`).
2. Ejecuta la inspección de las 3 fuentes obligatorias:
   ```bash
   python3 .agents/plugins/fx-studio-motores/skills/fx-motores-orquestador/scripts/inspeccionar_fuentes.py \
     --motor <id_motor> \
     --dev-local "<ruta_local_o_zip_opcional>"
   ```
3. Invoca al subagente **`director-motor`** (uno por cada motor en alcance) con el resultado del script para que estudie y mapee:
   - Diferencias `DEV_LOCAL` vs `REPOSITORIO`.
   - Dependencias, nodos clave y radio de impacto en `GRAPHIFY`.
   - Contratos compartidos con `motores_relacionados`.

### Fase 2 — Auditor: Revisión Total de Defectos (Solo Lectura)
1. El Director activa al subagente **`auditor-motor`** siguiendo la skill `fx-motor-auditoria`.
2. El Auditor revisa **todo el código del motor** (errores, código muerto, código sin acabar, código inservible y divergencias) y produce el **Reporte de Auditoría** usando la plantilla en [plantillas-reportes.md](./references/plantillas-reportes.md).
3. El Auditor **nunca modifica archivos**.

### Fase 3 — Ingeniero + Co-1 + Co-2: Plan, Opciones y Corrección Paralela
1. Entrega el Reporte de Auditoría al subagente **`ingeniero-motor`** siguiendo la skill `fx-motor-ingenieria`.
2. El Ingeniero invoca en paralelo a:
   - **`co1-integracion` (Co-1)**: genera opciones de solución/modificación y cuida la cohesión intra-motor para que no se rompa nada más.
   - **`co2-calidad-cross` (Co-2)**: propone optimizaciones/mejoras, coordina con `Co-1`/`Co-2` de otros motores si se tocan contratos compartidos ([protocolo-inter-motor.md](./references/protocolo-inter-motor.md)) y prepara la batería de verificación.
3. El Ingeniero elige las soluciones, reparte ediciones disjuntas entre `Co-1` y `Co-2` (o aplica las modificaciones) y resuelve todos los hallazgos aprobados.

### Fase 4 — Corroboración Post-Trabajo (Co-2 + Co-1)
1. **`co1-integracion`** confirma que todos los módulos, imports, endpoints y copias `dist/` quedaron unidos sin rupturas colaterales.
2. **`co2-calidad-cross`** ejecuta los `comandos_verificacion` del motor y de los motores vecinos, valida `git diff` y verifica 0 fallas antes de dar el dictamen `APROBADO`.
3. Si aparece cualquier falla, el ciclo regresa a la Fase 3 hasta lograr 0 fallas.

### Fase 5 — Reporte Final del Director de Motor
1. El **`director-motor`** consolida:
   - Estado de `DEV_LOCAL`, `REPOSITORIO` y `GRAPHIFY`.
   - Resumen cuantitativo del Auditor vs resolución del Ingeniero.
   - Acuerdos inter-motor firmados por `Co-1` y `Co-2`.
   - Evidencia exacta de verificación sin fallas.
2. Presenta el **Reporte Final** al usuario usando la plantilla oficial.
