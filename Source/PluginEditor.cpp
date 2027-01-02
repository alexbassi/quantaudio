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

TimelineView::TimelineView (QuantaudioProcessor& p) : proc (p)
{
    scrollTop.addListener (this);
    scrollBottom.addListener (this);
    for (auto* b : { &zinTop, &zinBot }) b->onClick = [this] { zoomAt (0.8); };
    for (auto* b : { &zoutTop, &zoutBot }) b->onClick = [this] { zoomAt (1.25); };
    for (auto* c : { (juce::Component*) &scrollTop, (juce::Component*) &scrollBottom,
                     (juce::Component*) &zinTop, (juce::Component*) &zoutTop,
                     (juce::Component*) &zinBot, (juce::Component*) &zoutBot })
        addAndMakeVisible (c);
}

void TimelineView::clampView()
{
    viewSize = juce::jlimit (0.005, 1.0, viewSize);
    viewStart = juce::jlimit (0.0, 1.0 - viewSize, viewStart);
}

void TimelineView::zoomAt (double factor)
{
    const double at = viewStart + 0.5 * viewSize;
    viewSize *= factor;
    viewStart = at - 0.5 * viewSize;
    clampView();
    repaint();
}

void TimelineView::scrollBarMoved (juce::ScrollBar* sb, double)
{
    if (total <= 0 || sb == nullptr) return;
    const auto r = sb->getCurrentRange();
    viewSize = juce::jlimit (0.005, 1.0, r.getLength() / total);
    viewStart = juce::jlimit (0.0, 1.0 - viewSize, r.getStart() / total);
    clampView();
    repaint();
}

void TimelineView::updateScrollBars()
{
    for (auto* sb : { &scrollTop, &scrollBottom }) {
        sb->setRangeLimits (0.0, juce::jmax (1.0, total));
        sb->setCurrentRange (viewStart * total, viewSize * total, juce::dontSendNotification);
    }
}

void TimelineView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const double at = viewStart + (e.position.x - laneX()) / laneW() * viewSize;
    viewSize *= w.deltaY > 0 ? 0.8 : 1.25;
    viewStart = at - (e.position.x - laneX()) / laneW() * viewSize;
    clampView();
    repaint();
}

void TimelineView::resized()
{
    auto r = getLocalBounds().reduced (8);
    const int scrollH = 16, labelH = 18, gap = 12;
    const int laneH = juce::jmax (60, (r.getHeight() - 2 * (scrollH + labelH) - gap) / 2);
    topLane = r.removeFromTop (laneH);
    r.removeFromTop (labelH);
    scrollTop.setBounds (r.removeFromTop (scrollH));
    r.removeFromTop (gap);
    bottomLane = r.removeFromTop (laneH);
    r.removeFromTop (labelH);
    scrollBottom.setBounds (r.removeFromTop (scrollH));

    auto placeZoom = [] (const juce::Rectangle<int>& lane, juce::Component& plus, juce::Component& minus) {
        auto z = lane.withY (lane.getY() + 2).withHeight (20).withWidth (54);
        z.setX (lane.getRight() - 54);
        plus.setBounds (z.removeFromLeft (27));
        minus.setBounds (z);
    };
    placeZoom (topLane, zinTop, zoutTop);
    placeZoom (bottomLane, zinBot, zoutBot);
}

int TimelineView::handleAt (const juce::MouseEvent& e)
{
    const auto s = proc.getSession();
    if (s == nullptr) return 0;
    total = (double) juce::jmax (1L, s->output.ch.empty() ? s->source.length() : s->output.length());
    if (topLane.toFloat().contains (e.position) && s->stage >= QaStage::analyzed)
        for (size_t i = 0; i < s->points.size(); ++i)
            if (std::abs (sampleToX (s->points[i].sample) - e.position.x) < 7.0) return (int) i + 1;
    if (bottomLane.toFloat().contains (e.position) && s->stage == QaStage::quantized)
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
        dragSegDelta = (long) std::llround ((e.position.x - dragX) / laneW() * viewSize * total);
        repaint();
        return;
    }
    viewStart = dragStart - e.getDistanceFromDragStartX() / laneW() * viewSize;
    clampView();
    repaint();
}

