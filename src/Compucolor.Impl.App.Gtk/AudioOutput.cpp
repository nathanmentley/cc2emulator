#include "AudioOutput.h"

#include <algorithm>
#include <cstring>

using Compucolor::Impl::App::Gtk::AudioOutput;

namespace
{
    void EnsureGStreamerInitialized()
    {
        static const bool initialized = [] {
            GError* error = nullptr;

            if (!gst_init_check(nullptr, nullptr, &error))
            {
                // Audio is optional. Keep the emulator usable when no sound
                // backend or device is available.
                if (error != nullptr)
                {
                    g_error_free(error);
                }

                return false;
            }

            return true;
        }();

        (void)initialized;
    }

    bool GStreamerAvailable()
    {
        static const bool available = [] {
            EnsureGStreamerInitialized();
            return gst_is_initialized();
        }();

        return available;
    }
}

AudioOutput::AudioOutput(const unsigned int sampleRate):
    _synth(sampleRate),
    _floats(ChunkSamples),
    _samples(ChunkSamples),
    _sampleRate(sampleRate)
{
}

AudioOutput::~AudioOutput()
{
    DestroyPipeline();
}

void AudioOutput::SetLevel(const bool high, const uint64_t emulatedNanoseconds)
{
    if (_enabled.load(std::memory_order_relaxed))
    {
        _synth.PushEdge(emulatedNanoseconds, high);
    }
}

void AudioOutput::Advance(const uint64_t emulatedNanoseconds)
{
    if (_enabled.load(std::memory_order_relaxed))
    {
        _synth.Advance(emulatedNanoseconds);
    }
}

void AudioOutput::SetEnabled(const bool enabled)
{
    if (_enabled.exchange(enabled) == enabled)
    {
        return;
    }

    if (!enabled)
    {
        if (_pipeline != nullptr)
        {
            gst_element_set_state(_pipeline, GST_STATE_NULL);
        }

        return;
    }

    if (!EnsurePipeline())
    {
        _enabled.store(false, std::memory_order_relaxed);
        return;
    }

    gst_element_set_state(_pipeline, GST_STATE_PLAYING);
}

bool AudioOutput::IsEnabled() const
{
    return _enabled.load(std::memory_order_relaxed);
}

void AudioOutput::SetVolume(const float volume)
{
    _synth.SetVolume(volume);
}

bool AudioOutput::EnsurePipeline()
{
    if (_pipeline != nullptr)
    {
        return true;
    }

    if (!GStreamerAvailable())
    {
        return false;
    }

    _pipeline = gst_pipeline_new("cc2-audio");
    _appsrc = gst_element_factory_make("appsrc", "source");
    GstElement* convert = gst_element_factory_make("audioconvert", nullptr);
    GstElement* resample = gst_element_factory_make("audioresample", nullptr);
    GstElement* sink = gst_element_factory_make("autoaudiosink", nullptr);

    if (sink == nullptr)
    {
        sink = gst_element_factory_make("fakesink", nullptr);
    }

    if (_pipeline == nullptr || _appsrc == nullptr ||
        convert == nullptr || resample == nullptr || sink == nullptr)
    {
        DestroyPipeline();
        return false;
    }

    gst_bin_add_many(
        GST_BIN(_pipeline),
        _appsrc,
        convert,
        resample,
        sink,
        nullptr
    );

    if (!gst_element_link_many(_appsrc, convert, resample, sink, nullptr))
    {
        DestroyPipeline();
        return false;
    }

    GstCaps* caps = gst_caps_new_simple(
        "audio/x-raw",
        "format", G_TYPE_STRING, "S16LE",
        "layout", G_TYPE_STRING, "interleaved",
        "channels", G_TYPE_INT, 1,
        "rate", G_TYPE_INT, static_cast<int>(_sampleRate),
        nullptr
    );
    gst_app_src_set_caps(GST_APP_SRC(_appsrc), caps);
    gst_caps_unref(caps);

    g_object_set(
        G_OBJECT(_appsrc),
        "format", GST_FORMAT_TIME,
        "is-live", TRUE,
        "block", FALSE,
        "do-timestamp", TRUE,
        "stream-type", GST_APP_STREAM_TYPE_STREAM,
        "max-bytes", static_cast<guint64>(_sampleRate * 2 * 2),
        nullptr
    );

    g_signal_connect(_appsrc, "need-data", G_CALLBACK(OnNeedData), this);

    return true;
}

void AudioOutput::DestroyPipeline()
{
    if (_pipeline == nullptr)
    {
        return;
    }

    gst_element_set_state(_pipeline, GST_STATE_NULL);
    gst_object_unref(_pipeline);
    _pipeline = nullptr;
    _appsrc = nullptr;
}

void AudioOutput::OnNeedData(
    [[maybe_unused]] GstAppSrc* source,
    [[maybe_unused]] guint length,
    gpointer userData
)
{
    auto* self = static_cast<AudioOutput*>(userData);

    if (self == nullptr)
    {
        return;
    }

    self->_synth.Render(self->_floats.data(), self->_floats.size());

    for (std::size_t index = 0; index < self->_floats.size(); index++)
    {
        self->_samples[index] = static_cast<std::int16_t>(
            std::clamp(self->_floats[index], -1.0f, 1.0f) * 32767.0f
        );
    }

    const auto byteCount = static_cast<gsize>(
        self->_samples.size() * sizeof(std::int16_t)
    );
    GstBuffer* buffer = gst_buffer_new_allocate(nullptr, byteCount, nullptr);

    if (buffer == nullptr)
    {
        return;
    }

    GstMapInfo map{};

    if (!gst_buffer_map(buffer, &map, GST_MAP_WRITE))
    {
        gst_buffer_unref(buffer);
        return;
    }

    std::memcpy(map.data, self->_samples.data(), byteCount);
    gst_buffer_unmap(buffer, &map);

    gst_app_src_push_buffer(GST_APP_SRC(self->_appsrc), buffer);
}
