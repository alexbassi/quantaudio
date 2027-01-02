#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;
static constexpr int kSteps[] = { 1, 2, 4, 3, 6 };
static constexpr double kMaxSeconds = 300.0;

APVTS::ParameterLayout QuantaudioProcessor::createLayout()
{
    using F = juce::AudioParameterFloat;
    using B = juce::AudioParameterBool;
    using C = juce::AudioParameterChoice;
    APVTS::ParameterLayout l;
    auto id = [] (const char* s) { return juce::ParameterID { s, 1 }; };
    l.add (std::make_unique<B> (id ("hostSync"), "Usa BPM della DAW", true));
    l.add (std::make_unique<F> (id ("bpm"), "BPM", juce::NormalisableRange<float> (40.0f, 240.0f, 0.1f), 120.0f));
    l.add (std::make_unique<C> (id ("grid"), "Griglia", juce::StringArray { "1/4", "1/8", "1/16", "1/8 terzine", "1/16 terzine" }, 2));
    l.add (std::make_unique<F> (id ("strength"), "Intensita", juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f));
    l.add (std::make_unique<F> (id ("sensitivity"), "Sensibilita picking", juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 50.0f));
    l.add (std::make_unique<F> (id ("shift"), "Sposta griglia (ms)", juce::NormalisableRange<float> (-500.0f, 500.0f, 1.0f), 0.0f));
    l.add (std::make_unique<F> (id ("xfade"), "Crossfade (ms)", juce::NormalisableRange<float> (2.0f, 30.0f, 1.0f), 8.0f));
    l.add (std::make_unique<C> (id ("mode"), "Giunzioni", juce::StringArray { "Taglia e sposta", "Elastico (stretch)" }, 0));
    l.add (std::make_unique<B> (id ("fill"), "Riempi i vuoti", true));
    l.add (std::make_unique<B> (id ("listen"), "Ascolta quantizzato", true));
    // Band weights for onset detection
    l.add (std::make_unique<F> (id ("bandWeightSub"), "Sub-bass (<100Hz)", juce::NormalisableRange<float> (0.0f, 5.0f, 0.1f), 3.0f));
    l.add (std::make_unique<F> (id ("bandWeightLow"), "Bassi (100-200Hz)", juce::NormalisableRange<float> (0.0f, 5.0f, 0.1f), 2.5f));
    l.add (std::make_unique<F> (id ("bandWeightMid"), "Medi (200-4000Hz)", juce::NormalisableRange<float> (0.0f, 5.0f, 0.1f), 1.0f));
    l.add (std::make_unique<F> (id ("bandWeightHigh"), "Alti (>4000Hz)", juce::NormalisableRange<float> (0.0f, 5.0f, 0.1f), 0.5f));
    return l;
}

QuantaudioProcessor::QuantaudioProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      params (*this, nullptr, "STATE", createLayout())
{
    parseCommandLineArgs();  // Check for --debug flag
    if (isDebugMode())
        logDebug ("QuantaudioProcessor initialized in debug mode");
    startTimerHz (10);
}

QuantaudioProcessor::~QuantaudioProcessor()
{
    stopTimer();
    pool.removeAllJobs (true, 20000);
}

