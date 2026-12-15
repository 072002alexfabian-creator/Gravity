#pragma once
#include "Dsp.h"

namespace bob
{
struct PresetFx { float hyper, dim, drive; int type; float width, low, high; int click; };
struct PresetLayer { float wave = 0.0f, oct = 0.0f, width = 0.0f, volume = 0.0f, gain = 0.0f, sub = 0.0f; };   // gain: dB, deja sitio a la capa   // volumen 0 = apagada
struct Preset { const char* name; const char* genre; Params p; PresetFx fx; PresetLayer layer {}; };

// sonido: punch grosor wave lp hp chorus | uni det sub cut reso env dec sus rel glide atk | oct nivel click
// efectos: hyper dim drive tipo stereo graves(dB a 45 Hz) agudos(dB a 3 kHz) tipoDeClick
inline const Preset presets[] = {
 {"Deep - Fondo Marino",   "HOUSE",   {0,0,.00f, 4000,20,.00f, 1,  0, .35f, 900,.10f,0.5f,.60f,.85f,.12f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Deep - Sotano",         "HOUSE",   {0,0,.12f, 4000,20,.00f, 1,  0, .50f, 500,.15f,1.0f,.45f,.75f,.10f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Deep - Medianoche",     "HOUSE",   {0,0,.25f, 4000,20,.12f, 1,  0, .45f, 420,.25f,1.5f,.35f,.60f,.14f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Deep - Tubo Calido",    "HOUSE",   {0,0,.20f, 4000,20,.00f, 1,  0, .40f, 700,.10f,0.8f,.50f,.80f,.12f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Deep - Valvula Roja",   "HOUSE",   {0,0,.45f, 4000,20,.00f, 1,  0, .50f, 350,.20f,1.6f,.30f,.70f,.10f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Deep - Organo 90",      "HOUSE",   {0,0,.70f, 4000,20,.20f, 1,  0, .55f, 600,.12f,1.2f,.25f,.55f,.08f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Deep - Marea",          "HOUSE",   {0,0,.08f, 4000,20,.35f, 2,  5, .50f, 800,.10f,0.6f,.80f,.80f,.25f,.06f}, {0,0,0,0, 0,0,0, 0}},
 {"Deep - Club Lima",      "HOUSE",   {0,0,.50f, 4000,20,.00f, 1,  0, .60f, 260,.30f,2.2f,.22f,.45f,.09f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Tube - Cobre",          "RNB",     {0,0,.30f, 4000,20,.00f, 1,  0, .30f, 650,.18f,1.4f,.40f,.70f,.10f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Tube - Cinta Vieja",    "RNB",     {0,0,.50f, 4000,20,.18f, 1,  0, .40f, 480,.12f,1.0f,.45f,.75f,.14f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Tube - Horno",          "RNB",     {0,0,.75f, 4000,20,.00f, 1,  0, .45f, 320,.35f,2.0f,.28f,.55f,.10f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Tube - Neon",           "RNB",     {0,0,1.0f, 4000,20,.25f, 2,  7, .45f, 550,.30f,1.8f,.30f,.60f,.12f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Pluck - Gota",          "EDM",     {0,0,.00f, 4000,20,.15f, 1,  0, .30f, 900,.10f,1.5f,.14f,.00f,.12f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Pluck - Madera",        "EDM",     {0,0,.25f, 4000,20,.00f, 1,  0, .35f, 260,.30f,3.0f,.16f,.00f,.10f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Pluck - Electro Uno",   "EDM",     {0,0,.50f, 4000,20,.10f, 1,  0, .50f, 220,.35f,3.8f,.18f,.05f,.10f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Pluck - Electro Dos",   "EDM",     {0,0,.75f, 4000,20,.20f, 1,  0, .50f, 200,.45f,3.6f,.20f,.00f,.12f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Pluck - Pulso Acido",   "EDM",     {0,0,1.0f, 4000,20,.15f, 1,  0, .30f, 240,.70f,3.5f,.19f,.10f,.10f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Pluck - Goma",          "EDM",     {0,0,.15f, 4000,20,.00f, 1,  0, .45f, 180,.25f,3.2f,.12f,.00f,.08f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Pluck - Cristal",       "EDM",     {0,0,.45f, 4000,20,.55f, 2,  6, .30f, 500,.30f,3.4f,.25f,.00f,.20f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Pluck - Golpe Seco",    "EDM",     {0,0,.60f, 4000,20,.00f, 1,  0, .55f, 160,.20f,3.6f,.09f,.00f,.05f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Electro - Turbina",     "EDM",     {0,0,.55f, 4000,20,.20f, 3, 10, .55f, 320,.35f,2.8f,.30f,.40f,.12f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Electro - Robot",       "EDM",     {0,0,.80f, 4000,20,.00f, 1,  0, .40f, 300,.65f,2.6f,.22f,.35f,.09f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Electro - Laser Bajo",  "EDM",     {0,0,1.0f, 4000,20,.30f, 2,  9, .45f, 280,.55f,3.2f,.24f,.20f,.12f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Electro - Deslizante",  "EDM",     {0,0,.50f, 4000,20,.15f, 2,  8, .55f, 450,.40f,2.0f,.35f,.65f,.14f,.09f}, {0,0,0,0, 0,0,0, 0}},
 {"Electro - Gigante",     "EDM",     {0,0,.65f, 4000,20,.30f, 3, 12, .70f, 380,.25f,2.2f,.40f,.60f,.16f,0}, {0,0,0,0, 0,0,0, 0}},
 {"Reese - Clasico",       "DNB",     {0,0,.50f, 4000,20,.00f, 2, 18, .45f, 900,.15f,0.4f,.80f,.90f,.14f,.04f}, {0,0,0,0, 0,0,0, 0}},
 {"Reese - Oscuro",        "DNB",     {0,0,.50f, 4000,20,.00f, 2, 22, .60f, 600,.20f,0.3f,.90f,.90f,.18f,.05f}, {0,0,0,0, 0,0,0, 0}},
 {"Reese - Titan",         "DNB",     {0,0,.50f, 4000,20,.20f, 5, 24, .70f,1400,.15f,0.8f,.70f,.90f,.16f,.04f}, {0,0,0,0, 0,0,0, 0}},
 {"Reese - Neuro",         "DNB",     {0,0,.62f, 4000,20,.15f, 3, 28, .50f, 700,.60f,1.5f,.60f,.80f,.12f,.05f}, {0,0,0,0, 0,0,0, 0}},
 {"Reese - Niebla",        "DNB",     {0,0,.45f, 4000,20,.60f, 4, 16, .40f,1200,.10f,0.3f,1.2f,.90f,.40f,.08f}, {0,0,0,0, 0,0,0, 0}},
 {"Reese - Jungla",        "DNB",     {0,0,.75f, 4000,20,.00f, 2, 30, .55f,1500,.30f,0.6f,.70f,.85f,.10f,.06f}, {0,0,0,0, 0,0,0, 0}},
 {"Reese - Motor",         "DNB",     {0,0,.88f, 4000,20,.10f, 3, 20, .55f, 800,.45f,0.8f,.55f,.80f,.12f,.03f}, {0,0,0,0, 0,0,0, 0}},
 {"Reese - Monstruo",      "DNB",     {0,0,.58f, 4000,20,.25f, 5, 32, .75f,1000,.35f,1.2f,.65f,.85f,.18f,.05f}, {0,0,0,0, 0,0,0, 0}},
 {"Reese - Ancho",         "DNB",     {0,0,.50f, 4000,20,.80f, 4, 21, .50f,2200,.10f,0.4f,.80f,.90f,.20f,.04f}, {0,0,0,0, 0,0,0, 0}},
 {"Reese - Abismo",        "DNB",     {0,0,.30f, 4000,20,.15f, 3, 35, .80f, 700,.25f,0.5f,.90f,.90f,.25f,.10f}, {0,0,0,0, 0,0,0, 0}},

 // con capa 3 (onda, octava, ancho, volumen): graves abajo, cuerpo al centro, brillo arriba y a los lados
 {"Deep - Catedral",       "HOUSE",   {0,0,.20f, 5000,20,.45f, 1,  0, .70f, 700,.12f,0.8f,.60f,.85f,.30f,0}, {0,.25f,.18f,0, .60f,3,1, 0}, {0.90f,1,0.90f,0.65f,-5,0.40f}},
 {"Reese - Nave Nodriza",  "DNB",     {0,0,.55f, 6000,20,.30f, 4, 22, .70f,1100,.25f,0.8f,.80f,.90f,.20f,.04f}, {.20f,0,.25f,0, .60f,3,2, 0}, {1.0f,1,1.0f,0.65f,-6,0.35f}},
 {"Pluck - Cometa",        "EDM",     {0,0,.45f, 7000,20,.20f, 1,  0, .60f, 450,.30f,3.0f,.30f,.00f,.20f,0}, {0,.30f,0,0, .50f,3,3, 0}, {0.90f,2,0.80f,0.95f,-3,0.0f}},
};
constexpr int numPresets = (int) (sizeof (presets) / sizeof (presets[0]));
}
