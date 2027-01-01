---
name: fx-motor-auditoria
description: >-
  Guía de auditoría exhaustiva de solo lectura para el agente Auditor de un motor de FX STUDIO. Úsala para detectar errores, código muerto, código sin acabar, código inservible y divergencias DEV_LOCAL vs REPOSITORIO.
---

# Auditoría Exhaustiva de Motor — FX STUDIO

Procedimiento estándar del **`auditor-motor`** para revisar el 100% del código de un motor sin alterar archivos y entregar un reporte accionable a su compañero el **`ingeniero-motor`**.

## Entradas Requeridas

1. Mapa de 3 fuentes generado por el Director (`DEV_LOCAL`, `REPOSITORIO`, `GRAPHIFY`).
2. Lista de `rutas_repo` y `contratos_compartidos` del motor desde [motores.json](../../config/motores.json).

## Lista de Verificación Obligatoria

Ejecuta cada categoría en orden y registra **archivo, línea, evidencia y severidad**:

1. **Errores (`ERROR`)**:
   - Sintaxis y compilación (`py_compile`, `node --check`, validación JSON/XML/XAML, `dotnet`, `cmake`).
   - Bugs lógicos, excepciones no controladas, fugas de recursos/procesos, condiciones de carrera en audio/sync/MMF.
   - Puertos inconsistentes (`8088`, `8765`, `8770`, `8089`), rutas rotas o llamadas a endpoints inexistentes.
2. **Código Muerto (`CÓDIGO_MUERTO`)**:
   - Funciones, clases, métodos, selectores CSS, variables o módulos sin referencias activas (cruza con `GRAPHIFY` cuando esté disponible).
   - Imports no utilizados o ramas inalcanzables.
3. **Código Sin Acabar (`SIN_ACABAR`)**:
   - `TODO`, `FIXME`, `XXX`, `HACK`, `WIP`, `pass`, `NotImplementedException`, `throw new NotImplementedException()`.
   - Controles UI o botones declarados en HTML/XAML sin listener o handler funcional.
4. **Código Inservible (`INSERVIBLE`)**:
   - Archivos temporales, duplicados obsoletos, scripts heredados rotos, directorios `bin/`/`obj/` o cachés incluidos en entregas limpias.
   - Desfase entre `PanelFX/` y las réplicas en `wpf-app/dist/`, `tauri-app/dist/` o `android/app/src/main/assets/`.
5. **Divergencias `DEV_LOCAL` vs `REPOSITORIO` (`DIVERGENCIA_DEV_LOCAL`)**:
   - Archivos existentes solo en `DEV_LOCAL` (p. ej. `Sync/MemoryMappedFileSync.cs`, `Sync/SyncManager.cs`, `Launch-FXStudio.ps1`) que faltan en `REPOSITORIO`, o versiones desactualizadas en conflicto.

## Validación del Entregable

Antes de entregar al Ingeniero, verifica que:
- Ningún archivo del repositorio fue modificado (`git status` intacto).
- Cada hallazgo tiene ID único (`AUD-<MOTOR>-NNN`), severidad, archivo, líneas exactas y evidencia reproducible.
- Se indican explícitamente los contratos inter-motor en riesgo para alertar a `Co-1` y `Co-2`.