bool QuantaudioProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return out == l.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void QuantaudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples(), chans = buffer.getNumChannels();

    bool playing = false, hasPos = false;
    juce::int64 pos = 0;
    double ppq = 0.0;
    if (auto* head = getPlayHead())
        if (auto info = head->getPosition()) {
            playing = info->getIsPlaying();
            if (auto t = info->getTimeInSamples()) { pos = *t; hasPos = true; }
            if (auto q = info->getPpqPosition()) ppq = *q;
            if (auto b = info->getBpm()) hostBpm = *b;
        }
    const bool standalone = wrapperType == wrapperType_Standalone;

    // In plugin l'audio arriva dal buffer della DAW: si registra automaticamente
    // per tutto il tratto che la DAW fa passare (playback oppure render offline
    // di una selezione, che può avvenire a trasporto fermo). In standalone no.
    if (! standalone) {
        float peak = 0.0f;
        for (int c = 0; c < chans; ++c)
            peak = juce::jmax (peak, buffer.getMagnitude (c, 0, n));
        const bool signal = peak > 0.0005f;
        if (playing && ! wasPlaying) recordBlocked = false;   // nuovo play: si sblocca
        wasPlaying = playing;
        silentSamples = (playing || signal) ? 0 : silentSamples + n;
        const bool silentTooLong = silentSamples > (juce::int64) hostRate;   // ~1 s
        if (silentTooLong) recordBlocked = false;

        if ((playing || signal) && captureArmed.load() && ! recording.load()
            && ! recordBlocked.load() && ! recordConsumePending.load()) {
            recordBuffer.setSize (2, (int) (kMaxSeconds * hostRate), false, true, false);
            recorded = 0;
            recordChannels = chans;
            recordStart = pos;
            recordPpq = ppq;
            recordHasPosition = hasPos;
            recordDone = false;
            recording = true;
        }
        if (recording.load()) {
            const int rec = recorded.load();
            const int room = recordBuffer.getNumSamples() - rec;
            const bool jumped = recordHasPosition && std::abs (pos - (recordStart + rec)) > n;
            if (recordDone.load() || jumped || room <= 0 || (! playing && silentTooLong)) {
                recordDone = true;
                recordConsumePending = true;
                recordBlocked = jumped || room <= 0;   // attende un nuovo play o un silenzio
            } else {
                const int count = juce::jmin (n, room);
                for (int c = 0; c < juce::jmin (chans, recordBuffer.getNumChannels()); ++c)
                    recordBuffer.copyFrom (c, rec, buffer, c, 0, count);
                recorded = rec + count;
            }
            return;   // durante la registrazione il segnale passa invariato
        }
    }

    const juce::SpinLock::ScopedTryLockType guard (lock);
    if (! guard.isLocked() || session == nullptr) return;

    const auto& audio = session->output.ch.empty() ? session->source : session->output;
    const auto length = (juce::int64) audio.length();
    if (audio.ch.empty()) return;
    const int last = (int) audio.ch.size() - 1;

    double preview = previewPos.load();
    if (preview >= 0) {                                   // anteprima interna
        const double ratio = audio.sampleRate / hostRate;
        buffer.clear();
        for (int i = 0; i < n && preview < (double) length - 1; ++i, preview += ratio) {
            const auto k = (size_t) preview;
            const float f = (float) (preview - (double) k);
            for (int c = 0; c < chans; ++c) {
                const auto& x = audio.ch[(size_t) juce::jmin (c, last)];
                buffer.setSample (c, i, x[k] + f * (x[k + 1] - x[k]));
            }
        }
        previewPos = preview < (double) length - 1 ? preview : -1.0;
        return;
    }

    // Sostituzione allineata alla timeline della DAW (audio registrato).
    // "Applica" la rende attiva anche a trasporto fermo, per i render offline.
    if (hasPos && applyMode.load() && session->hasHostPosition
        && std::abs (audio.sampleRate - hostRate) < 1.0) {
        for (int i = 0; i < n; ++i) {
            const auto k = pos + i - session->hostStart;
            if (k < 0 || k >= length) continue;
            for (int c = 0; c < chans; ++c)
                buffer.setSample (c, i, audio.ch[(size_t) juce::jmin (c, last)][(size_t) k]);
        }
    }
}

double QuantaudioProcessor::getEffectiveBpm() const
{
    const double host = hostBpm.load();
    if (params.getRawParameterValue ("hostSync")->load() > 0.5f && host > 0) return host;
    return params.getRawParameterValue ("bpm")->load();
}

