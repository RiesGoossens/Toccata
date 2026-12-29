#include "playback/player.h"

#include "miniaudio/miniaudio.h"

namespace toccata {

struct Player::Device {
    ma_context context{};
    ma_device device{};
    bool hasContext = false;
    bool hasDevice = false;

    ~Device()
    {
        if (hasDevice)
            ma_device_uninit(&device);
        if (hasContext)
            ma_context_uninit(&context);
    }
};

Player::Player(SoundSource sounds, bool silent) : m_synth(std::move(sounds)), m_silent(silent) {}

Player::~Player() = default;

std::string Player::play(const Score& score, Moment from)
{
    stop();
    Sequence sequence = makeSequence(score, from);
    if (sequence.notes.empty())
        return "There is nothing to play from here.";

    if (!m_device) {
        auto device = std::make_unique<Device>();
        const ma_backend silentBackend = ma_backend_null;
        device->hasContext = ma_context_init(m_silent ? &silentBackend : nullptr, m_silent ? 1 : 0, nullptr,
                                             &device->context) == MA_SUCCESS;
        ma_device_config config = ma_device_config_init(ma_device_type_playback);
        config.playback.format = ma_format_f32;
        config.playback.channels = 2;
        config.sampleRate = Synth::sampleRate;
        config.pUserData = this;
        config.dataCallback = [](ma_device* d, void* output, const void*, ma_uint32 frames) {
            auto* self = static_cast<Player*>(d->pUserData);
            self->m_synth.render(static_cast<float*>(output), int(frames));
            self->m_seconds = self->m_synth.position();
            if (self->m_synth.finished())
                self->m_finished = true;
        };
        if (device->hasContext)
            device->hasDevice = ma_device_init(&device->context, &config, &device->device) == MA_SUCCESS;
        if (!device->hasDevice)
            return "No sound output was found.";
        m_device = std::move(device);
    }

    // The device is stopped, so the audio thread is not using the synth.
    const double start = sequence.timeAt(from);
    m_sequence = sequence;
    try {
        m_synth.start(std::move(sequence), start);
    } catch (const std::exception& e) {
        return e.what();
    }
    m_seconds = start;
    m_finished = false;
    if (ma_device_start(&m_device->device) != MA_SUCCESS) {
        m_finished = true;
        m_device.reset(); // it may have been unplugged; look for one again next time
        return "The sound output could not be started.";
    }
    return {};
}

void Player::stop()
{
    if (m_device)
        ma_device_stop(&m_device->device);
    m_finished = true;
}

bool Player::isPlaying() const
{
    return !m_finished;
}

Moment Player::position() const
{
    return m_sequence.momentAt(m_seconds);
}

} // namespace toccata
