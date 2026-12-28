// ============================================================================
// FX MASTER — Controlador MIDI Oficial para Mixxx (4 Decks · EQ · Color FX · 4 EffectUnits)
// Compatible con Mixxx 2.3 / 2.4 / 2.5 en Linux (Midi Through) y Windows (loopMIDI)
// ============================================================================

var FXMaster = {};

FXMaster.init = function (id, debugging) {
    print("FX MASTER Mixxx Controller iniciado (" + id + ")");
    // Asegurar que los 4 EffectUnits tengan mix inicial razonable si están en 0
    for (var u = 1; u <= 4; u++) {
        var unit = "[EffectRack1_EffectUnit" + u + "]";
        if (engine.getParameter(unit, "mix") === 0) {
            engine.setParameter(unit, "mix", 0.75);
        }
    }
};

FXMaster.shutdown = function () {
    print("FX MASTER Mixxx Controller cerrado.");
};

// Maneja todos los CC entrantes en canales 1..4 (Decks 1..4)
FXMaster.handleCC = function (channel, control, value, status, group) {
    var deck = channel + 1;
    if (deck < 1 || deck > 4) return;
    var norm = value / 127.0;
    var chGroup = "[Channel" + deck + "]";
    var eqGroup = "[EqualizerRack1_" + chGroup + "_Effect1]";
    var qfxGroup = "[QuickEffectRack1_" + chGroup + "]";

    if (control === 7) {
        engine.setParameter(chGroup, "volume", norm);
        return;
    }
    if (control === 10) {
        engine.setParameter(eqGroup, "parameter1", norm);
        return;
    }
    if (control === 11) {
        engine.setParameter(eqGroup, "parameter2", norm);
        return;
    }
    if (control === 12) {
        engine.setParameter(eqGroup, "parameter3", norm);
        return;
    }
    if (control === 13) {
        engine.setParameter(qfxGroup, "super1", norm);
        return;
    }

    // Perillas de Efectos: CC 20..67 (16 slots × 3 perillas por Deck)
    if (control >= 20 && control <= 67) {
        var idx = control - 20;
        var slotIdx = Math.floor(idx / 3); // 0..15
        var knobIdx = idx % 3;             // 0..2
        var colIdx = Math.floor(slotIdx / 4); // 0..3 -> EffectUnit 1..4
        var rowIdx = slotIdx % 4;             // 0..3 -> Effect 1..3 (row 3 -> unit mix/super)
        var unitNum = colIdx + 1;
        var unitGroup = "[EffectRack1_EffectUnit" + unitNum + "]";

        if (rowIdx < 3) {
            var effGroup = "[EffectRack1_EffectUnit" + unitNum + "_Effect" + (rowIdx + 1) + "]";
            if (knobIdx === 0) {
                engine.setParameter(effGroup, "meta", norm);
                engine.setParameter(unitGroup, "mix", Math.max(0.25, norm));
            } else {
                engine.setParameter(effGroup, "parameter" + (knobIdx + 1), norm);
            }
        } else {
            if (knobIdx === 0) engine.setParameter(unitGroup, "mix", norm);
            else engine.setParameter(unitGroup, "super1", norm);
        }
    }
};

// Maneja todos los Note On/Off entrantes en canales 1..4 (Decks 1..4)
FXMaster.handleNote = function (channel, control, value, status, group) {
    var deck = channel + 1;
    if (deck < 1 || deck > 4) return;
    var chGroup = "[Channel" + deck + "]";
    var isOn = (status & 0xF0) === 0x90 && value > 0;

    // Note 60: Play / Pause
    if (control === 60 && isOn) {
        script.toggleControl(chGroup, "play");
        return;
    }

    // Note 127: FX OFF Panic para el Deck
    if (control === 127 && isOn) {
        for (var u = 1; u <= 4; u++) {
            engine.setValue("[EffectRack1_EffectUnit" + u + "]", "group_" + chGroup + "_enable", 0);
        }
        engine.setParameter("[QuickEffectRack1_" + chGroup + "]", "super1", 0.5);
        return;
    }

    // Notes 1..16: Activar / Desactivar slots de efectos
    if (control >= 1 && control <= 16) {
        var slotIdx = control - 1;
        var colIdx = Math.floor(slotIdx / 4); // 0..3 -> EffectUnit 1..4
        var rowIdx = slotIdx % 4;             // 0..3 -> Effect 1..3
        var unitNum = colIdx + 1;
        var unitGroup = "[EffectRack1_EffectUnit" + unitNum + "]";
        var effNum = Math.min(3, rowIdx + 1);
        var effGroup = "[EffectRack1_EffectUnit" + unitNum + "_Effect" + effNum + "]";

        engine.setValue(effGroup, "enabled", isOn ? 1 : 0);
        if (isOn) {
            engine.setValue(unitGroup, "group_" + chGroup + "_enable", 1);
        } else {
            // Si los 3 efectos de esa unidad están apagados, desconectar la unidad del deck
            var anyOn = false;
            for (var e = 1; e <= 3; e++) {
                if (engine.getValue("[EffectRack1_EffectUnit" + unitNum + "_Effect" + e + "]", "enabled")) {
                    anyOn = true;
                    break;
                }
            }
            if (!anyOn) {
                engine.setValue(unitGroup, "group_" + chGroup + "_enable", 0);
            }
        }
    }
};
