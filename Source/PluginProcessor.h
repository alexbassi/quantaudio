#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <utility>
#include "dsp/Engine.h"

enum class QaStage { acquired, analyzed, quantized };

class DebugLogger
{
public:
    static DebugLogger& getInstance()
    {
        static DebugLogger instance;
        return instance;
    }

    void setEnabled (bool enabled)
    {
        if (enabled && ! logger)
        {
            auto logFile = juce::File::getSpecialLocation (juce::File::currentExecutableFile)
                           .getParentDirectory()
                           .getChildFile ("quantaudio_debug.log");
            logger = std::make_unique<juce::FileLogger> (logFile, "Quantaudio Debug Log");
            juce::Logger::setCurrentLogger (logger.get());
            log ("=== Quantaudio Debug Mode Enabled ===");
            log ("Log file: " + logFile.getFullPathName());
        }
        else if (! enabled && logger)
        {
            log ("=== Quantaudio Debug Mode Disabled ===");
            juce::Logger::setCurrentLogger (nullptr);
            logger.reset();
        }
    }

    bool isEnabled() const { return logger != nullptr; }

    void log (const juce::String& message)
    {
        if (logger)
            logger->logMessage (message);
    }

private:
    DebugLogger() = default;
    std::unique_ptr<juce::FileLogger> logger;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DebugLogger)
};

// Risultato immutabile di un'elaborazione: viene sostituito per intero, mai modificato.
struct Session {
    juce::String sourcePath;  // percorso del file originale (per AI analysis)
    qa::Audio source, output;
    qa::Onsets onsets;
    std::vector<qa::SnapPoint> points;
    std::vector<qa::Segment> segments;
    qa::Tempo tempo;
    qa::Settings settings;
    QaStage stage = QaStage::acquired;
    std::vector<std::pair<long, long>> segDelta;   // onsetSrc -> scostamento manuale in campioni
    bool hasHostPosition = false;
    juce::int64 hostStart = 0;
    double hostPpq = 0.0;
};

class QuantaudioProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    static bool parseCommandLineArgs()
    {
        juce::StringArray args = juce::JUCEApplicationBase::getCommandLineParameterArray();
        bool debugMode = false;
        for (const auto& arg : args)
        {
            if (arg == "--debug" || arg == "-d")
            {
                debugMode = true;
                break;
            }
        }
        if (debugMode)
            DebugLogger::getInstance().setEnabled (true);
        return debugMode;
    }

    static bool isDebugMode() { return DebugLogger::getInstance().isEnabled(); }

    static void logDebug (const juce::String& message)
    {
        DebugLogger::getInstance().log (message);
    }

    QuantaudioProcessor();
    ~QuantaudioProcessor() override;

    void prepareToPlay (double sampleRate, int) override
    {
        hostRate = sampleRate;
        previewPos = -1.0;
        recording = false; recordDone = false;
        recordBlocked = false; recordConsumePending = false;
        recorded = 0; wasPlaying = false; silentSamples = 0;
        recordBuffer.setSize (0, 0);
    }
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                  { return true; }
    const juce::String getName() const override      { return "Quantaudio"; }
    bool acceptsMidi() const override                { return false; }
    bool producesMidi() const override               { return false; }
    double getTailLengthSeconds() const override     { return 0.0; }
    int getNumPrograms() override                    { return 1; }
    int getCurrentProgram() override                 { return 0; }
    void setCurrentProgram (int) override            {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Chiamate dall'interfaccia (message thread).
    void analyze();
    void analyzeWithAI();
    void quantize();
    void loadFile (const juce::File&);
    bool exportWav (const juce::File&);
    void togglePreview();
    void detectBpm();
    void toggleSnapPoint (long sample, long tolerance);
    void moveSnapPoint (long sample, long tolerance, long newSample);
    void moveSegment (long onsetSrc, long delta);
    bool isApplyEnabled() const { return applyMode.load(); }
    void setApplyEnabled (bool v) { applyMode = v; }
    QaStage getStage() const   { const juce::SpinLock::ScopedLockType l (lock); return session != nullptr ? session->stage : QaStage::acquired; }

    std::shared_ptr<const Session> getSession() const { const juce::SpinLock::ScopedLockType l (lock); return session; }
    bool isRecording() const           { return recording.load(); }
    long getRecordingLength() const    { return recorded.load(); }
    double getRecordingSampleRate() const { return hostRate; }
    const float* getRecordingChannel (int c) const
    {
        return c < recordBuffer.getNumChannels() ? recordBuffer.getReadPointer (c) : nullptr;
    }
    bool isPreviewing() const         { return previewPos.load() >= 0; }
    double getPreviewPosition() const { return previewPos.load(); }
    bool isBusy() const               { return jobs.load() > 0; }
    double getEffectiveBpm() const;
    juce::String getMessage() const   { return message; }

    juce::AudioProcessorValueTreeState params;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    qa::Settings readSettings (const Session&) const;
    void submit (std::shared_ptr<Session>, bool analyse, bool repick, bool render);
    void publish (std::shared_ptr<const Session>);
    void finishCapture();

    mutable juce::SpinLock lock;
    std::shared_ptr<const Session> session;

    std::atomic<bool> recording { false }, recordDone { false };
    std::atomic<bool> recordBlocked { false }, recordConsumePending { false };
    std::atomic<bool> captureArmed { false }, applyMode { false };
    std::atomic<double> previewPos { -1.0 }, hostBpm { 0.0 };
    std::atomic<int> jobs { 0 }, generation { 0 }, recorded { 0 };
    double hostRate = 44100.0;

    juce::AudioBuffer<float> recordBuffer;
    int recordChannels = 2;
    bool recordHasPosition = false, wasPlaying = false;
    juce::int64 recordStart = 0, silentSamples = 0;
    double recordPpq = 0.0;

    juce::String lastSignature, message;
    juce::ThreadPool pool { 1 };      // ultimo membro: distrutto per primo

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (QuantaudioProcessor)
};
