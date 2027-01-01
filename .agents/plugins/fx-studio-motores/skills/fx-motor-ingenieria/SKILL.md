---
name: fx-motor-ingenieria
description: >-
  Flujo de trabajo del Ingeniero junto a Co-1 y Co-2 para planificar, evaluar opciones, corregir, optimizar, integrar entre motores y corroborar cero fallas a partir del Reporte de Auditoría en FX STUDIO.
---

# Ingeniería, Integración y Verificación de Motor — FX STUDIO

Procedimiento estándar del **`ingeniero-motor`** dirigiendo a **`co1-integracion` (Co-1)** y **`co2-calidad-cross` (Co-2)** para transformar el Reporte de Auditoría en código limpio, optimizado y sin fallas.

## Pasos de Ejecución

### 1. Planificación del Ingeniero (a partir del Reporte del Auditor)
- Agrupa los hallazgos del Auditor en lotes de trabajo por orden de severidad (`CRÍTICO` → `ALTO` → `MEDIO` → `BAJO`).
- Separa los cambios estrictamente internos de los cambios que tocan `contratos_compartidos` en [motores.json](../../config/motores.json).

### 2. Generación de Opciones en Paralelo (`Co-1` y `Co-2`)
- **Instrucción a `Co-1`**: propone 2 opciones de solución/modificación por bloque crítico y elabora el mapa de cohesión (qué archivos, imports, firmas y vistas deben permanecer unidos para que no se rompa nada más).
- **Instrucción a `Co-2`**: propone mejoras de optimización/construcción y verifica con `Co-1`/`Co-2` de los motores relacionados si algún cambio requiere ajuste sincronizado (ver [protocolo-inter-motor.md](../fx-motores-orquestador/references/protocolo-inter-motor.md)).

### 3. Implementación Coordinada (Tiempo Reducido sin Colisiones)
- El Ingeniero aprueba la opción elegida para cada hallazgo y asigna archivos **mutuamente excluyentes** entre `Co-1`, `Co-2` y el propio Ingeniero para trabajar más rápido sin conflictos de edición.
- Si hay cambios inter-motor, `Co-1` y `Co-2` coordinan el parche simultáneo en los motores vecinos para mantener compatibilidad total.

### 4. Corroboración Post-Trabajo (Obligatoria antes del Cierre)
1. **Chequeo de Co-1 (Integridad)**:
   - Verifica que todos los enlaces internos funcionen (sin imports rotos, sin símbolos huérfanos, paridad `PanelFX/` ↔ `dist/` conservada).
2. **Chequeo de Co-2 (Cero Fallas)**:
   - Ejecuta los `comandos_verificacion` del motor y de los motores relacionados.
   - Revisa `git diff --stat` y confirma que no quedaron residuos temporales ni regresiones.
   - Si el proyecto tiene `GRAPHIFY`, refresca o revalida el impacto de los archivos tocados.
3. **Entrega al Director**:
   - Adjunta la matriz de trazabilidad (`AUD-ID` → decisión → archivos modificados → evidencia de verificación) y el veredicto de `Co-2`.