void TimelineView::mouseUp (const juce::MouseEvent&)
{
    if (drag == Drag::point && proc.getSession() != nullptr) {
        const long tol = (long) (6.0 / laneW() * viewSize * total);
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
    if (topLane.toFloat().contains (e.position))   // solo sulla corsia originale
        proc.toggleSnapPoint ((long) xToSample (e.position.x), (long) (6.0 / laneW() * viewSize * total));
}

void TimelineView::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    for (const auto* lane : { &topLane, &bottomLane }) {
        g.setColour (panel);
        g.fillRoundedRectangle (lane->toFloat(), 6.0f);
        g.setColour (line.brighter (0.35f));
        g.drawRoundedRectangle (lane->toFloat().reduced (0.5f), 6.0f, 1.0f);
    }

    const int topY = topLane.getY(), laneH = topLane.getHeight();
    const int bottomY = bottomLane.getY(), laneHB = bottomLane.getHeight();
    const int x0 = (int) std::floor (laneX()), x1 = (int) std::ceil (laneX() + laneW());

    auto wave = [&] (const float* d, long len, int y, int h, juce::Colour colour) {
        g.setColour (colour);
        const float mid = y + h * 0.5f;
        for (int x = x0; x < x1; ++x) {
            const long from = juce::jmax (0L, (long) xToSample (x)), to = juce::jmin (len, (long) xToSample (x + 1) + 1);
            float peak = 0;
            const long stride = juce::jmax (1L, (to - from) / 200);
            for (long i = from; i < to; i += stride) peak = juce::jmax (peak, std::abs (d[i]));
            const float half = juce::jmin (1.0f, peak) * h * 0.48f;
            g.fillRect ((float) x, mid - half, 1.0f, juce::jmax (1.0f, 2.0f * half));
        }
    };

    // In plugin la anteprima mostra sempre l'audio in ingresso dalla DAW
    // mentre viene registrato; poi subentra la sessione elaborata.
    const long recLen = proc.getRecordingLength();
    if (const float* rec = proc.getRecordingChannel (0); rec != nullptr && recLen > 32) {
        total = (double) recLen;
        for (auto* sb : { &scrollTop, &scrollBottom }) sb->setEnabled (true);
        for (auto* b : { &zinTop, &zoutTop, &zinBot, &zoutBot }) b->setEnabled (true);
        wave (rec, recLen, topY, laneH, original);
        wave (rec, recLen, bottomY, laneHB, original.withAlpha (0.35f));
        g.setColour (dim);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText ("Audio in ingresso dalla DAW", topLane.getX(), topLane.getBottom() + 1, 240, 16, juce::Justification::left);
        g.drawText ("Audio in ingresso dalla DAW", bottomLane.getX(), bottomLane.getBottom() + 1, 240, 16, juce::Justification::left);
        updateScrollBars();
        return;
    }

    const auto s = proc.getSession();
    if (s == nullptr) {
        for (auto* sb : { &scrollTop, &scrollBottom }) sb->setEnabled (false);
        for (auto* b : { &zinTop, &zoutTop, &zinBot, &zoutBot }) b->setEnabled (false);
        g.setColour (text);
        g.setFont (juce::FontOptions (20.0f));
        g.drawText (proc.isBusy() ? juce::String ("Analisi in corso...")
                    : proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone
                        ? juce::String::fromUTF8 ("Trascina qui un file audio")
                        : juce::String ("In attesa di audio: avvia la riproduzione nella DAW"),
                    getLocalBounds(), juce::Justification::centred);
        return;
    }
    for (auto* sb : { &scrollTop, &scrollBottom }) sb->setEnabled (true);
    for (auto* b : { &zinTop, &zoutTop, &zinBot, &zoutBot }) b->setEnabled (true);
    total = (double) juce::jmax (1L, s->output.ch.empty() ? s->source.length() : s->output.length());

    // Griglia sulla corsia quantizzata
    const auto& q = s->settings;
    const double step = s->output.sampleRate * 60.0 / q.bpm / q.stepsPerBeat;
    if (step / (total * viewSize) * laneW() > 4.0) {
        for (auto k = (long long) std::floor ((xToSample (laneX()) - q.gridOffset) / step);; ++k) {
            const float x = (float) sampleToX (q.gridOffset + (double) k * step);
            if (x > (float) (laneX() + laneW())) break;
            const bool beat = ((k % q.stepsPerBeat) + q.stepsPerBeat) % q.stepsPerBeat == 0;
            g.setColour (line.withAlpha (beat ? 1.0f : 0.45f));
            g.fillRect (x, (float) bottomY, 1.0f, (float) laneHB);
        }
    }

    if (! s->source.ch.empty()) wave (s->source.ch[0].data(), s->source.length(), topY, laneH, original);
    if (! s->output.ch.empty()) wave (s->output.ch[0].data(), s->output.length(), bottomY, laneHB, snapped.withAlpha (0.85f));

    // Marcatori degli snap point sulla corsia originale (giallo, intensita' = opacita')
    for (const auto& p : s->points) {
        const float x = (float) sampleToX (p.sample);
        if (x < -6.0f || x > (float) (laneX() + laneW()) + 6.0f) continue;
        g.setColour (early.withAlpha (0.55f + 0.45f * p.strength));
        juce::Path tri;
        tri.addTriangle (x - 5.0f, (float) topY + 2.0f, x + 5.0f, (float) topY + 2.0f, x, (float) topY + 13.0f);
        g.fillPath (tri);
    }

    for (const auto& seg : s->segments) {
        if (seg.onsetSrc < 0) continue;
        const float a = (float) sampleToX ((double) seg.onsetSrc), b = (float) sampleToX ((double) seg.onsetDst);
        const double ms = (double) (seg.onsetSrc - seg.onsetDst) * 1000.0 / s->source.sampleRate;
        const auto colour = std::abs (ms) < 3.0 ? snapped : (ms < 0 ? early : late);
        g.setColour (colour);
        g.fillRect (a, (float) topY, 1.5f, (float) laneH);
        g.drawLine (a, (float) (topY + laneH), b, (float) bottomY, 1.5f);
        g.fillRect (b, (float) bottomY, 1.5f, (float) laneHB);
    }

    // Fantasma durante il trascinamento
    if (drag == Drag::point && dragIndex >= 0 && dragIndex < (int) s->points.size()) {
        const float x = (float) sampleToX (dragGhostSample);
        g.setColour (early);
        juce::Path tri;
        tri.addTriangle (x - 6.0f, (float) topY + 1.0f, x + 6.0f, (float) topY + 1.0f, x, (float) topY + 15.0f);
        g.fillPath (tri);
        g.drawLine (x, (float) topY, x, (float) (topY + laneH), 1.0f);
    } else if (drag == Drag::segment && dragIndex >= 0 && dragIndex < (int) s->segments.size()) {
        const auto& sg = s->segments[(size_t) dragIndex];
        const float a = (float) sampleToX (sg.onsetSrc);
        const float b = (float) sampleToX ((double) sg.onsetDst + (double) dragSegDelta);
        g.setColour (snapped.withAlpha (0.9f));
        g.drawLine (a, (float) (topY + laneH), b, (float) bottomY, 1.5f);
        g.fillRect (b, (float) bottomY, 1.5f, (float) laneHB);
    }

    g.setColour (dim);
    g.setFont (juce::FontOptions (13.0f));
    g.drawText ("Originale", topLane.getX(), topLane.getBottom() + 1, 120, 16, juce::Justification::left);
    g.drawText ("Quantizzata", bottomLane.getX(), bottomLane.getBottom() + 1, 120, 16, juce::Justification::left);

    if (proc.isPreviewing()) {
        g.setColour (text);
        g.fillRect ((float) sampleToX (proc.getPreviewPosition()), (float) topY, 1.0f, (float) (bottomY + laneHB - topY));
    }
    updateScrollBars();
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
                                (juce::Component*) &detect, (juce::Component*) &fill,
                                (juce::Component*) &listen, (juce::Component*) &grid, (juce::Component*) &mode })
        addAndMakeVisible (c);
    if (! pluginMode) {
        addAndMakeVisible (load);
        addAndMakeVisible (analyzeAI);
        load.onClick = [this] { chooseFile (false); };
        analyzeAI.onClick = [this] { proc.analyzeWithAI(); };
    } else {
        addAndMakeVisible (apply);
        addAndMakeVisible (analyzeAI);
        analyzeAI.onClick = [this] { proc.analyzeWithAI(); };
        apply.onClick = [this] { /*proc.setApplyEnabled (apply.getToggleState());*/ };
    }

    analyze.onClick = [this] { proc.analyze(); };
    quantize.onClick = [this] { proc.quantize(); };
    save.onClick = [this] { chooseFile (true); };
    play.onClick = [this] { proc.togglePreview(); };
    detect.onClick = [this] { proc.detectBpm(); };

    for (auto* s : { &bpm, &strength, &sensitivity, &shift, &xfade, &bandWeightSub, &bandWeightLow, &bandWeightMid, &bandWeightHigh }) {
        s->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 20);
        addAndMakeVisible (s);
    }
    grid.addItemList (p.params.getParameter ("grid")->getAllValueStrings(), 1);
    mode.addItemList (p.params.getParameter ("mode")->getAllValueStrings(), 1);

    const std::pair<const char*, juce::Slider*> sl[] = { { "bpm", &bpm }, { "strength", &strength },
        { "sensitivity", &sensitivity }, { "shift", &shift }, { "xfade", &xfade },
        { "bandWeightSub", &bandWeightSub }, { "bandWeightLow", &bandWeightLow },
        { "bandWeightMid", &bandWeightMid }, { "bandWeightHigh", &bandWeightHigh } };
    for (auto& s : sl) sliders.push_back (std::make_unique<APVTS::SliderAttachment> (p.params, s.first, *s.second));
    const std::pair<const char*, juce::Button*> bt[] = { { "fill", &fill }, { "listen", &listen } };
    for (auto& b : bt) buttons.push_back (std::make_unique<APVTS::ButtonAttachment> (p.params, b.first, *b.second));
    combos.push_back (std::make_unique<APVTS::ComboBoxAttachment> (p.params, "grid", grid));
    combos.push_back (std::make_unique<APVTS::ComboBoxAttachment> (p.params, "mode", mode));

    const char* names[] = { "Tempo (BPM)", "Intensit\xc3\xa0 %", "Sensibilit\xc3\xa0 picking %", "Sposta griglia ms", "Crossfade ms",
        "Sub-bass", "Bassi", "Medi", "Alti", "Griglia", "Giunzioni", "Pesi banda" };
    for (int i = 0; i < 12; ++i) {
        labels[i].setText (juce::String::fromUTF8 (names[i]), juce::dontSendNotification);
        labels[i].setJustificationType (i < 5 ? juce::Justification::centred : juce::Justification::left);
        addAndMakeVisible (labels[i]);
    }
    setResizable (true, true);
    const auto screen = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds;
    setSize (juce::jlimit (900, 2560, (int) (screen.getWidth() * 0.8)),
             juce::jlimit (500, 1440, (int) (screen.getHeight() * 0.8)));
    setResizeLimits (900, 500, 2560, 1440);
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
    bpm.setEnabled (true);
    bpm.setAlpha (1.0f);
    labels[0].setText (juce::String ("Tempo (BPM)"), juce::dontSendNotification);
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
    const int gap = 8;  // Margini tra pannelli
    // 4 pannelli orizzontali - offset cumulativi con margini
    g.fillRoundedRectangle (18.0f, (float) y, w * 0.18f, 176.0f, 10.0f);  // Tempo: 0-18%
    g.fillRoundedRectangle (18.0f + w * 0.18f + gap, (float) y, w * 0.34f - gap, 176.0f, 10.0f);  // Quantizzazione: 18-52%
    g.fillRoundedRectangle (18.0f + w * 0.52f + gap, (float) y, w * 0.23f - gap, 176.0f, 10.0f);  // Pesi banda: 52-75%
    g.fillRoundedRectangle (18.0f + w * 0.75f + gap, (float) y, w * 0.25f, 176.0f, 10.0f);  // Giunzioni: 75-100%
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
    listen.setBounds (top.removeFromLeft (140)); top.removeFromLeft (8);
    analyze.setBounds (top.removeFromLeft (90)); top.removeFromLeft (8);
    if (! pluginMode) { analyzeAI.setBounds (top.removeFromLeft (90)); top.removeFromLeft (8); }
    quantize.setBounds (top.removeFromLeft (90));
    if (! pluginMode) { load.setBounds (top.removeFromLeft (110)); top.removeFromLeft (8); }

    const int y = getHeight() - 208, w = getWidth() - 36;
    timeline.setBounds (18, 60, w, y - 72);

    // 4 pannelli orizzontali per i controlli - offset cumulativi sincronizzati con paint()
    const int gap = 8;  // Margine tra pannelli
    juce::Rectangle<int> panel1 (18, y, (int) (w * 0.18f), 176),  // Tempo: 0-18%
                         panel2 (18 + (int) (w * 0.18f) + gap, y, (int) (w * 0.34f) - gap, 176),  // Quantizzazione: 18-52%
                         panel3 (18 + (int) (w * 0.52f) + gap, y, (int) (w * 0.23f) - gap, 176),  // Pesi banda: 52-75%
                         panel4 (18 + (int) (w * 0.75f) + gap, y, (int) (w * 0.25f), 176); // Giunzioni: 75-100%

    // Pannello 1: Tempo
    panel1.reduce (12, 8);
    labels[0].setBounds (panel1.removeFromTop (18));
    bpm.setBounds (panel1.removeFromTop (84));
    panel1.removeFromTop (8);
    detect.setBounds (panel1.removeFromBottom (30));

    // Pannello 2: Quantizzazione
    panel2.reduce (12, 8);
    labels[9].setBounds (panel2.removeFromTop (18));  // Griglia
    // Combo box centrata con larghezza fissa
    int gridWidth = 120;
    juce::Rectangle<int> gridRect = panel2.removeFromTop (28).withWidth (gridWidth).withX (panel2.getX() + (panel2.getWidth() - gridWidth) / 2);
    grid.setBounds (gridRect);
    panel2.removeFromTop (12);
    juce::Slider* quantKnobs[] = { &strength, &sensitivity, &shift };
    const int qkw = panel2.getWidth() / 3;  // 3 slider ora
    for (int i = 0; i < 3; ++i) {
        auto col = panel2.withX (panel2.getX() + i * qkw).withWidth (qkw);
        labels[i + 1].setBounds (col.removeFromTop (18));  // Intensità (1), Sensibilità (2), Sposta griglia (3)
        quantKnobs[i]->setBounds (col.reduced (8, 0));
    }

    // Pannello 3: Pesi banda
    panel3.reduce (12, 8);
    labels[11].setBounds (panel3.removeFromTop (18));  // "Pesi banda"
    panel3.removeFromTop (8);
    juce::Slider* bandKnobs[] = { &bandWeightSub, &bandWeightLow, &bandWeightMid, &bandWeightHigh };
    const int bkw = panel3.getWidth() / 4;
    for (int i = 0; i < 4; ++i) {
        auto col = panel3.withX (panel3.getX() + i * bkw).withWidth (bkw);
        labels[i + 5].setBounds (col.removeFromTop (22));  // Etichetta sopra lo slider
        col.removeFromTop (4);
        bandKnobs[i]->setBounds (col.reduced (4, 0));      // Slider con margine laterale
    }

    // Pannello 4: Giunzioni
    panel4.reduce (12, 8);
    labels[10].setBounds (panel4.removeFromTop (18));  // Giunzioni
    mode.setBounds (panel4.removeFromTop (28));
    panel4.removeFromTop (8);
    fill.setBounds (panel4.removeFromTop (24));
    panel4.removeFromTop (8);
    labels[4].setBounds (panel4.removeFromTop (18));  // Crossfade
    xfade.setBounds (panel4.reduced (4, 0));
}