qa::Settings QuantaudioProcessor::readSettings (const Session& s) const
{
    auto v = [this] (const char* id) { return (double) params.getRawParameterValue (id)->load(); };
    qa::Settings q;
    q.bpm = getEffectiveBpm();
    q.stepsPerBeat = kSteps[juce::jlimit (0, 4, (int) v ("grid"))];
    q.strength = v ("strength") / 100.0;
    q.crossfadeMs = v ("xfade");
    q.fillGaps = v ("fill") > 0.5;
    q.mode = v ("mode") > 0.5 ? qa::JoinMode::Elastic : qa::JoinMode::Slice;
    // Band weights for onset detection
    q.bandWeightSub = v ("bandWeightSub");
    q.bandWeightLow = v ("bandWeightLow");
    q.bandWeightMid = v ("bandWeightMid");
    q.bandWeightHigh = v ("bandWeightHigh");
    // Con la posizione host la griglia coincide con quella della DAW, altrimenti si stima la fase.
    const double sr = s.source.sampleRate;
    q.gridOffset = s.hasHostPosition ? -s.hostPpq * sr * 60.0 / q.bpm
                                     : qa::estimateGridOffset (s.points, q.bpm, sr);
    q.gridOffset += v ("shift") * 0.001 * sr;
    return q;
}

void QuantaudioProcessor::publish (std::shared_ptr<const Session> next)
{
    std::shared_ptr<const Session> old;   // liberata fuori dal lock
    const juce::SpinLock::ScopedLockType l (lock);
    old = std::move (session);
    session = std::move (next);
}

