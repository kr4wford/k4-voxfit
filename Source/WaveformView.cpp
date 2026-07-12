#include "WaveformView.h"
#include "ParamIDs.h"

namespace
{
    const juce::Colour waveColour   { 0xff4cc2ff };  // k4 cyan
    const juce::Colour markerColour { 0xffff6ad5 };  // downbeat flag
    const juce::Colour cursorColour { 0xffffffff };
}

WaveformView::WaveformView (K4VoxFitProcessor& p) : proc (p)
{
    setTooltip ("Your vocal lives here. Drop an audio file on it, then click any "
                "downbeat to place the pink anchor flag - it doesn't have to be "
                "the first one. Everything before it is kept and padded to whole "
                "bars (see 'Keep lead-in' under Advanced).");
    startTimerHz (30);
}

void WaveformView::refreshFile()
{
    const auto file = proc.getLoadedFile();
    if (file == shownFile)
        return;
    shownFile = file;
    if (file.existsAsFile())
        thumbnail.setSource (new juce::FileInputSource (file));
    else
        thumbnail.clear();
    repaint();
}

void WaveformView::timerCallback()
{
    refreshFile();

    const auto state = proc.getRenderState();
    const bool busy = state == K4VoxFitProcessor::RenderState::loading
                   || state == K4VoxFitProcessor::RenderState::rendering;
    const bool thumbGrowing = proc.hasFile() && ! thumbnail.isFullyLoaded();

    const double cursor   = proc.getPlaybackSeconds();
    const double downbeat = proc.getDownbeatSeconds();
    const float  gridBpm  = proc.apvts.getRawParameterValue (ids::origbpm)->load();
    if (busy || thumbGrowing
        || cursor != lastCursor || downbeat != lastDownbeat || gridBpm != lastGridBpm)
    {
        lastCursor = cursor;
        lastDownbeat = downbeat;
        lastGridBpm = gridBpm;
        repaint();   // busy: keeps the spinner turning and the thumbnail filling in
    }
}

void WaveformView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff16101f), b.getCentreX(), b.getY(),
                                             juce::Colour (0xff0b0a10), b.getCentreX(), b.getBottom(),
                                             false));
    g.fillRoundedRectangle (b, 6.0f);

    const double fileSecs = proc.hasFile() ? proc.getFileSeconds() : 0.0;

    if (fileSecs <= 0.0)
    {
        if (proc.getRenderState() != K4VoxFitProcessor::RenderState::loading)
        {
            g.setColour (juce::Colours::white.withAlpha (dragOver ? 0.9f : 0.35f));
            g.setFont (16.0f);
            g.drawText (dragOver ? "Drop it!" : "Drop a vocal here  (wav / aiff / flac / mp3)",
                        getLocalBounds(), juce::Justification::centred);
        }
        if (dragOver)
        {
            g.setColour (waveColour.withAlpha (0.6f));
            g.drawRoundedRectangle (b.reduced (2.0f), 6.0f, 2.0f);
        }
        paintBusyOverlay (g);
        return;
    }

    auto secondsToX = [&] (double s) { return (float) (s / fileSecs * getWidth()); };

    // Beat grid at the file's original tempo, anchored on the downbeat.
    const double bpm = juce::jmax (20.0f, lastGridBpm);
    const double secPerBeat = 60.0 / bpm;
    const double downbeat = proc.getDownbeatSeconds();
    const double firstBeat = downbeat - secPerBeat * std::ceil (downbeat / secPerBeat);
    int beatIndex = (int) std::llround ((firstBeat - downbeat) / secPerBeat);
    for (double t = firstBeat; t < fileSecs; t += secPerBeat, ++beatIndex)
    {
        if (t < 0.0)
            continue;
        const bool bar = ((beatIndex % 4) + 4) % 4 == 0;
        g.setColour (juce::Colours::white.withAlpha (bar ? 0.16f : 0.06f));
        g.drawVerticalLine ((int) secondsToX (t), 4.0f, (float) getHeight() - 4.0f);
    }

    g.setColour (waveColour.withAlpha (0.85f));
    thumbnail.drawChannels (g, getLocalBounds().reduced (0, 6),
                            0.0, thumbnail.getTotalLength(), 0.95f);

    // Downbeat flag
    {
        const float x = secondsToX (downbeat);
        g.setColour (markerColour);
        g.drawLine (x, 0.0f, x, (float) getHeight(), 2.0f);
        juce::Path flag;
        flag.addTriangle (x, 2.0f, x + 12.0f, 8.0f, x, 14.0f);
        g.fillPath (flag);
        g.setFont (11.0f);
        g.drawText ("1", (int) x + 4, 14, 20, 12, juce::Justification::left);
    }

    // Playback cursor
    if (lastCursor >= 0.0)
    {
        g.setColour (cursorColour.withAlpha (0.8f));
        g.drawVerticalLine ((int) secondsToX (lastCursor), 0.0f, (float) getHeight());
    }

    if (dragOver)
    {
        g.setColour (waveColour.withAlpha (0.6f));
        g.drawRoundedRectangle (b.reduced (2.0f), 6.0f, 2.0f);
    }

    paintBusyOverlay (g);
}

// Veils the half-drawn state while loading / re-fitting.
void WaveformView::paintBusyOverlay (juce::Graphics& g)
{
    const auto state = proc.getRenderState();
    if (state != K4VoxFitProcessor::RenderState::loading
        && state != K4VoxFitProcessor::RenderState::rendering)
        return;

    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff0b0a10).withAlpha (0.72f));
    g.fillRoundedRectangle (b, 6.0f);

    const float angle = (float) (juce::Time::getMillisecondCounter() % 1000)
                        / 1000.0f * juce::MathConstants<float>::twoPi;
    const auto centre = b.getCentre();
    juce::Path arc;
    arc.addCentredArc (centre.x, centre.y - 12.0f, 11.0f, 11.0f, angle,
                       0.0f, juce::MathConstants<float>::pi * 1.5f, true);
    g.setColour (waveColour);
    g.strokePath (arc, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded));
    g.setFont (14.0f);
    g.setColour (juce::Colours::white.withAlpha (0.85f));
    g.drawText (state == K4VoxFitProcessor::RenderState::loading ? "Loading..."
                                                                 : "Fitting...",
                getLocalBounds().translated (0, 14), juce::Justification::centred);
}

void WaveformView::placeDownbeat (const juce::MouseEvent& e)
{
    if (! proc.hasFile() || getWidth() <= 0)
        return;
    const double secs = juce::jlimit (0.0, proc.getFileSeconds(),
                                      e.position.x / (double) getWidth()
                                          * proc.getFileSeconds());
    proc.setDownbeatSeconds (secs);
}

void WaveformView::mouseDown (const juce::MouseEvent& e)  { placeDownbeat (e); }
void WaveformView::mouseDrag (const juce::MouseEvent& e)  { placeDownbeat (e); }

bool WaveformView::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;mp3;ogg;m4a;wma"))
            return true;
    return false;
}

void WaveformView::filesDropped (const juce::StringArray& files, int, int)
{
    dragOver = false;
    repaint();
    if (onFileDropped != nullptr && ! files.isEmpty())
        onFileDropped (juce::File (files[0]));
}

void WaveformView::fileDragEnter (const juce::StringArray&, int, int)
{
    dragOver = true;
    repaint();
}

void WaveformView::fileDragExit (const juce::StringArray&)
{
    dragOver = false;
    repaint();
}
