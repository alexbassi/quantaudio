#include "PluginEditor.h"
using namespace palette;

Look::Look()
{
    setColour (juce::Label::textColourId, dim);
    setColour (juce::TextButton::textColourOffId, text);
    setColour (juce::TextButton::textColourOnId, bg);
    setColour (juce::ToggleButton::textColourId, text);
    setColour (juce::ToggleButton::tickColourId, snapped);
    setColour (juce::ToggleButton::tickDisabledColourId, dim);
    setColour (juce::ComboBox::backgroundColourId, bg);
    setColour (juce::ComboBox::outlineColourId, line);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, line);
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
}

void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float from, float to, juce::Slider&)
{
    const auto area = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (6.0f);
    const float r = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f;
    const auto c = area.getCentre();
    const float angle = from + pos * (to - from);
    juce::Path back, value;
    back.addCentredArc (c.x, c.y, r, r, 0, from, to, true);
    value.addCentredArc (c.x, c.y, r, r, 0, from, angle, true);
    const juce::PathStrokeType stroke (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.setColour (line);    g.strokePath (back, stroke);
    g.setColour (snapped); g.strokePath (value, stroke);
    g.setColour (text);
    g.drawLine ({ c.getPointOnCircumference (r * 0.35f, angle), c.getPointOnCircumference (r * 0.75f, angle) }, 2.5f);
}

void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const auto area = b.getLocalBounds().toFloat().reduced (1.0f);
    const auto fill = b.getToggleState() ? snapped : (down ? line.brighter (0.2f) : over ? line : panel);
    g.setColour (fill);
    g.fillRoundedRectangle (area, 8.0f);
    g.setColour (b.hasKeyboardFocus (true) ? snapped : line);
    g.drawRoundedRectangle (area, 8.0f, 1.0f);
}

void TimelineView::clampView()
{
    viewSize = juce::jlimit (0.005, 1.0, viewSize);
    viewStart = juce::jlimit (0.0, 1.0 - viewSize, viewStart);
}

void TimelineView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const double at = viewStart + e.position.x / getWidth() * viewSize;
    viewSize *= w.deltaY > 0 ? 0.8 : 1.25;
    viewSize = juce::jlimit (0.005, 1.0, viewSize);
    viewStart = at - e.position.x / getWidth() * viewSize;
    clampView();
    repaint();
}

int TimelineView::handleAt (const juce::MouseEvent& e)
{
    const auto s = proc.getSession();
    if (s == nullptr) return 0;
    total = (double) juce::jmax (1L, s->output.ch.empty() ? s->source.length() : s->output.length());
    const float h = (float) getHeight(), laneH = h * 0.36f;
    const float topY = 8.0f, bottomY = h - laneH - 8.0f;
    if (s->stage >= QaStage::analyzed && e.position.y >= topY && e.position.y <= topY + laneH)
        for (size_t i = 0; i < s->points.size(); ++i)
            if (std::abs (sampleToX (s->points[i].sample) - e.position.x) < 7.0) return (int) i + 1;
    if (s->stage == QaStage::quantized && e.position.y >= bottomY && e.position.y <= bottomY + laneH)
        for (size_t i = 0; i < s->segments.size(); ++i)
            if (s->segments[i].onsetSrc >= 0 && std::abs (sampleToX (s->segments[i].onsetDst) - e.position.x) < 7.0)
                return -(int) i - 1;
    return 0;
}

void TimelineView::mouseMove (const juce::MouseEvent& e)
{
    if (drag == Drag::none)
        setMouseCursor (handleAt (e) != 0 ? juce::MouseCursor::LeftRightResizeCursor
                                         : juce::MouseCursor::NormalCursor);
}

void TimelineView::mouseDown (const juce::MouseEvent& e)
{
    dragStart = viewStart;
    drag = Drag::none;
    dragIndex = -1;
    const int hit = handleAt (e);
    const auto s = proc.getSession();
    if (hit > 0 && s != nullptr) {
        drag = Drag::point;
        dragIndex = hit - 1;
        dragX = e.position.x;
        dragPointFrom = s->points[(size_t) dragIndex].sample;
        dragGhostSample = dragPointFrom;
    } else if (hit < 0 && s != nullptr) {
        drag = Drag::segment;
        dragIndex = -1 - hit;
        dragX = e.position.x;
        dragSegKey = s->segments[(size_t) dragIndex].onsetSrc;
        dragSegDelta = 0;
    }
}

