# Plugin `fx-studio-motores` para Antigravity — FX STUDIO

Plugin nativo de Antigravity diseñado específicamente para el repositorio **FX STUDIO** (`aroonvaldes-star/FX-STUDIO`), implementando una arquitectura de responsabilidades **por MOTOR** con 5 roles especializados, cruce obligatorio de 3 fuentes de referencia y colaboración lateral inter-motor.

## Arquitectura por Motor

Cada motor de FX STUDIO tiene su propio escuadrón de 5 agentes:

| Rol | Agente | Función Principal |
|---|---|---|
| **Director de Motor** | `director-motor` | Encargado del motor y del **reporte final**. Estudia, conoce y analiza el código completo usando **`DEV_LOCAL`**, **`REPOSITORIO`** y **`GRAPHIFY`**. |
| **Auditor** | `auditor-motor` | Solo lectura. Revisa todo el código del motor buscando **errores, código muerto, código sin acabar, código inservible** y todo lo malo del código. |
| **Ingeniero** | `ingeniero-motor` | Compañero del Auditor. Toma su reporte para **planificar, buscar soluciones, corregir y modificar** el código dirigiendo a `Co-1` y `Co-2`. |
| **Co-1** | `co1-integracion` | Agente de apoyo dirigido por el Ingeniero para reducir tiempos; propone opciones de solución/modificación y garantiza que **todo esté unido y no se rompa algo más**. |
| **Co-2** | `co2-calidad-cross` | Agente de apoyo dirigido por el Ingeniero; colabora con **`Co-1` y `Co-2` de otros motores** para optimizar, mejorar y construir código, y **corrobora que no haya fallas después del trabajo hecho**. |

## Motores Registrados (`config/motores.json`)

1. `audio-dsp` — Motor Audio & DSP Nativo (`FXStudio/` C++/JUCE)
2. `panel-bridge` — Motor Bridge Python, VirtualDJ & Mixxx (`PanelFX/` Python/DLL/MIDI)
3. `ui-web` — Motor Interfaz Web & Sincronización JS (`PanelFX/*.html`, `fx_sync.js`, `vdj_waveforms.js`, `design/`)
4. `wpf-sync` — Motor Host Windows WPF & MMF Sync (`wpf-app/` + `DEV_LOCAL` como `FXStudioWPF-win-x64`)
5. `desktop-hosts` — Motor Hosts Multiplataforma (`tauri-app/`, `avalonia-app/`, `.github/workflows/`)
6. `stems-ia` — Motor Stems IA Demucs CUDA & Samples (`scripts/`, `samples/manifest.json`)
7. `android-mobile` — Motor Android Companion USB ADB / Wi-Fi LAN (`android/`, `PanelFX/phone_live.html`)

## Descubrimiento Automático en Antigravity

Al estar instalado en `.agents/plugins/fx-studio-motores/` dentro del repositorio `FX-STUDIO`, Antigravity lo descubre y habilita automáticamente al abrir el proyecto.

## Scripts Incluidos

- **Inspección de las 3 fuentes del Director (`DEV_LOCAL`, `REPOSITORIO`, `GRAPHIFY`)**:
  ```bash
  python3 .agents/plugins/fx-studio-motores/skills/fx-motores-orquestador/scripts/inspeccionar_fuentes.py --motor wpf-sync --dev-local /ruta/a/FXStudioWPF-win-x64.zip
  ```
- **Validación estructural del plugin**:
  ```bash
  python3 .agents/plugins/fx-studio-motores/skills/fx-motores-orquestador/scripts/verificar_plugin.py
  ```
