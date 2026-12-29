#include "playback/synth.h"

#include "tsf/tsf.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace toccata {
namespace {
constexpr double fadeOut = 1.0;
// Repeated notes need a small gap, or they sound like one.
constexpr double gap = 0.02;

// Leaves normal levels alone and bends loud peaks, so that many instruments together do not crackle.
float limited(float sample)
{
    constexpr float knee = 0.7f;
    const float size = std::abs(sample);
    if (size <= knee)
        return sample;
    return std::copysign(knee + (1 - knee) * std::tanh((size - knee) / (1 - knee)), sample);
}
}

Synth::Synth(SoundSource source) : m_source(std::move(source)) {}

Synth::~Synth() = default;

void Synth::start(Sequence sequence, double fromSeconds)
{
    m_changes.clear();
    std::erase_if(m_sounds, [&](const auto& sound) {
        return std::ranges::find(sequence.programs, sound.first) == sequence.programs.end();
    });
    for (int staff = 0; staff < int(sequence.programs.size()); ++staff) {
        const int program = sequence.programs[staff];
        auto found = m_sounds.find(program);
        if (found == m_sounds.end()) {
            const std::string data = m_source(program);
            Sound sound(tsf_load_memory(data.data(), int(data.size())), tsf_close);
            if (!sound)
                throw std::runtime_error("The sound of an instrument could not be read.");
            tsf_set_output(sound.get(), TSF_STEREO_INTERLEAVED, sampleRate, -6);
            // Allocated now, because the audio thread must not allocate memory.
            tsf_set_max_voices(sound.get(), 128);
            found = m_sounds.emplace(program, std::move(sound)).first;
        }
    }
    for (auto& [program, sound] : m_sounds)
        tsf_reset(sound.get());
    // Each voice has its own channel, so that one can hold a note which another repeats.
    const auto channel = [](int staff, int voice) { return staff * maxVoices + voice; };
    for (int staff = 0; staff < int(sequence.programs.size()); ++staff) {
        for (int voice = 0; voice < maxVoices; ++voice)
            tsf_channel_set_presetnumber(m_sounds.at(sequence.programs[staff]).get(), channel(staff, voice), sequence.programs[staff], 0);
    }
    for (const PlayedNote& note : sequence.notes) {
        tsf* sound = m_sounds.at(sequence.programs[note.staff]).get();
        m_changes.push_back({note.start, true, sound, channel(note.staff, note.voice), note.key, note.loudness});
        m_changes.push_back({std::max(note.start, note.slurred ? note.end : note.end - gap), false, sound, channel(note.staff, note.voice), note.key, 0});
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
                    tsf_channel_note_on(change.sound, change.channel, change.key, change.loudness);
                else
                    tsf_channel_note_off(change.sound, change.channel, change.key);
                ++m_next;
                continue;
            }
            block = std::min(block, wait);
        }
        std::fill_n(samples, 2 * block, 0.0f);
        for (auto& [program, sound] : m_sounds)
            tsf_render_float(sound.get(), samples, block, 1);
        for (int i = 0; i < 2 * block; ++i)
            samples[i] = limited(samples[i]);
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