void TimelineView::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::point) {
        dragGhostSample = (long) xToSample (e.position.x);
        repaint();
        return;
    }
    if (drag == Drag::segment) {
        dragSegDelta = (long) std::llround ((e.position.x - dragX) / (double) getWidth() * viewSize * total);
        repaint();
        return;
    }
    viewStart = dragStart - e.getDistanceFromDragStartX() / (double) getWidth() * viewSize;
    clampView();
    repaint();
}

void TimelineView::mouseUp (const juce::MouseEvent&)
{
    if (drag == Drag::point && proc.getSession() != nullptr) {
        const long tol = (long) (6.0 / getWidth() * viewSize * total);
        if (dragGhostSample != dragPointFrom)
            proc.moveSnapPoint (dragPointFrom, tol, dragGhostSample);
    } else if (drag == Drag::segment) {
        if (dragSegDelta != 0) proc.moveSegment (dragSegKey, dragSegDelta);
    }
    drag = Drag::none;
    dragIndex = -1;
    repaint();
}

void TimelineView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.position.y < (float) getHeight() * 0.42f)   // solo sulla corsia originale
        proc.toggleSnapPoint ((long) xToSample (e.position.x), (long) (6.0 / getWidth() * viewSize * total));
}

void TimelineView::paint (juce::Graphics& g)
{
    g.setColour (panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);

    const float h = (float) getHeight(), laneH = h * 0.36f;
    const float topY = 8.0f, bottomY = h - laneH - 8.0f;

    auto wave = [&] (const float* d, long len, float y, juce::Colour colour) {
        g.setColour (colour);
        const float mid = y + laneH * 0.5f;
        for (int x = 0; x < getWidth(); ++x) {
            const long from = juce::jmax (0L, (long) xToSample (x)), to = juce::jmin (len, (long) xToSample (x + 1) + 1);
            float peak = 0;
            const long stride = juce::jmax (1L, (to - from) / 200);
            for (long i = from; i < to; i += stride) peak = juce::jmax (peak, std::abs (d[i]));
            const float half = juce::jmin (1.0f, peak) * laneH * 0.48f;
            g.fillRect ((float) x, mid - half, 1.0f, juce::jmax (1.0f, 2.0f * half));
        }
    };

    // In plugin la anteprima mostra sempre l'audio in ingresso dalla DAW
    // mentre viene registrato; poi subentra la sessione elaborata.
    const long recLen = proc.getRecordingLength();
    if (const float* rec = proc.getRecordingChannel (0); rec != nullptr && recLen > 32) {
        total = (double) recLen;
        const float y = (h - laneH) * 0.5f;
        wave (rec, recLen, y, original);
        g.setColour (dim);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText ("Audio in ingresso dalla DAW", 10, (int) (y + laneH) + 2, 260, 16, juce::Justification::left);
        return;
    }

    const auto s = proc.getSession();
    if (s == nullptr) {
        g.setColour (text);
        g.setFont (juce::FontOptions (20.0f));
        g.drawText (proc.isBusy() ? juce::String ("Analisi in corso...")
                    : proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone
                        ? juce::String::fromUTF8 ("Trascina qui un file audio")
                        : juce::String ("In attesa di audio: avvia la riproduzione nella DAW"),
                    getLocalBounds(), juce::Justification::centred);
        return;
    }
    total = (double) juce::jmax (1L, s->output.ch.empty() ? s->source.length() : s->output.length());

    // Griglia sulla corsia quantizzata
    const auto& q = s->settings;
    const double step = s->output.sampleRate * 60.0 / q.bpm / q.stepsPerBeat;
    if (step / (total * viewSize) * getWidth() > 4.0) {
        for (auto k = (long long) std::floor ((xToSample (0) - q.gridOffset) / step);; ++k) {
            const float x = (float) sampleToX (q.gridOffset + (double) k * step);
            if (x > (float) getWidth()) break;
            const bool beat = ((k % q.stepsPerBeat) + q.stepsPerBeat) % q.stepsPerBeat == 0;
            g.setColour (line.withAlpha (beat ? 1.0f : 0.45f));
            g.fillRect (x, bottomY, 1.0f, laneH);
        }
    }

    if (! s->source.ch.empty()) wave (s->source.ch[0].data(), s->source.length(), topY, original);
    if (! s->output.ch.empty()) wave (s->output.ch[0].data(), s->output.length(), bottomY, snapped.withAlpha (0.85f));

    // Marcatori degli snap point sulla corsia originale (intensita' = opacita')
    for (const auto& p : s->points) {
        const float x = (float) sampleToX (p.sample);
        if (x < -6.0f || x > (float) getWidth() + 6.0f) continue;
        g.setColour (dim.withAlpha (0.35f + 0.65f * p.strength));
        juce::Path tri;
        tri.addTriangle (x - 4.0f, topY + 2.0f, x + 4.0f, topY + 2.0f, x, topY + 10.0f);
        g.fillPath (tri);
    }

    for (const auto& seg : s->segments) {
        if (seg.onsetSrc < 0) continue;
        const float a = (float) sampleToX ((double) seg.onsetSrc), b = (float) sampleToX ((double) seg.onsetDst);
        const double ms = (double) (seg.onsetSrc - seg.onsetDst) * 1000.0 / s->source.sampleRate;
        const auto colour = std::abs (ms) < 3.0 ? snapped : (ms < 0 ? early : late);
        g.setColour (colour);
        g.fillRect (a, topY, 1.5f, laneH);
        g.drawLine (a, topY + laneH, b, bottomY, 1.5f);
        g.fillRect (b, bottomY, 1.5f, laneH);
    }

    // Fantasma durante il trascinamento
    if (drag == Drag::point && dragIndex >= 0 && dragIndex < (int) s->points.size()) {
        const float x = (float) sampleToX (dragGhostSample);
        g.setColour (snapped);
        juce::Path tri;
        tri.addTriangle (x - 5.0f, topY + 1.0f, x + 5.0f, topY + 1.0f, x, topY + 13.0f);
        g.fillPath (tri);
        g.drawLine (x, topY, x, topY + laneH, 1.0f);
    } else if (drag == Drag::segment && dragIndex >= 0 && dragIndex < (int) s->segments.size()) {
        const auto& sg = s->segments[(size_t) dragIndex];
        const float a = (float) sampleToX (sg.onsetSrc);
        const float b = (float) sampleToX ((double) sg.onsetDst + (double) dragSegDelta);
        g.setColour (snapped.withAlpha (0.9f));
        g.drawLine (a, topY + laneH, b, bottomY, 1.5f);
        g.fillRect (b, bottomY, 1.5f, laneH);
    }

    g.setColour (dim);
    g.setFont (juce::FontOptions (13.0f));
    g.drawText ("Originale", 10, (int) (topY + laneH) + 2, 120, 16, juce::Justification::left);
    g.drawText ("Quantizzata", 10, (int) bottomY - 18, 120, 16, juce::Justification::left);

    if (proc.isPreviewing()) {
        g.setColour (text);
        g.fillRect ((float) sampleToX (proc.getPreviewPosition()), 0.0f, 1.0f, h);
    }
}