void QuantaudioProcessor::submit (std::shared_ptr<Session> s, bool analyse, bool repick, bool render)
{
    const double sensitivity = params.getRawParameterValue ("sensitivity")->load() / 100.0;  // Now configurable from UI
    auto settings = readSettings (*s);
    const bool needOffset = analyse || repick;
    const double shift = params.getRawParameterValue ("shift")->load() * 0.001;
    const int id = ++generation;
    ++jobs;

    if (isDebugMode())
    {
        logDebug ("=== Submit called ===");
        logDebug ("analyse: " + juce::String (analyse ? "true" : "false") + ", repick: " + juce::String (repick ? "true" : "false") + ", render: " + juce::String (render ? "true" : "false"));
        logDebug ("Settings: BPM=" + juce::String (settings.bpm) + ", strength=" + juce::String (settings.strength));
        logDebug ("Band weights: sub=" + juce::String (settings.bandWeightSub) + ", low=" + juce::String (settings.bandWeightLow) +
                  ", mid=" + juce::String (settings.bandWeightMid) + ", high=" + juce::String (settings.bandWeightHigh));
        logDebug ("Grid: stepsPerBeat=" + juce::String (settings.stepsPerBeat) + ", gridOffset=" + juce::String (settings.gridOffset));
        logDebug ("Junctions: mode=" + juce::String (settings.mode == qa::JoinMode::Elastic ? "Elastic" : "Slice") +
                  ", fillGaps=" + juce::String (settings.fillGaps ? "true" : "false") + ", crossfadeMs=" + juce::String (settings.crossfadeMs));
    }

    bool debugEnabled = isDebugMode();  // Capture this flag for the lambda
    pool.addJob ([this, s, analyse, repick, render, sensitivity, settings, needOffset, shift, id, debugEnabled]() mutable {
        if (analyse) {
            s->onsets = qa::computeOnsets (s->source, settings);
            if (debugEnabled) {
                DebugLogger::getInstance().log ("Onsets detected: " + juce::String (s->onsets.envelope.size()) + " envelope frames, rate: " + juce::String (s->onsets.envRate));
                // Log first and last few envelope values for debugging
                if (!s->onsets.envelope.empty()) {
                    juce::String envStr;
                    int n = std::min (10, (int) s->onsets.envelope.size());
                    for (int i = 0; i < n; ++i)
                        envStr += juce::String (s->onsets.envelope[i], 3) + " ";
                    DebugLogger::getInstance().log ("First " + juce::String (n) + " envelope values: " + envStr);
                }
            }
        }
        if (analyse || repick) {
            s->points = qa::pickSnapPoints (s->source, s->onsets, sensitivity);
            s->tempo = qa::estimateTempo (s->onsets, s->points, s->source.sampleRate);
            if (debugEnabled) {
                DebugLogger::getInstance().log ("Snap points picked: " + juce::String (s->points.size()) + " points");
                DebugLogger::getInstance().log ("Pick sensitivity used: " + juce::String (sensitivity, 3));
                // Log first few snap points for debugging
                if (!s->points.empty()) {
                    juce::String ptsStr;
                    int n = std::min (10, (int) s->points.size());
                    for (int i = 0; i < n; ++i)
                        ptsStr += "sample=" + juce::String (s->points[i].sample) + " str=" + juce::String (s->points[i].strength, 3) + " ";
                    DebugLogger::getInstance().log ("First " + juce::String (n) + " snap points: " + ptsStr);
                }
                DebugLogger::getInstance().log ("Estimated tempo: " + juce::String (s->tempo.bpm, 2) + " BPM, confidence: " + juce::String (s->tempo.confidence, 2));
            }
        }
        if (analyse) s->stage = QaStage::analyzed;
        if (render) {
            if (needOffset && ! s->hasHostPosition) {
                settings.gridOffset = qa::estimateGridOffset (s->points, settings.bpm, s->source.sampleRate);
                if (debugEnabled)
                    DebugLogger::getInstance().log ("Estimated grid offset: " + juce::String (settings.gridOffset) + " samples");
                settings.gridOffset = qa::alignGridToFirstSnap (s->points, settings.bpm, s->source.sampleRate, settings.gridOffset);
                if (debugEnabled)
                    DebugLogger::getInstance().log ("Aligned grid offset to first snap: " + juce::String (settings.gridOffset) + " samples");
                settings.gridOffset += shift * s->source.sampleRate;
                if (debugEnabled)
                    DebugLogger::getInstance().log ("Final grid offset after shift: " + juce::String (settings.gridOffset) + " samples");
            }
            s->settings = settings;
            s->segments = qa::planSegments (s->source.length(), s->points, s->source.sampleRate, settings);
            if (debugEnabled)
                DebugLogger::getInstance().log ("Segments planned: " + juce::String (s->segments.size()) + " segments");
            for (const auto& mv : s->segDelta)                // scostamenti manuali dell'utente
                for (auto& g : s->segments)
                    if (g.onsetSrc == mv.first) { g.dstStart += mv.second; g.onsetDst += mv.second; }
            s->output = qa::render (s->source, s->segments, settings);
            if (debugEnabled)
                DebugLogger::getInstance().log ("Render complete. Output length: " + juce::String (s->output.length()) + " samples");
            s->stage = QaStage::quantized;
        }
        if (id == generation.load()) publish (s);
        --jobs;
    });
}

void QuantaudioProcessor::timerCallback()
{
    if (recordDone.load() && recording.load()) finishCapture();

    const auto current = getSession();
    if (current == nullptr || isBusy() || current->stage == QaStage::acquired) return;

    juce::String signature (getEffectiveBpm(), 3);
    for (auto* id : { "grid", "strength", "sensitivity", "shift", "xfade", "mode", "fill", "bandWeightSub", "bandWeightLow", "bandWeightMid", "bandWeightHigh" })
        signature << "/" << params.getRawParameterValue (id)->load();

    if (signature != lastSignature) {
        lastSignature = signature;
        submit (std::make_shared<Session> (*current), false, false,
                current->stage == QaStage::quantized);
    }
}

