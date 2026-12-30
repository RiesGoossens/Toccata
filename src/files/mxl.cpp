#include "files/musicxml.h"

#include <map>
#include <pugixml.hpp>
#include <zlib.h>

// A .mxl is a zip archive. META-INF/container.xml names the file with the music.

namespace toccata {
namespace {

constexpr size_t largestFile = 200'000'000;

[[noreturn]] void damaged()
{
    throw FileError("The compressed file is damaged.");
}

struct Entry {
    unsigned method;
    size_t packed;
    size_t size;
    size_t offset;
};

class Zip {
public:
    explicit Zip(std::string_view data) : m_data(data)
    {
        // The list of files is at the end, followed by a comment of at most 64 kB.
        constexpr size_t endSize = 22;
        if (data.size() < endSize)
            damaged();
        size_t end = data.size() - endSize;
        const size_t lowest = end > 0xFFFF ? end - 0xFFFF : 0;
        while (number(end, 4) != 0x06054B50) {
            if (end == lowest)
                damaged();
            --end;
        }
        size_t at = number(end + 16, 4);
        for (size_t left = number(end + 10, 2); left > 0; --left) {
            if (number(at, 4) != 0x02014B50)
                damaged();
            const size_t nameLength = number(at + 28, 2);
            const std::string name(part(at + 46, nameLength));
            m_entries[name] = {unsigned(number(at + 10, 2)), number(at + 20, 4), number(at + 24, 4), number(at + 42, 4)};
            at += 46 + nameLength + number(at + 30, 2) + number(at + 32, 2);
        }
    }

    const std::map<std::string, Entry>& entries() const { return m_entries; }

    std::string read(const std::string& name) const
    {
        const auto found = m_entries.find(name);
        if (found == m_entries.end())
            damaged();
        const Entry& entry = found->second;
        if (number(entry.offset, 4) != 0x04034B50 || entry.size > largestFile)
            damaged();
        const size_t start = entry.offset + 30 + number(entry.offset + 26, 2) + number(entry.offset + 28, 2);
        const std::string_view packed = part(start, entry.packed);
        if (entry.method == 0)
            return std::string(packed);
        if (entry.method != 8)
            damaged();
        std::string out(entry.size, '\0');
        z_stream stream{};
        stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(packed.data()));
        stream.avail_in = uInt(packed.size());
        stream.next_out = reinterpret_cast<Bytef*>(out.data());
        stream.avail_out = uInt(out.size());
        if (inflateInit2(&stream, -MAX_WBITS) != Z_OK)
            damaged();
        const int result = inflate(&stream, Z_FINISH);
        inflateEnd(&stream);
        if (result != Z_STREAM_END || stream.total_out != entry.size)
            damaged();
        return out;
    }

private:
    std::string_view part(size_t at, size_t length) const
    {
        if (at > m_data.size() || length > m_data.size() - at)
            damaged();
        return m_data.substr(at, length);
    }
    size_t number(size_t at, size_t bytes) const
    {
        const std::string_view raw = part(at, bytes);
        size_t out = 0;
        for (size_t i = bytes; i-- > 0;)
            out = out << 8 | static_cast<unsigned char>(raw[i]);
        return out;
    }

    std::string_view m_data;
    std::map<std::string, Entry> m_entries;
};

} // namespace

std::string unpackMxl(std::string_view data)
{
    const Zip zip(data);
    if (zip.entries().contains("META-INF/container.xml")) {
        const std::string container = zip.read("META-INF/container.xml");
        pugi::xml_document xml;
        if (xml.load_buffer(container.data(), container.size())) {
            const std::string path = xml.child("container").child("rootfiles").child("rootfile").attribute("full-path").value();
            if (zip.entries().contains(path))
                return zip.read(path);
        }
    }
    for (const auto& [name, entry] : zip.entries()) {
        if (!name.starts_with("META-INF/") && (name.ends_with(".xml") || name.ends_with(".musicxml")))
            return zip.read(name);
    }
    throw FileError("There is no music in this file.");
}

} // namespace toccata
