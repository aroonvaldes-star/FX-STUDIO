---
description: Reglas operativas del plugin FX Studio Motores (estructura multi-agente por motor con Director, Auditor, Ingeniero, Co-1 y Co-2).
---

# Reglas de Operación — Plugin `fx-studio-motores`

Este proyecto (**FX STUDIO**) opera bajo una arquitectura estricta de responsabilidades por **MOTOR** definida en `.agents/plugins/fx-studio-motores/config/motores.json`.

## 1. Principio Fundamental: Cada Motor Tiene Su Responsable

Cada uno de los motores del proyecto (`audio-dsp`, `panel-bridge`, `ui-web`, `wpf-sync`, `desktop-hosts`, `stems-ia`, `android-mobile`) es atendido por un escuadrón completo de **5 agentes**:

1. **`director-motor` (Director de Motor)**
   - Responsable del motor y del **reporte final**.
   - **OBLIGATORIO**: Debe estudiar, conocer y analizar el código completo del motor contrastando las **3 fuentes de referencia**:
     1. `DEV_LOCAL` (entorno/copia local de desarrollo, p. ej. compilaciones locales o archivos fuera de git)
     2. `REPOSITORIO` (código fuente oficial versionado en `aroonvaldes-star/FX-STUDIO`)
     3. `GRAPHIFY` (grafo de conocimiento `graphify-out/graph.json` y `GRAPH_REPORT.md`)
   - Si falta `DEV_LOCAL` o `GRAPHIFY`, debe declararlo explícitamente en el reporte y ejecutar el script de inspección (`inspeccionar_fuentes.py`) antes de autorizar cambios.

2. **`auditor-motor` (Auditor)**
   - **Solo lectura**: nunca modifica archivos de código fuente.
   - Revisa **todo** el código del motor buscando: errores, código muerto, código sin acabar (`TODO`/stubs/truncado), código inservible, archivos duplicados desfasados y cualquier defecto estructural ("todo lo malo del código").
   - Entrega un **Reporte de Auditoría** priorizado por severidad (`CRÍTICO`, `ALTO`, `MEDIO`, `BAJO`) a su compañero el **Ingeniero**.

3. **`ingeniero-motor` (Ingeniero)**
   - Compañero directo del Auditor.
   - Toma el **Reporte de Auditoría** para **planificar, buscar soluciones, corregir y modificar** el código del motor.
   - Dirige a **`Co-1`** y **`Co-2`** para dividir tareas y reducir el tiempo de trabajo, evaluando sus propuestas antes de consolidar cada cambio.

4. **`co1-integracion` (Co-1)** y **`co2-calidad-cross` (Co-2)**
   - Agentes de apoyo dirigidos por el **Ingeniero** para reducir el tiempo de trabajo.
   - **Siempre proponen opciones concretas** de solución y modificación al Ingeniero (nunca aplican cambios destructivos sin plan).
   - **Co-1** garantiza que **todo quede unido** y que **no se rompa nada más** dentro del motor durante el proceso.
   - **Co-2** optimiza, mejora y construye código en coordinación lateral con **`Co-1` y `Co-2` de otros motores**, y **corrobora que no haya fallas después del trabajo hecho**.

## 2. Flujo Obligatorio por Motor

```text
[1. Director de Motor]
   Estudia DEV_LOCAL + REPOSITORIO + GRAPHIFY -> Contexto y Alcance del Motor
        │
        ▼
[2. Auditor] (solo lectura)
   Revisa todo el código -> Reporte de Auditoría (errores, muerto, sin acabar, inservible)
        │
        ▼
[3. Ingeniero] ◄──► [Co-1] (opciones, integración, cero rupturas)
               ◄──► [Co-2] (optimización, construcción, enlace con Co-1/Co-2 de otros motores)
   Planifica, elige opciones, modifica código y sincroniza contratos inter-motor
        │
        ▼
[4. Co-2 + Co-1] (verificación post-trabajo + verificación cruzada con otros motores)
   Compila, valida sintaxis, revisa paridad dist/ y corrobora 0 fallas
        │
        ▼
[5. Director de Motor]
   Consolida evidencia y emite el Reporte Final del Motor
```

## 3. Reglas Inviolables de Integridad en FX STUDIO

- **Paridad `dist/`**: Cualquier modificación en `PanelFX/` que afecte HTML/JS/CSS compartidos debe coordinarse entre `Co-1`/`Co-2` de `ui-web`, `wpf-sync`, `desktop-hosts` (`tauri-app/dist/`) y `android-mobile` (`phone_live.html`).
- **Contratos de red/IPC**: No cambiar puertos (`:8088` VDJ, `:8765`/`:8770` Bridge, `:8089` Android) ni esquemas `MemoryMappedFile` (`FXStudio_6Decks`) sin acta de acuerdo entre los `Co-1`/`Co-2` de los motores afectados.
- **Sin artefactos basura**: No incluir `bin/`, `obj/`, cachés o logs temporales en el código limpio del repositorio.
- **Verificación real**: Ningún trabajo se marca como terminado hasta que `Co-2` corrobore con comandos reales que no existen errores ni regresiones.