void QuantaudioProcessor::loadFile (const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr) { message = "Formato non riconosciuto: usa WAV, AIFF o FLAC."; return; }
    if (reader->lengthInSamples > (juce::int64) (kMaxSeconds * reader->sampleRate)) {
        message = juce::String::fromUTF8 ("File troppo lungo: il limite \xc3\xa8 5 minuti."); return;
    }
    const int len = (int) reader->lengthInSamples, chans = juce::jlimit (1, 2, (int) reader->numChannels);
    juce::AudioBuffer<float> temp (chans, len);
    reader->read (&temp, 0, len, 0, true, chans > 1);

    auto s = std::make_shared<Session>();
    s->sourcePath = file.getFullPathName();
    s->source.sampleRate = reader->sampleRate;
    for (int c = 0; c < chans; ++c)
        s->source.ch.emplace_back (temp.getReadPointer (c), temp.getReadPointer (c) + len);
    message = file.getFileName();
    previewPos = -1.0;
    lastSignature.clear();
    publish (s);   // la sessione resta "acquired": l'analisi parte dal pulsante Analizza
}

void QuantaudioProcessor::analyze()
{
    if (wrapperType == wrapperType_Standalone) {
        const auto current = getSession();
        if (current == nullptr) { message = "Carica prima un file audio."; return; }
        message = "Analisi in corso...";
        submit (std::make_shared<Session> (*current), true, false, false);
    } else {
        if (isRecording() || recordConsumePending.load()) return;
        captureArmed = true;
        recordBlocked = false;
        message = "Acquisizione attiva: avvia la riproduzione nella DAW.";
    }
}

void QuantaudioProcessor::analyzeWithAI()
{
    if (wrapperType != wrapperType_Standalone) { message = "AI analysis only available in standalone."; return; }
    const auto current = getSession();
    if (current == nullptr) { message = "Carica prima un file audio."; return; }
    if (current->sourcePath.isEmpty()) { message = "Audio source path not available."; return; }

    juce::File sourceFile (current->sourcePath);
    if (! sourceFile.exists()) {
        message = "File sorgente non trovato: " + current->sourcePath;
        return;
    }

    // Check if mmw.exe exists in the same directory as the executable
    juce::File exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    juce::File mmw = exe.getSiblingFile ("mmw.exe");
    if (! mmw.exists()) {
        message = "mmw.exe non trovato in: " + mmw.getFullPathName() + ". Usa Analisi classica.";
        return;
    }

    // Create temporary JSON output path
    juce::File tempJson = juce::File::getSpecialLocation (juce::File::tempDirectory)
                            .getChildFile ("quantaudio_ai_" + juce::String::toHexString (juce::Time::currentTimeMillis()) + ".json");

    // Run mmw.exe as subprocess
    juce::StringArray args;
    args.add (mmw.getFullPathName());
    args.add (current->sourcePath);
    args.add (tempJson.getFullPathName());
    
    // Pass BPM (required - mmw no longer auto-detects)
    double bpmToUse = current->tempo.bpm > 0 ? current->tempo.bpm : 120.0;
    args.add ("--bpm");
    args.add (juce::String (bpmToUse));

    message = "Analisi AI in corso...";
    juce::ChildProcess child;
    if (! child.start (args)) {
        message = "Impossibile avviare mmw.exe.";
        return;
    }

    // Wait for completion (blocking for now - should be async in production)
    const int timeoutMs = 30000;  // 30 seconds
    if (! child.waitForProcessToFinish (timeoutMs)) {
        child.kill();
        message = "Analisi AI timeout (>30s). Usa Analisi classica.";
        return;
    }

    if (child.getExitCode() != 0) {
        message = "Analisi AI fallita. Usa Analisi classica.";
        return;
    }

    // Parse JSON output
    juce::File jsonFile = tempJson;
    if (! jsonFile.exists()) {
        message = "Output AI non trovato. Usa Analisi classica.";
        return;
    }

    juce::String jsonContent = jsonFile.loadFileAsString();
    if (jsonContent.isEmpty()) {
        message = "Output AI vuoto. Usa Analisi classica.";
        return;
    }

    // Parse JSON using juce::var
    juce::var json = juce::JSON::parse (jsonContent);
    if (! json.isObject()) {
        message = "Output AI non valido JSON. Usa Analisi classica.";
        return;
    }

    auto* jsonObj = json.getDynamicObject();
    if (jsonObj == nullptr) {
        message = "Output AI non valido JSON. Usa Analisi classica.";
        return;
    }

    // Extract BPM
    juce::var bpmVar = json["bpm"];
    double aiBpm = bpmVar.isDouble() || bpmVar.isInt() ? (double) bpmVar : 120.0;

    // Extract snap points
    juce::var snapPointsVar = json["snap_points"];
    if (! snapPointsVar.isArray()) {
        message = "Output AI snap_points non valido. Usa Analisi classica.";
        return;
    }

    auto* snapArray = snapPointsVar.getArray();
    std::vector<qa::SnapPoint> aiPoints;
    if (snapArray != nullptr) {
        for (auto& item : *snapArray) {
            if (item.isObject()) {
                juce::var sampleVar = item["sample"];
                juce::var strengthVar = item["strength"];
                long sample = sampleVar.isInt() || sampleVar.isInt64() ? static_cast<long> ((juce::int64) sampleVar) : 0;
                float strength = strengthVar.isDouble() || strengthVar.isInt() ? static_cast<float> ((double) strengthVar) : 1.0f;
                aiPoints.push_back ({ sample, strength });
            }
        }
    }

    // Apply AI results to session
    auto s = std::make_shared<Session> ();
    s->sourcePath = current->sourcePath;
    s->source.sampleRate = current->source.sampleRate;
    s->source.ch = current->source.ch;  // Copy audio data
    s->points = aiPoints;
    s->tempo.bpm = aiBpm;
    s->tempo.confidence = 1.0;  // AI provides high confidence
    s->stage = QaStage::analyzed;
    publish (s);
    message = juce::String ("Analisi AI completata: ") + juce::String ((int) aiPoints.size()) + " snap point, " + juce::String (aiBpm, 1) + " BPM";

    // Clean up temp file
    tempJson.deleteFile();
}

