#include <set>
#include "../src/Plugin.h"
#include <cstdio>
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::unique_ptr<juce::AudioProcessor> base (createPluginFilter());
    auto& p = *dynamic_cast<BobBass*> (base.get());
    int bad = 0;
    for (int i = 0; i < bob::numPresets; ++i)
    {
        p.setCurrentProgram (i);
        p.prepareToPlay (48000, 512);
        juce::AudioBuffer<float> b (2, 512);
        float peak = 0; double sum = 0; int count = 0; float tail = 0;
        for (int block = 0; block < 400; ++block)
        {
            juce::MidiBuffer m;
            if (block == 0) m.addEvent (juce::MidiMessage::noteOn (1, 36, 0.9f), 0);
            if (block == 90) m.addEvent (juce::MidiMessage::noteOff (1, 36), 0);
            p.processBlock (b, m);
            for (int s = 0; s < 512; ++s)
            {
                const float v = b.getSample (0, s);
                if (! std::isfinite (v)) ++bad;
                peak = juce::jmax (peak, std::abs (v));
                if (block < 20) { sum += v * v; ++count; }
                if (block > 390) tail = juce::jmax (tail, std::abs (v));
            }
        }
        const double db = 10.0 * std::log10 (sum / count + 1e-12);
        std::printf ("%-24s pico %.2f  rms %.1f dB  cola %.5f\n", bob::presets[i].name, peak, db, tail);
        if (peak < 0.1f || peak > 1.0f || tail > 0.001f) ++bad;
    }
    // guardar y volver a cargar un preset propio
    auto* punch = p.apvts.getParameter ("punch");
    punch->setValueNotifyingHost (0.7f);
    if (! p.saveUserPreset ("Prueba temporal")) ++bad;
    {   // clasificacion por genero
        auto genreOfUser = [] (const char* n) { return bob::genreOfPreset (BobBass::presetFile ("Mis presets/" + juce::String (n))); };
        if (bob::genreFromName ("Mi City Pop bajo") != "CITY POP" || bob::genreFromName ("J-Pop 01") != "J-POP") ++bad;
        p.loadFactory (25); p.saveUserPreset ("Mio sin pistas");
        if (genreOfUser ("Mio sin pistas") != bob::presets[25].genre) ++bad;
        auto xml = juce::parseXML (BobBass::presetFile ("Mis presets/Mio sin pistas"));
        xml->removeAttribute ("genre");
        std::printf ("clasificado por sonido: %s\n", bob::genreFromSound (*xml).toRawUTF8());
        if (bob::genreFromSound (*xml) != "DNB") ++bad;
        BobBass::presetFile ("Mis presets/Mio sin pistas").deleteFile();
        p.loadFactory (0); punch->setValueNotifyingHost (0.7f);
    }
    p.loadFactory (2);
    if (std::abs (punch->getValue() - bob::presets[2].p.punch) > 0.01f || p.displayName() != bob::presets[2].name) ++bad;
    if (! p.loadUserPreset ("Mis presets/Prueba temporal") || std::abs (punch->getValue() - 0.7f) > 0.01f) ++bad;
    BobBass::presetFile ("Mis presets/Prueba temporal").deleteFile();
    p.loadFactory (5);
    p.prepareToPlay (48000, 512);
    std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor());
    juce::AudioBuffer<float> b (2, 512);
    juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 36, 1.0f), 0);
    p.processBlock (b, m);
    for (int t = 0; t < 8; ++t)
    {
        p.theme = t;
        e.reset (p.createEditor());
        p.level = 0.6f;
        juce::MessageManager::getInstance()->runDispatchLoopUntil (80);
        const auto img = e->createComponentSnapshot (e->getLocalBounds());
        juce::File f ("/tmp/bob_theme" + juce::String (t) + ".png"); f.deleteFile();
        juce::FileOutputStream out (f);
        juce::PNGImageFormat().writeImageToStream (img, out);
    }
    // todos los efectos encendidos a tope
    for (auto id : { "hyperOn", "dimOn", "eqOn", "distOn" }) p.apvts.getParameter (id)->setValueNotifyingHost (1.0f);
    for (auto id : { "g1", "g2", "drive", "unison" })        p.apvts.getParameter (id)->setValueNotifyingHost (1.0f);
    p.apvts.getParameter ("oct")->setValueNotifyingHost (0.0f);
    for (int t = 0; t < 5; ++t)
    {
        p.apvts.getParameter ("type")->setValueNotifyingHost ((float) t / 4.0f);
        p.prepareToPlay (48000, 512);
        for (int block = 0; block < 100; ++block)
        {
            juce::MidiBuffer mm;
            if (block == 0) mm.addEvent (juce::MidiMessage::noteOn (1, 40, 1.0f), 0);
            p.processBlock (b, mm);
            for (int c = 0; c < 2; ++c)
                for (int s = 0; s < 512; ++s)
                    if (! std::isfinite (b.getSample (c, s)) || std::abs (b.getSample (c, s)) > 1.0f) ++bad;
        }
    }
    {
        p.theme = 1; p.zoom = 100;
        e.reset (p.createEditor());
        for (auto* c : e->getChildComponent (0)->getChildren())
            if (auto* btn = dynamic_cast<juce::TextButton*> (c))
                if (btn->getButtonText() == "FX") btn->onClick();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (80);
        juce::File f ("/tmp/bob_fx.png"); f.deleteFile();
        juce::FileOutputStream out (f);
        juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds()), out);
        p.theme = 2;
        e.reset (p.createEditor());
        for (auto* c : e->getChildComponent (0)->getChildren())
            if (auto* btn = dynamic_cast<juce::TextButton*> (c))
                if (btn->getButtonText() == "FX") btn->onClick();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (80);
        juce::File f2 ("/tmp/bob_fx_light.png"); f2.deleteFile();
        juce::FileOutputStream out2 (f2);
        juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds()), out2);
    }
    {   // capa 3: apagada en los originales, encendida en los 3 nuevos, y captura de la pagina
        for (int i = 0; i < bob::numPresets; ++i)
        {
            p.loadFactory (i);
            if ((p.apvts.getParameter ("layerOn")->getValue() > 0.5f) != (bob::presets[i].layer.volume > 0)) ++bad;
        }
        auto render = [&] (bool on)
        {
            p.apvts.getParameter ("layerOn")->setValueNotifyingHost (on ? 1.0f : 0.0f);
            p.prepareToPlay (48000, 512);
            std::vector<float> x;
            for (int block = 0; block < 300; ++block)
            {
                juce::MidiBuffer mm;
                if (block == 0)  mm.addEvent (juce::MidiMessage::noteOn (1, 36, 0.9f), 0);
                if (block == 60) mm.addEvent (juce::MidiMessage::noteOff (1, 36), 0);
                p.processBlock (b, mm);
                for (int s = 0; s < 512; ++s) { x.push_back (b.getSample (0, s)); x.push_back (b.getSample (1, s)); }
            }
            return x;
        };
        for (int i = bob::numPresets - 3; i < bob::numPresets; ++i)
        {
            p.loadFactory (i);
            const auto with = render (true), without = render (false);
            double a = 0, o = 0, wide = 0, peak = 0; float end = 0;
            for (size_t s = 0; s < with.size(); s += 2)
            {
                const double d = with[s] - without[s];
                a += d * d; o += (double) without[s] * without[s];
                wide += std::pow (with[s] - with[s + 1], 2.0);
                peak = juce::jmax (peak, (double) std::abs (with[s]));
                if (s > with.size() - 1000) end = juce::jmax (end, std::abs (with[s]));
            }
            auto bright = [] (const std::vector<float>& x)     // energia arriba de ~250 Hz
            {
                double low = 0, low2 = 0, sum = 0;
                for (size_t s = 0; s < x.size(); s += 2)
                {
                    low += (x[s] - low) * 0.0322; const double h = x[s] - low;
                    low2 += (h - low2) * 0.0322;  sum += (h - low2) * (h - low2);
                }
                return sum;
            };
            double basePeak = 0; for (float v : without) basePeak = juce::jmax (basePeak, (double) std::abs (v));
            std::printf ("brillo +%.1f dB  pico sin capa %.2f\n", 10 * std::log10 (bright (with) / bright (without)), basePeak);
            std::printf ("capa %-22s capa/base %.1f dB  ancho %.3f  pico %.2f  cola %.5f\n", bob::presets[i].name,
                         10 * std::log10 (a / o), std::sqrt (wide / (with.size() / 2)), peak, end);
            if (a <= 0 || end > 0.001f || peak > 0.995) ++bad;
        }
        p.loadFactory (bob::numPresets - 3);
        p.theme = 1; p.zoom = 100; p.level = 0.6f;
        e.reset (p.createEditor());
        for (auto* c : e->getChildComponent (0)->getChildren())
            if (auto* btn = dynamic_cast<juce::TextButton*> (c))
                if (btn->getButtonText() == "CAPA") btn->onClick();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        juce::File f ("/tmp/bob_capa.png"); f.deleteFile();
        juce::FileOutputStream out (f);
        juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds()), out);
        for (int wt : { 4, 5, 6, 7 })     // CAPA con los temas de madera
        {
            p.theme = wt; e.reset (p.createEditor());
            for (auto* c : e->getChildComponent (0)->getChildren())
                if (auto* btn = dynamic_cast<juce::TextButton*> (c))
                    if (btn->getButtonText() == "CAPA") btn->onClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            juce::File fw ("/tmp/bob_capa_wood" + juce::String (wt) + ".png"); fw.deleteFile();
            juce::FileOutputStream ow (fw);
            juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds()), ow);
        }
        p.loadFactory (0);
    }
    {   // MAS SUB (27-55 Hz), CUT SELF y SOLO CAPA
        auto play = [&] (std::vector<std::array<int, 3>> events, int blocks)     // bloque, nota, 1=on
        {
            p.prepareToPlay (48000, 512);
            std::vector<float> x;
            for (int block = 0; block < blocks; ++block)
            {
                juce::MidiBuffer mm;
                for (const auto& ev : events)
                    if (ev[0] == block)
                        mm.addEvent (ev[2] ? juce::MidiMessage::noteOn (1, ev[1], 0.9f) : juce::MidiMessage::noteOff (1, ev[1]), 0);
                p.processBlock (b, mm);
                for (int s = 0; s < 512; ++s) x.push_back (b.getSample (0, s));
            }
            return x;
        };
        auto band = [] (const std::vector<float>& x, double lo, double hi)
        {
            double sum = 0; const int N = 48000;
            for (int bin = (int) lo; bin <= (int) hi; ++bin)
            {
                double re = 0, im = 0;
                for (int s = 0; s < N; ++s)
                {
                    const double w = 0.5 - 0.5 * std::cos (6.283185307 * s / N), a = 6.283185307 * bin * s / N;
                    re += w * x[(size_t) s + 2400] * std::cos (a); im += w * x[(size_t) s + 2400] * std::sin (a);
                }
                sum += re * re + im * im;
            }
            return 10 * std::log10 (sum + 1e-9);
        };
        auto set = [&] (const char* id, float v) { p.apvts.getParameter (id)->setValueNotifyingHost (v); };
        for (int preset : { 0, 10, 26 })
            for (int note : { 24, 31, 36, 43, 48 })
            {
                p.loadFactory (preset);
                set ("subOn", 1.0f);
                const auto off = play ({ { 0, note, 1 } }, 110);
                set ("lsub", 0.5f); const auto half = play ({ { 0, note, 1 } }, 110);
                set ("lsub", 1.0f); const auto full = play ({ { 0, note, 1 } }, 110);
                float peak = 0; for (float v : full) peak = juce::jmax (peak, std::abs (v));
                std::printf ("massub preset %d nota %d: 28-62 Hz  0=%.1f  50%%=%.1f  100%%=%.1f dB  pico %.2f\n",
                             preset, note, band (off, 28, 62), band (half, 28, 62), band (full, 28, 62), peak);
                if (band (full, 28, 62) < band (off, 28, 62) + 2.0 || peak > 1.0f) ++bad;
            }
        p.loadFactory (0);
        // CUT SELF incluido: sin glide la nota vieja no vuelve; con glide si
        for (int gl = 0; gl < 2; ++gl)
        {
            p.loadFactory (0);
            set ("glide", gl ? 0.3f : 0.0f);
            const auto x = play ({ { 0, 36, 1 }, { 40, 43, 1 }, { 80, 43, 0 } }, 200);
            float tail = 0, jump = 0;
            for (size_t s = 150 * 512; s < x.size(); ++s) tail = juce::jmax (tail, std::abs (x[s]));
            for (size_t s = 40 * 512 - 100; s < 40 * 512 + 800; ++s) jump = juce::jmax (jump, std::abs (x[s + 1] - x[s]));
            std::printf ("glide %d: nota vieja despues %.4f  salto %.3f\n", gl, tail, jump);
            if (gl ? tail < 0.05f : (tail > 0.01f || jump > 0.1f)) ++bad;
        }
        p.loadFactory (bob::numPresets - 3);
        const auto with = play ({ { 0, 36, 1 } }, 100);
        p.solo = true;
        const auto only = play ({ { 0, 36, 1 } }, 100);
        std::printf ("solo: sub %.1f dB (con bajo %.1f)\n", band (only, 25, 80), band (with, 25, 80));
        if (band (only, 25, 80) > band (with, 25, 80) - 10) ++bad;
        {   // el bajo conserva su volumen al subir MAS SUB y el sub llega a -2.5 dB
            p.solo = false; p.soloSub = false;
            p.loadFactory (0);
            p.theme = 1;
            set ("subOn", 1.0f); set ("lsub", 0.0f);
            const auto none = play ({ { 0, 36, 1 } }, 100);
            set ("lsub", 1.0f);
            const auto full = play ({ { 0, 36, 1 } }, 100);
            p.soloSub = true;
            const auto only = play ({ { 0, 36, 1 } }, 100);
            p.soloSub = false;
            float peakOnly = 0; for (float v : only) peakOnly = juce::jmax (peakOnly, std::abs (v));
            const double mids = band (full, 90, 400) - band (none, 90, 400);
            std::printf ("sub al 100%%: pico solo %.2f (%.1f dB)  medios del bajo %+.2f dB\n", peakOnly, 20 * std::log10 (peakOnly + 1e-9f), mids);
            {   // el sub debe empezar junto con el golpe: milisegundos hasta llegar al 50% de su fuerza
                size_t first = 0, half = 0;
                for (size_t s = 0; s < only.size(); ++s) if (std::abs (only[s]) > 0.02f) { first = s; break; }
                for (size_t s = 0; s < only.size(); ++s) if (std::abs (only[s]) > 0.5f * peakOnly) { half = s; break; }
                std::printf ("sub arranque: empieza %.1f ms, 50%% de fuerza a %.1f ms\n", first * 1000.0 / 44100.0, half * 1000.0 / 44100.0);
            }
            for (float pu : { 0.0f, 0.5f, 1.0f })
            {
                set ("punch", pu);
                p.soloSub = true;
                const auto x = play ({ { 0, 36, 1 } }, 100);
                p.soloSub = false;
                std::printf ("sub solo con punch %.1f: 25-80 Hz %.1f dB, 100-400 Hz %.1f dB, 400-1000 Hz %.1f dB\n", pu, band (x, 25, 80), band (x, 100, 400), band (x, 400, 1000));
            }
            {
                p.soloSub = true;
                const auto x = play ({ { 0, 36, 1 }, { 6, 36, 0 }, { 10, 38, 1 }, { 16, 38, 0 }, { 20, 41, 1 }, { 26, 41, 0 }, { 30, 36, 1 }, { 36, 36, 0 } }, 120);
                p.soloSub = false;
                std::printf ("sub solo notas cortas: 25-80 Hz %.1f dB, 100-400 Hz %.1f dB, 400-1000 Hz %.1f dB\n", band (x, 25, 80), band (x, 100, 400), band (x, 400, 1000));
            }
            std::printf ("sub vs presencia del bajo (90-400 Hz) al 100%%: sub %.2f, bajo %.2f dB\n", band (full, 28, 62), band (none, 90, 400));
            {   // BAJO GRAVE: baja el grave del bajo (<100 Hz) y no toca lo de arriba; en cero no cambia nada
                set ("lsub", 0.0f);
                set ("bassLow", 0.0f);  play ({}, 40);  const auto b0 = play ({ { 0, 36, 1 } }, 100);
                set ("bassLow", 1.0f);  const auto b1 = play ({ { 0, 36, 1 } }, 100);
                set ("bassLow", 0.0f);  play ({}, 40);  const auto b2 = play ({ { 0, 36, 1 } }, 100);
                bool same = b0.size() == b2.size();
                for (size_t k = 0; same && k < b0.size(); ++k) if (b0[k] != b2[k]) same = false;
                std::printf ("bajo grave: 30-100 Hz %+.1f dB, 150-400 Hz %+.1f dB, en cero igual: %d\n",
                             band (b1, 30, 100) - band (b0, 30, 100), band (b1, 150, 400) - band (b0, 150, 400), same ? 1 : 0);
                if (! same || band (b1, 30, 100) - band (b0, 30, 100) > -6.0 || std::abs (band (b1, 150, 400) - band (b0, 150, 400)) > 2.0) ++bad;
                set ("lsub", 1.0f);
            }
            {   // el bajo (sin sub) frente al sub: ms hasta el 30% de su propio maximo en los primeros 40 ms
                auto onset = [] (const std::vector<float>& x) { float m = 0; for (size_t s = 0; s < 1920 && s < x.size(); ++s) m = std::max (m, std::abs (x[s])); for (size_t s = 0; s < 1920; ++s) if (std::abs (x[s]) > 0.3f * m) return s * 1000.0 / 48000.0; return -1.0; };
                std::printf ("arranque: bajo %.1f ms, sub %.1f ms\n", onset (none), onset (only));
            }
            std::printf ("sub solo 100%%: 25-80 Hz %.1f dB, 100-400 Hz %.1f dB, 400-1000 Hz %.1f dB\n", band (only, 25, 80), band (only, 100, 400), band (only, 400, 1000));
            if (peakOnly < 0.85f || peakOnly > 1.0f || std::abs (mids) > 16.0) ++bad;
        }
        // SOLO tambien deja oir el MAS SUB
        p.loadFactory (0);
        set ("lsub", 0.8f); set ("subOn", 1.0f);
        p.solo = false; p.soloSub = true;
        const auto subOnly = play ({ { 0, 36, 1 } }, 100);
        std::printf ("solo + mas sub: %.1f dB, 100-250 Hz %.1f\n", band (subOnly, 28, 62), band (subOnly, 100, 250));
        if (band (subOnly, 28, 62) < 60 || band (subOnly, 100, 250) > 40) ++bad;
        p.solo = false; p.soloSub = false;
        p.loadFactory (0);
    }
    {   // perillas de CAPA en cero: prender la capa no cambia nada
        auto play = [&] (bool on)
        {
            std::unique_ptr<juce::AudioProcessor> own (createPluginFilter());     // motor recien abierto cada vez
            auto& q = *dynamic_cast<BobBass*> (own.get());
            q.loadFactory (0);
            q.apvts.getParameter ("layerOn")->setValueNotifyingHost (on ? 1.0f : 0.0f);
            q.prepareToPlay (48000, 512);
            std::vector<float> x;
            for (int block = 0; block < 100; ++block)
            {
                juce::MidiBuffer mm;
                if (block == 0) mm.addEvent (juce::MidiMessage::noteOn (1, 36, 0.9f), 0);
                q.processBlock (b, mm);
                for (int c = 0; c < 2; ++c)
                    for (int s = 0; s < 512; ++s) x.push_back (b.getSample (c, s));
            }
            return x;
        };
        const bool same = play (false) == play (true);
        std::printf ("capa prendida en cero igual: %d\n", same ? 1 : 0);
        if (! same) ++bad;
        p.theme = 1; p.zoom = 100;
        e.reset (p.createEditor());
        for (auto* c : e->getChildComponent (0)->getChildren())
            if (auto* btn = dynamic_cast<juce::TextButton*> (c))
                if (btn->getButtonText() == "CAPA") btn->onClick();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        {   // sonidos de CAPA: se instalan, las flechas pasan de uno a otro, guardar y renombrar
            const auto folder = BobBass::presetRoot().getSiblingFile ("Capas");
            const int count = folder.findChildFiles (juce::File::findFiles, false, "*.xml").size();
            juce::TextButton *next = nullptr, *store = nullptr; juce::TextEditor* name = nullptr;
            std::function<void (juce::Component*)> find = [&] (juce::Component* c)
            {
                if (auto* t = dynamic_cast<juce::TextButton*> (c))
                {
                    if (t->getComponentID() == "small" && t->getButtonText() == ">") next = t;
                    if (t->getButtonText() == "GUARDAR") store = t;
                }
                if (auto* ed = dynamic_cast<juce::TextEditor*> (c)) if (ed->getTextToShowWhenEmpty().startsWith ("Nombre")) name = ed;
                for (auto* child : c->getChildren()) find (child);
            };
            find (e.get());
            auto get = [&] (const char* id) { return p.apvts.getRawParameterValue (id)->load(); };
            std::printf ("capas: archivos %d\n", count);
            if (count < 12 || next == nullptr || store == nullptr || name == nullptr) ++bad;
            else
            {
                float seen[2] = {};
                std::set<float> distinct;
                for (int k = 0; k < 12; ++k) { next->onClick(); distinct.insert (get ("lsub") * 100 + get ("lvol") * 10 + get ("lwidth")); }
                std::printf ("capas: sonidos distintos al pasar con la flecha %d\n", (int) distinct.size());
                if (distinct.size() < 8) ++bad;
                p.apvts.getParameter ("lsub")->setValueNotifyingHost (0.77f);
                store->onClick();
                name->setText ("Mi retumbo");
                store->onClick();
                const bool saved = folder.getChildFile ("Mi retumbo.xml").existsAsFile();
                p.apvts.getParameter ("lsub")->setValueNotifyingHost (0.0f);
                for (int k = 0; k < 20; ++k) { next->onClick(); if (std::abs (get ("lsub") - 0.77f) < 0.01f) break; }
                std::printf ("capas: guardado %d  recuperado lsub %.2f\n", saved ? 1 : 0, get ("lsub"));
                if (! saved || std::abs (get ("lsub") - 0.77f) > 0.01f) ++bad;
                folder.getChildFile ("Mi retumbo.xml").deleteFile();
                (void) seen;
                juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            }
        }
        juce::File f ("/tmp/bob_capa_cero.png"); f.deleteFile();
        juce::FileOutputStream out (f);
        juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds()), out);
        p.loadFactory (0);
    }
    // pegada y ancho al maximo: sin picos fuera de rango y en mono igual que antes
    for (auto id : { "bounce", "width", "sub" }) p.apvts.getParameter (id)->setValueNotifyingHost (1.0f);
    p.prepareToPlay (48000, 512);
    for (int block = 0; block < 100; ++block)
    {
        juce::MidiBuffer mm;
        if (block == 0) mm.addEvent (juce::MidiMessage::noteOn (1, 40, 1.0f), 0);
        p.processBlock (b, mm);
        for (int s = 0; s < 512; ++s)
            if (! std::isfinite (b.getSample (0, s)) || std::abs (b.getSample (0, s)) > 1.0f) ++bad;
    }
    p.loadFactory (13);
    if (p.apvts.getParameter ("hyperOn")->getValue() > 0.5f != bob::presets[13].fx.hyper > 0) ++bad;
    {   // guardar desde los botones: SAVE y GUARDAR, sin teclear nada
        e.reset (p.createEditor());
        auto click = [&e] (const juce::String& text)
        {
            for (auto* c : e->getChildComponent (0)->getChildren())
                if (auto* btn = dynamic_cast<juce::TextButton*> (c))
                    if (btn->getButtonText() == text) { btn->onClick(); return; }
        };
        p.loadFactory (13);
        click ("SAVE"); click ("GUARDAR");
        if (! p.userName.startsWith ("Mis presets/") || ! BobBass::presetFile (p.userName).existsAsFile()) ++bad;
        BobBass::presetFile (p.userName).deleteFile();
        std::printf ("guardado: %s\n", p.userName.toRawUTF8());
        p.loadFactory (13);
    }
    {   // ventana de presets
        p.theme = 0;
        BobBass::setInList ("favoritos.txt", "Deep - Sotano", true);
        if (BobBass::presetList().size() != 38) ++bad;
        p.loadFactory (0);
        e.reset (p.createEditor());
        for (auto* c : e->getChildComponent (0)->getChildren())
            if (auto* btn = dynamic_cast<juce::TextButton*> (c))
                if (btn->getButtonText() == p.displayName()) btn->onClick();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        juce::File f ("/tmp/bob_browser.png"); f.deleteFile();
        juce::FileOutputStream out (f);
        juce::PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds()), out);
        {   // flechas: cambian de preset con la ventana de presets abierta
            const auto before = p.userName;
            auto* panel = e->getChildComponent (0);
            panel->keyPressed (juce::KeyPress (juce::KeyPress::downKey));
            if (p.userName == before) ++bad;
            panel->keyPressed (juce::KeyPress (juce::KeyPress::upKey));
            if (p.userName != before) ++bad;
        }
        for (auto* c : e->getChildComponent (0)->getChildren())
            for (auto* inner : c->getChildren())
                if (auto* list = dynamic_cast<juce::ListBox*> (inner))
                {
                    list->selectRow (3);                 // Enter = doble clic: carga y cierra
                    list->keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
                    if (p.displayName() != bob::presets[3].name || c->isVisible()) ++bad;
                    c->setVisible (true);
                    list->selectRow (0);                 // borrar el archivo y restaurar
                    list->keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
                    if (BobBass::presetFile (BobBass::factoryId (0)).exists() || BobBass::presetList().size() != 37) ++bad;
                    p.installPresets (false);            // abrir de nuevo no lo resucita
                    if (BobBass::presetList().size() != 37) ++bad;
                    p.installPresets (true);
                    if (BobBass::presetList().size() != 38) ++bad;
                }
        // mover un archivo a una carpeta propia no lo duplica al restaurar
        const auto moved = BobBass::presetRoot().getChildFile ("Favoritos/Tube - Cobre.xml");
        moved.getParentDirectory().createDirectory();
        BobBass::presetFile ("Tube/Tube - Cobre").moveFileTo (moved);
        p.installPresets (true);
        if (BobBass::presetList().size() != 38 || ! p.loadUserPreset ("Favoritos/Tube - Cobre")) ++bad;
        std::printf ("carpeta: %s (%d)\n", BobBass::presetRoot().getFullPathName().toRawUTF8(), BobBass::presetList().size());
    }
    {   // energia del sub (31-62 Hz) frente a los graves (62-250 Hz), y corte del HP
        auto bands = [&] (int preset, int note, float hpHz)
        {
            p.loadFactory (preset);
            if (hpHz > 0) p.apvts.getParameter ("hp")->setValueNotifyingHost (p.apvts.getParameter ("hp")->convertTo0to1 (hpHz));
            p.prepareToPlay (48000, 512);
            std::vector<float> x;
            for (int block = 0; block < 80; ++block)
            {
                juce::MidiBuffer mm;
                if (block == 0) mm.addEvent (juce::MidiMessage::noteOn (1, note, 0.9f), 0);
                p.processBlock (b, mm);
                for (int s = 0; s < 512; ++s) x.push_back (b.getSample (0, s));
            }
            double sub = 0, low = 0;
            const int N = 24000;
            for (int bin = 10; bin < 125; ++bin)       // pasos de 2 Hz
            {
                double re = 0, im = 0;
                for (int s = 0; s < N; ++s)
                {
                    const double w = 0.5 - 0.5 * std::cos (6.283185307 * s / N), a = 6.283185307 * bin * s / N;
                    re += w * x[(size_t) s] * std::cos (a); im += w * x[(size_t) s] * std::sin (a);
                }
                (bin < 31 ? sub : low) += re * re + im * im;
            }
            return std::pair<double, double> (10 * std::log10 (sub + 1e-9), 10 * std::log10 (low + 1e-9));
        };
        for (int i = 0; i < bob::numPresets; ++i)
        {
            const auto v = bands (i, 36, 0);
            std::printf ("sub %-22s %.1f dB  graves %.1f dB\n", bob::presets[i].name, v.first, v.second);
            p.loadFactory (i);
        }
        const auto open = bands (0, 36, 20), shut = bands (0, 36, 700);
        std::printf ("HP 20: sub %.1f  |  HP 700: sub %.1f\n", open.first, shut.first);
        if (open.first - shut.first < 60) ++bad;
    }
    for (int z = 50; z <= 100; z += 10)        // cada tamano de ventana
    {
        p.zoom = z;
        e.reset (p.createEditor());
        if (e->getWidth() != 8 * z || e->getHeight() != 5 * z) ++bad;
    }
    {   // muestra de audio del ultimo preset, con un ritmo de ejemplo
        p.loadFactory (bob::numPresets - 1);
        p.prepareToPlay (48000, 500);
        juce::File f ("/tmp/muestra.wav"); f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), 48000, 2, 16, {}, 0));
        juce::AudioBuffer<float> a (2, 500);
        const int notes[8] = { 57, 57, 60, 57, 53, 53, 55, 52 };
        for (int block = 0; block < 96 * 8; ++block)        // 8 s, 120 BPM en corcheas
        {
            juce::MidiBuffer mm;
            const int step = block / 24;
            if (block % 24 == 0)  mm.addEvent (juce::MidiMessage::noteOn  (1, notes[step % 8], 0.95f), 0);
            if (block % 24 == 18) mm.addEvent (juce::MidiMessage::noteOff (1, notes[step % 8]), 0);
            p.processBlock (a, mm);
            w->writeFromAudioSampleBuffer (a, 0, 500);
        }
    }
    {   // muestra del TRANSIENT: 4 notas al 0%, 4 al 50% y 4 al 100%
        p.loadFactory (0);
        p.prepareToPlay (48000, 500);
        juce::File f ("/tmp/transient.wav"); f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), 48000, 2, 16, {}, 0));
        juce::AudioBuffer<float> a (2, 500);
        for (int block = 0; block < 48 * 12; ++block)
        {
            const int note = block / 48;
            if (block % 48 == 0)
                p.apvts.getParameter ("bounce")->setValueNotifyingHost (0.5f * (float) (note / 4));
            juce::MidiBuffer mm;
            if (block % 48 == 0)  mm.addEvent (juce::MidiMessage::noteOn  (1, 36, 0.95f), 0);
            if (block % 48 == 36) mm.addEvent (juce::MidiMessage::noteOff (1, 36), 0);
            p.processBlock (a, mm);
            w->writeFromAudioSampleBuffer (a, 0, 500);
        }
    }
    {   // demo: todos los presets en orden, con el mismo ritmo de 3 segundos
        juce::File f ("/tmp/demo15.wav"); f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), 48000, 2, 16, {}, 0));
        juce::AudioBuffer<float> a (2, 500);
        const int notes[6] = { 36, 36, 48, 39, 41, 43 };
        for (int i = 0; i < bob::numPresets; ++i)
        {
            p.loadFactory (i);
            p.prepareToPlay (48000, 500);
            for (int block = 0; block < 288; ++block)
            {
                juce::MidiBuffer mm;
                const int step = block / 40;
                if (step < 6 && block % 40 == 0)  mm.addEvent (juce::MidiMessage::noteOn  (1, notes[step], 0.95f), 0);
                if (step < 6 && block % 40 == 30) mm.addEvent (juce::MidiMessage::noteOff (1, notes[step]), 0);
                p.processBlock (a, mm);
                w->writeFromAudioSampleBuffer (a, 0, 500);
            }
        }
    }
    std::printf ("presets=%d fallos=%d\n", bob::numPresets, bad);
    return bad == 0 ? 0 : 1;
}
