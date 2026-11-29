#pragma once

// Writes small PCM WAV files for tests that need audio of a known loudness (no fixture to keep in
// the repository).

#include <QByteArray>
#include <QFile>
#include <QString>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>

namespace pulse::test {

/// A 16-bit stereo WAV of @p seconds at @p rate, whose sample at time t (seconds) is `amplitude(t)`
/// times a sine of 220 Hz (on both channels). Returns whether the file could be written.
inline bool writeWav(const QString& path, double seconds,
                     const std::function<double(double)>& amplitude, int rate = 44100) {
    const auto frames = static_cast<std::int64_t>(seconds * rate);
    QByteArray pcm;
    pcm.resize(static_cast<qsizetype>(frames * 4));
    auto* out = reinterpret_cast<std::int16_t*>(pcm.data());
    for (std::int64_t i = 0; i < frames; ++i) {
        const double t = static_cast<double>(i) / rate;
        const double v = std::clamp(amplitude(t), 0.0, 1.0) * std::sin(2.0 * M_PI * 220.0 * t);
        const auto s = static_cast<std::int16_t>(std::lround(v * 32767.0));
        out[2 * i] = s;
        out[2 * i + 1] = s;
    }
    const auto put32 = [](QByteArray& b, std::uint32_t v) {
        for (int k = 0; k < 4; ++k) {
            b.append(static_cast<char>((v >> (8 * k)) & 0xFF));
        }
    };
    const auto put16 = [](QByteArray& b, std::uint16_t v) {
        b.append(static_cast<char>(v & 0xFF));
        b.append(static_cast<char>((v >> 8) & 0xFF));
    };
    QByteArray wav;
    wav.append("RIFF");
    put32(wav, static_cast<std::uint32_t>(36 + pcm.size()));
    wav.append("WAVEfmt ");
    put32(wav, 16);
    put16(wav, 1);                                    // PCM
    put16(wav, 2);                                    // channels
    put32(wav, static_cast<std::uint32_t>(rate));     // rate
    put32(wav, static_cast<std::uint32_t>(rate) * 4); // bytes per second
    put16(wav, 4);                                    // block align
    put16(wav, 16);                                   // bits
    wav.append("data");
    put32(wav, static_cast<std::uint32_t>(pcm.size()));
    wav.append(pcm);
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(wav) == wav.size();
}

} // namespace pulse::test
