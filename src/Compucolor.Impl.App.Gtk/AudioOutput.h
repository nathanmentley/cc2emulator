#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

#include <gst/app/gstappsrc.h>
#include <gst/gst.h>

#include <Compucolor/Common/IAudioOutput.h>

#include <Compucolor/App/SoundSynth.h>

namespace Compucolor::Impl::App::Gtk
{
    // Plays the SoundWare signal through GStreamer; stays silent and idle until
    // enabled. The emulator thread pushes edges into SoundSynth and GStreamer's
    // appsrc need-data callback renders the next block.
    class AudioOutput: public Compucolor::Common::IAudioOutput {
        public:
            explicit AudioOutput(unsigned int sampleRate = 44100);
            ~AudioOutput() override;

            AudioOutput(const AudioOutput&) = delete;
            AudioOutput& operator=(const AudioOutput&) = delete;

            void SetLevel(bool high, uint64_t emulatedNanoseconds) override;
            void Advance(uint64_t emulatedNanoseconds) override;

            void SetEnabled(bool enabled);
            [[nodiscard]] bool IsEnabled() const;

            // 0.0 to 1.0
            void SetVolume(float volume);

        private:
            static constexpr std::size_t ChunkSamples = 1024;

            SoundSynth _synth;
            std::atomic<bool> _enabled{false};
            std::vector<float> _floats;
            std::vector<std::int16_t> _samples;
            unsigned int _sampleRate;
            GstElement* _pipeline = nullptr;
            GstElement* _appsrc = nullptr;

            bool EnsurePipeline();
            void DestroyPipeline();

            static void OnNeedData(
                GstAppSrc* source,
                guint length,
                gpointer userData
            );
    };
}
