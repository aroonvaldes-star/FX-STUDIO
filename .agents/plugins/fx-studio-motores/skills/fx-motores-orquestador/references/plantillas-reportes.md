# Plantillas Oficiales de Reportes — FX Studio Motores

## 1. Reporte de Auditoría (`auditor-motor` → `ingeniero-motor`)

```markdown
# Reporte de Auditoría — Motor: <ID_MOTOR>

- **Fecha**: <YYYY-MM-DD>
- **Fuentes revisadas**: `REPOSITORIO` (<commit>), `DEV_LOCAL` (<ruta o NO_PROPORCIONADO>), `GRAPHIFY` (<activo / respaldo>)
- **Resumen de hallazgos**: Críticos: <N> | Altos: <N> | Medios: <N> | Bajos: <N>

| ID | Severidad | Categoría | Archivo y Líneas | Descripción y Evidencia | Impacto Inter-Motor |
|---|---|---|---|---|---|
| AUD-<MOTOR>-001 | CRÍTICO | ERROR | `ruta:L10-L25` | ... | `panel-bridge` |

## Código Muerto / Sin Acabar / Inservible Detectado
- ...

## Divergencias `DEV_LOCAL` vs `REPOSITORIO`
- ...
```

---

## 2. Propuesta de Opciones e Integración (`Co-1` y `Co-2` → `ingeniero-motor`)

```markdown
# Propuesta Co-1 / Co-2 — Motor: <ID_MOTOR>

## Opciones de Solución y Modificación (Co-1)
- **Hallazgo**: `AUD-<MOTOR>-001`
  - **Opción A (Quirúrgica)**: ... | Riesgo: Bajo | Archivos: ...
  - **Opción B (Estructural)**: ... | Riesgo: Medio | Archivos: ...
  - **Recomendación Co-1**: ...
- **Mapa de cohesión (qué se revisa para no romper nada más)**: ...

## Optimización y Enlace Inter-Motor (Co-2)
- **Motores coordinados**: `<motor_vecino>` (`Co-1` / `Co-2`)
- **Optimizaciones propuestas**: ...
- **Acuerdos de contrato**: ...
```

---

## 3. Dictamen de Verificación Post-Trabajo (`Co-2` → `ingeniero-motor` y `director-motor`)

```markdown
# Verificación Post-Trabajo — Motor: <ID_MOTOR>

- **Dictamen**: `APROBADO — 0 FALLAS` | `RECHAZADO — FALLAS DETECTADAS`
- **Integridad intra-motor (Co-1)**: Confirmada / Observaciones
- **Verificación cruzada inter-motor (Co-2)**: Motores validados: ...
- **Comandos ejecutados y resultados**:
  - `<comando>` → Exit 0
- **Estado `git diff` y `GRAPHIFY`**: ...
```

---

## 4. Reporte Final del Motor (`director-motor` → Usuario)

```markdown
# Reporte Final de Motor — <NOMBRE_MOTOR> (`<ID_MOTOR>`)

## 1. Referencias Analizadas
- **DEV_LOCAL**: <estado y hallazgos clave>
- **REPOSITORIO**: <rama, commit, alcance>
- **GRAPHIFY**: <nodos, dependencias críticas, radio de impacto>

## 2. Resumen Auditoría vs Ingeniería
| Hallazgo (Auditor) | Severidad | Decisión (Ingeniero + Co-1/Co-2) | Estado |
|---|---|---|---|
| AUD-<MOTOR>-001 | CRÍTICO | ... | RESUELTO |

## 3. Coordinación Inter-Motor (`Co-1` y `Co-2`)
- Motores coordinados, contratos preservados y optimizaciones aplicadas.

## 4. Verificación Final (Sin Fallas)
- Evidencia de pruebas/compilación emitida por `Co-2`.

## 5. Riesgos Residuales / Siguientes Pasos
- ...
```
