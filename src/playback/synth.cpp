#include "playback/synth.h"

#include "tsf/tsf.h"

#include <algorithm>
#include <stdexcept>

namespace toccata {
namespace {
constexpr double fadeOut = 1.0;
constexpr float velocity = 0.75f;
// Repeated notes need a small gap, or they sound like one.
constexpr double gap = 0.02;
}

Synth::Synth(std::span<const char> soundFont)
    : m_tsf(tsf_load_memory(soundFont.data(), int(soundFont.size())), tsf_close)
{
    if (!m_tsf)
        throw std::runtime_error("The SoundFont could not be read.");
    tsf_set_output(m_tsf.get(), TSF_STEREO_INTERLEAVED, sampleRate, -6);
    // Allocated now, because the audio thread must not allocate memory.
    tsf_set_max_voices(m_tsf.get(), 256);
}

Synth::~Synth() = default;

void Synth::start(Sequence sequence, double fromSeconds)
{
    tsf_reset(m_tsf.get());
    m_changes.clear();
    for (int staff = 0; staff < int(sequence.programs.size()); ++staff)
        tsf_channel_set_presetnumber(m_tsf.get(), staff, sequence.programs[staff], 0);
    for (const PlayedNote& note : sequence.notes) {
        m_changes.push_back({note.start, true, note.staff, note.key});
        m_changes.push_back({std::max(note.start, note.end - gap), false, note.staff, note.key});
    }
    std::ranges::stable_sort(m_changes, [](const Change& a, const Change& b) {
        return a.time != b.time ? a.time < b.time : a.on < b.on;
    });
    m_next = 0;
    m_position = fromSeconds;
    m_end = sequence.length + fadeOut;
}

void Synth::render(float* samples, int frames)
{
    while (frames > 0) {
        int block = frames;
        if (m_next < m_changes.size()) {
            const Change& change = m_changes[m_next];
            const int wait = int((change.time - m_position) * sampleRate);
            if (wait <= 0) {
                if (change.on)
                    tsf_channel_note_on(m_tsf.get(), change.staff, change.key, velocity);
                else
                    tsf_channel_note_off(m_tsf.get(), change.staff, change.key);
                ++m_next;
                continue;
            }
            block = std::min(block, wait);
        }
        tsf_render_float(m_tsf.get(), samples, block, 0);
        samples += 2 * block;
        frames -= block;
        m_position += double(block) / sampleRate;
    }
}

bool Synth::finished() const
{
    return m_position >= m_end;
}

} // namespace toccata