void QuantaudioProcessor::quantize()
{
    const auto current = getSession();
    if (current == nullptr || isBusy()) return;
    if (current->stage < QaStage::analyzed) { message = "Analizza prima l'audio."; return; }
    message = "Quantizzazione in corso...";
    submit (std::make_shared<Session> (*current), false, false, true);
}

void QuantaudioProcessor::finishCapture()
{
    recording = false;
    recordDone = false;
    const int len = recorded.exchange (0);
    if (len > 1024) {
        auto s = std::make_shared<Session>();
        s->source.sampleRate = hostRate;
        for (int c = 0; c < juce::jmin (2, recordChannels); ++c)
            s->source.ch.emplace_back (recordBuffer.getReadPointer (c), recordBuffer.getReadPointer (c) + len);
        s->hasHostPosition = recordHasPosition;
        s->hostStart = recordStart;
        s->hostPpq = recordPpq;
        message = "Audio registrato dalla DAW";
        captureArmed = false;
        lastSignature.clear();
        submit (s, true, false, false);
    } else message = "Nessun audio registrato.";
    recordBuffer.setSize (0, 0);
    recordConsumePending = false;
}

void QuantaudioProcessor::togglePreview() { previewPos = isPreviewing() || getSession() == nullptr ? -1.0 : 0.0; }