void DragHandle::paint (juce::Graphics& g)
{
    juce::Path p;
    p.addRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 8.0f);
    const float dashes[] = { 4.0f, 3.0f };
    juce::Path dashed;
    juce::PathStrokeType (1.2f).createDashedStroke (dashed, p, dashes, 2);
    g.setColour (snapped);
    g.fillPath (dashed);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText ("Trascina nel progetto", getLocalBounds(), juce::Justification::centred);
}

void DragHandle::mouseDrag (const juce::MouseEvent&)
{
    if (dragging || proc.getSession() == nullptr) return;
    dragging = true;
    // Cartella permanente: la DAW puo' referenziare il file invece di copiarlo.
    auto dir = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Quantaudio");
    dir.createDirectory();
    const auto file = dir.getNonexistentChildFile ("quantizzata", ".wav");
    if (proc.exportWav (file))
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
}

QuantaudioEditor::QuantaudioEditor (QuantaudioProcessor& p)
    : AudioProcessorEditor (p), proc (p), timeline (p), drag (p)
{
    pluginMode = proc.wrapperType != juce::AudioProcessor::wrapperType_Standalone;
    setLookAndFeel (&look);
    for (juce::Component* c : { (juce::Component*) &timeline, (juce::Component*) &drag,
                                (juce::Component*) &play, (juce::Component*) &analyze,
                                (juce::Component*) &quantize, (juce::Component*) &save,
                                (juce::Component*) &detect, (juce::Component*) &sync, (juce::Component*) &fill,
                                (juce::Component*) &listen, (juce::Component*) &grid, (juce::Component*) &mode })
        addAndMakeVisible (c);
    if (! pluginMode) {
        addAndMakeVisible (load);
        load.onClick = [this] { chooseFile (false); };
    } else {
        addAndMakeVisible (apply);
        apply.onClick = [this] { /*proc.setApplyEnabled (apply.getToggleState());*/ };
    }

    analyze.onClick = [this] { proc.analyze(); };
    quantize.onClick = [this] { proc.quantize(); };
    save.onClick = [this] { chooseFile (true); };
    play.onClick = [this] { proc.togglePreview(); };
    detect.onClick = [this] { proc.detectBpm(); };

    for (auto* s : { &bpm, &strength, &sensitivity, &shift, &xfade }) {
        s->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 20);
        addAndMakeVisible (s);
    }
    grid.addItemList (p.params.getParameter ("grid")->getAllValueStrings(), 1);
    mode.addItemList (p.params.getParameter ("mode")->getAllValueStrings(), 1);

    const std::pair<const char*, juce::Slider*> sl[] = { { "bpm", &bpm }, { "strength", &strength },
        { "sensitivity", &sensitivity }, { "shift", &shift }, { "xfade", &xfade } };
    for (auto& s : sl) sliders.push_back (std::make_unique<APVTS::SliderAttachment> (p.params, s.first, *s.second));
    const std::pair<const char*, juce::Button*> bt[] = { { "hostSync", &sync }, { "fill", &fill }, { "listen", &listen } };
    for (auto& b : bt) buttons.push_back (std::make_unique<APVTS::ButtonAttachment> (p.params, b.first, *b.second));
    combos.push_back (std::make_unique<APVTS::ComboBoxAttachment> (p.params, "grid", grid));
    combos.push_back (std::make_unique<APVTS::ComboBoxAttachment> (p.params, "mode", mode));

    const char* names[] = { "Tempo (BPM)", "Intensit\xc3\xa0 %", "Sensibilit\xc3\xa0 %", "Sposta griglia ms", "Crossfade ms", "Griglia", "Giunzioni" };
    for (int i = 0; i < 7; ++i) {
        labels[i].setText (juce::String::fromUTF8 (names[i]), juce::dontSendNotification);
        labels[i].setJustificationType (i < 5 ? juce::Justification::centred : juce::Justification::left);
        addAndMakeVisible (labels[i]);
    }
    setResizable (true, true);
    setResizeLimits (1060, 560, 1800, 1100);
    setSize (1160, 620);
    startTimerHz (20);
}

