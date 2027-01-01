# Protocolo de Colaboración Inter-Motor (`Co-1` ↔ `Co-2`)

En **FX STUDIO**, los motores no viven aislados: un cambio en un endpoint HTTP, un canal MIDI, un archivo `dist/` o una estructura de `MemoryMappedFile` puede afectar varios motores al mismo tiempo. Por ello, **`Co-1` y `Co-2` de un motor trabajan activamente con `Co-1` y `Co-2` de otros motores** para optimizar, mejorar, construir código compatible y corroborar cero fallas.

## Matriz de Fronteras Críticas en FX STUDIO

| Frontera Compartida | Motores Involucrados | Qué deben acordar `Co-1` y `Co-2` |
|---|---|---|
| **Puente HTTP Local (`:8765` / `:8770`) y VirtualDJ (`:8088`)** | `panel-bridge` ↔ `ui-web` ↔ `wpf-sync` | Rutas `/studio`, `/api/ping`, `/query`, `/execute`, códigos de estado y payloads JSON. |
| **Paridad de Assets Web (`dist/`)** | `ui-web` ↔ `wpf-sync` ↔ `desktop-hosts` | Que `PanelFX/` y las copias en `wpf-app/dist/` y `tauri-app/dist/` no queden desfasadas. |
| **Sincronización Multi-Instancia (`MemoryMappedFile`)** | `wpf-sync` ↔ `panel-bridge` ↔ `ui-web` | Esquemas `SyncSettings`, `DeckState`, `AudioFileIndex`, `SyncCommand` e instancia `FXStudio_6Decks`. |
| **Stems IA (Demucs CUDA) y Samples HD** | `stems-ia` ↔ `panel-bridge` ↔ `ui-web` ↔ `wpf-sync` | Nombres de stems (`VOZ`, `INST`, `BASS`, `KICK`, `HAT`), CLI de `scripts/run_stems.py` y `samples/manifest.json`. |
| **Conexión Móvil Android (USB ADB / LAN `:8089`)** | `android-mobile` ↔ `panel-bridge` ↔ `ui-web` | Paridad de `phone_live.html`, `/phone`, `/api/ping` y comandos táctiles/MIDI. |
| **Audio Nativo C++/JUCE y MIDI Mixxx** | `audio-dsp` ↔ `panel-bridge` ↔ `desktop-hosts` | Mapeo de 4 Decks, EQ Isolator, catálogo de efectos y builds CI/CD. |

## Flujo de Enlace Inter-Motor (4 Pasos)

1. **Detección de Frontera (Co-1 / Co-2 origen)**:
   - Antes de modificar cualquier archivo listado en una frontera crítica, `Co-1` o `Co-2` consulta `motores_relacionados` en `config/motores.json` y el grafo de `GRAPHIFY`.
2. **Propuesta Conjunta de Optimización y Construcción**:
   - `Co-1` y `Co-2` del motor origen se comunican con `Co-1` y `Co-2` del motor destino compartiendo:
     - Contrato actual vs contrato propuesto.
     - Opciones de migración sin ruptura (retrocompatibilidad o actualización simultánea).
     - Oportunidades de optimización compartida (eliminar duplicación, reducir latencia/RAM).
3. **Aprobación de los Ingenieros**:
   - Ningún cambio que rompa interfaz se aplica unilateralmente; ambos Ingenieros validan el plan propuesto por sus `Co-1`/`Co-2`.
4. **Doble Corroboración Post-Trabajo (`Co-2` origen + `Co-2` destino)**:
   - Ambos `Co-2` ejecutan los `comandos_verificacion` de sus motores respectivos y confirman:
     - 0 errores de sintaxis/compilación.
     - Contratos 100% alineados.
     - Sin efectos secundarios en el resto de FX STUDIO.