void QuantaudioProcessor::detectBpm()
{
    const auto s = getSession();
    if (s == nullptr || s->tempo.bpm <= 0) { message = "Carica un file o riproduci prima una traccia ritmica."; return; }
    auto set = [this] (const char* id, float value) {
        auto* p = params.getParameter (id);
        p->setValueNotifyingHost (p->convertTo0to1 (value));
    };
    set ("hostSync", 0.0f);
    set ("bpm", (float) s->tempo.bpm);
    message = "BPM stimati: " + juce::String (s->tempo.bpm, 1)
            + juce::String::fromUTF8 (" (affidabilit\xc3\xa0 ") + juce::String (juce::roundToInt (s->tempo.confidence * 100)) + "%)";
}

void QuantaudioProcessor::moveSnapPoint (long sample, long tolerance, long newSample)
{
    const auto current = getSession();
    if (current == nullptr || isBusy() || current->stage < QaStage::analyzed) return;
    auto s = std::make_shared<Session> (*current);
    auto it = std::find_if (s->points.begin(), s->points.end(),
                            [&] (const qa::SnapPoint& p) { return std::abs (p.sample - sample) <= tolerance; });
    if (it == s->points.end()) return;
    it->sample = juce::jlimit (0L, (long) s->source.length() - 1, newSample);
    std::sort (s->points.begin(), s->points.end(),
               [] (const qa::SnapPoint& a, const qa::SnapPoint& b) { return a.sample < b.sample; });
    submit (s, false, false, current->stage == QaStage::quantized);
}

void QuantaudioProcessor::moveSegment (long onsetSrc, long delta)
{
    if (delta == 0) return;
    const auto current = getSession();
    if (current == nullptr || isBusy() || current->stage != QaStage::quantized) return;
    auto s = std::make_shared<Session> (*current);
    auto& v = s->segDelta;
    const auto it = std::find_if (v.begin(), v.end(),
                                  [&] (const std::pair<long, long>& p) { return p.first == onsetSrc; });
    if (it != v.end()) it->second += delta;
    else v.push_back ({ onsetSrc, delta });
    submit (s, false, false, true);
}

void QuantaudioProcessor::toggleSnapPoint (long sample, long tolerance)
{
    const auto current = getSession();
    if (current == nullptr || isBusy() || current->stage < QaStage::analyzed) return;
    auto s = std::make_shared<Session> (*current);
    auto it = std::find_if (s->points.begin(), s->points.end(),
                            [&] (const qa::SnapPoint& p) { return std::abs (p.sample - sample) <= tolerance; });
    if (it != s->points.end()) s->points.erase (it);
    else {
        s->points.push_back ({ sample, 1.0f });
        std::sort (s->points.begin(), s->points.end(),
                   [] (const qa::SnapPoint& a, const qa::SnapPoint& b) { return a.sample < b.sample; });
    }
    submit (s, false, false, current->stage == QaStage::quantized);
}

bool QuantaudioProcessor::exportWav (const juce::File& file)
{
    const auto s = getSession();
    if (s == nullptr || s->stage != QaStage::quantized) { message = "Premi prima Quantizza."; return false; }
    file.deleteFile();
    std::unique_ptr<juce::FileOutputStream> stream (file.createOutputStream());
    if (stream == nullptr) { message = "Impossibile scrivere il file."; return false; }
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream.get(), s->output.sampleRate,
                                                     (unsigned int) s->output.ch.size(), 24, {}, 0));
    if (writer == nullptr) return false;
    stream.release();   // ora appartiene al writer
    std::vector<const float*> data;
    for (const auto& c : s->output.ch) data.push_back (c.data());
    const bool ok = writer->writeFromFloatArrays (data.data(), (int) data.size(), (int) s->output.length());
    message = ok ? "Esportato: " + file.getFileName() : juce::String ("Errore di scrittura.");
    return ok;
}

void QuantaudioProcessor::getStateInformation (juce::MemoryBlock& data)
{
    if (auto xml = params.copyState().createXml()) copyXmlToBinary (*xml, data);
}

void QuantaudioProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (params.state.getType()))
            params.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* QuantaudioProcessor::createEditor() { return new QuantaudioEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new QuantaudioProcessor(); }