void QuantaudioEditor::chooseFile (bool saving)
{
    chooser = std::make_unique<juce::FileChooser> (saving ? "Esporta WAV" : "Carica audio",
                                                   juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                   saving ? "*.wav" : "*.wav;*.aif;*.aiff;*.flac");
    const int flags = juce::FileBrowserComponent::canSelectFiles
                    | (saving ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting
                              : juce::FileBrowserComponent::openMode);
    chooser->launchAsync (flags, [this, saving] (const juce::FileChooser& fc) {
        const auto f = fc.getResult();
        if (f == juce::File()) return;
        if (saving) proc.exportWav (f.withFileExtension ("wav"));
        else proc.loadFile (f);
    });
}

void QuantaudioEditor::timerCallback()
{
    play.setButtonText (proc.isPreviewing() ? "Ferma" : "Anteprima");
    const auto stage = proc.getStage();
    const auto current = proc.getSession();
    analyze.setEnabled (! proc.isBusy()
                        && (pluginMode ? ! proc.isRecording() : current != nullptr));
    quantize.setEnabled (! proc.isBusy() && stage >= QaStage::analyzed);
    if (pluginMode) {
        apply.setEnabled (! proc.isBusy() && stage == QaStage::quantized
                          && current != nullptr && current->hasHostPosition);
        apply.setToggleState (proc.isApplyEnabled(), juce::dontSendNotification);
    }
    const bool synced = sync.getToggleState();
    bpm.setEnabled (! synced);
    bpm.setAlpha (synced ? 0.4f : 1.0f);
    labels[0].setText (synced ? "In uso: " + juce::String (proc.getEffectiveBpm(), 1) + " BPM"
                              : juce::String ("Tempo (BPM)"), juce::dontSendNotification);
    repaint();
}

void QuantaudioEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    g.setColour (text);
    g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    g.drawText ("Quantaudio", 18, 12, 180, 34, juce::Justification::left);

    g.setColour (dim);
    g.setFont (juce::FontOptions (14.0f));
    auto status = proc.isRecording() ? juce::String ("Registrazione audio dalla DAW...")
                 : proc.isBusy() ? juce::String ("Elaborazione in corso...") : proc.getMessage();
    if (const auto s = proc.getSession(); s != nullptr && ! proc.isBusy())
        status << "   |   " << (int) s->points.size() << " snap point, " << juce::String (s->settings.bpm, 1) << " BPM";
    g.drawText (status, 18, getHeight() - 24, getWidth() - 36, 20, juce::Justification::left);

    g.setColour (panel);
    const int y = getHeight() - 208, w = getWidth() - 36;
    g.fillRoundedRectangle (18.0f, (float) y, w * 0.27f, 176.0f, 10.0f);
    g.fillRoundedRectangle (18.0f + w * 0.28f, (float) y, w * 0.42f, 176.0f, 10.0f);
    g.fillRoundedRectangle (18.0f + w * 0.71f, (float) y, w * 0.29f, 176.0f, 10.0f);
}

void QuantaudioEditor::resized()
{
    auto area = getLocalBounds().reduced (18, 12);
    auto top = area.removeFromTop (36);
    save.setBounds (top.removeFromRight (120));
    top.removeFromRight (8);
    if (pluginMode) { apply.setBounds (top.removeFromRight (90)); top.removeFromRight (8); }
    drag.setBounds (top.removeFromRight (180));
    top.removeFromRight (24);
    top.removeFromLeft (180);
    play.setBounds (top.removeFromLeft (100)); top.removeFromLeft (8);
    analyze.setBounds (top.removeFromLeft (100)); top.removeFromLeft (8);
    quantize.setBounds (top.removeFromLeft (100));
    if (! pluginMode) { load.setBounds (top.removeFromLeft (110)); top.removeFromLeft (8); }

    const int y = getHeight() - 208, w = getWidth() - 36;
    timeline.setBounds (18, 60, w, y - 72);

    juce::Rectangle<int> tempo (18, y, (int) (w * 0.27f), 176), quant (18 + (int) (w * 0.28f), y, (int) (w * 0.42f), 176),
                         join (18 + (int) (w * 0.71f), y, (int) (w * 0.29f), 176);
    tempo.reduce (12, 8);
    labels[0].setBounds (tempo.removeFromTop (18));
    bpm.setBounds (tempo.removeFromTop (84));
    sync.setBounds (tempo.removeFromTop (24));
    detect.setBounds (tempo.removeFromBottom (30));

    quant.reduce (12, 8);
    auto row = quant.removeFromBottom (30);
    labels[5].setBounds (row.removeFromLeft (60));
    grid.setBounds (row.removeFromLeft (140));
    row.removeFromLeft (16);
    listen.setBounds (row);
    juce::Slider* knobs[] = { &strength, &sensitivity, &shift };
    const int kw = quant.getWidth() / 3;
    for (int i = 0; i < 3; ++i) {
        auto col = quant.withX (quant.getX() + i * kw).withWidth (kw);
        labels[i + 1].setBounds (col.removeFromTop (18));
        knobs[i]->setBounds (col.reduced (0, 4));
    }

    join.reduce (12, 8);
    labels[6].setBounds (join.removeFromTop (18));
    mode.setBounds (join.removeFromTop (28));
    join.removeFromTop (6);
    fill.setBounds (join.removeFromTop (24));
    labels[4].setBounds (join.removeFromTop (18));
    xfade.setBounds (join);
}
