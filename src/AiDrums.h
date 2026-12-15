// Gravity - aislamiento de bateria con IA (HT-Demucs, especialista en drums, formato ONNX).
// El runtime (onnxruntime.dll) y el modelo son opcionales: si faltan, el plugin usa el metodo clasico.
#pragma once
#include <functional>
#include <juce_core/juce_core.h>
#include "../engine/gravity_engine.h"

namespace AiDrums {

// true si esta compilacion trae el runtime de IA y la libreria se encuentra junto al plugin.
bool runtimeAvailable();

// Aisla la bateria de 'in' (44.1 kHz estereo). 'drums' sale con la misma longitud.
// El modelo se busca junto al plugin o en AppData/Gravity/models; si no esta, se descarga (unos 316 MB, una sola vez).
// 'progress' recibe 0..1 y devuelve false para cancelar.
bool separate(const gravity::AudioBuf& in, gravity::AudioBuf& drums, const std::function<bool(float)>& progress, juce::String& err);

}  // namespace AiDrums
