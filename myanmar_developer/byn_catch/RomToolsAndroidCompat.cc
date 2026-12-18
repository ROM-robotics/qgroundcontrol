#include <rom/tools/CoutTag.h>

#include <cstdio>
#include <iostream>
#include <mutex>
#include <string>
#include <string_view>

// The bundled rom SDK shared library is x86_64-only; Android builds provide
// the small header-declared logging surface used by byn_drone_follower here.

namespace rom::tools {

namespace {

OutStream& sharedOutStream()
{
    static OutStream stream;
    return stream;
}

std::mutex& outputMutex()
{
    static std::mutex mutex;
    return mutex;
}

} // namespace

OutStream& Line::stream()
{
    return sharedOutStream();
}

Line::~Line()
{
    if (!active_) {
        return;
    }
    stream() << reset << '\n';
}

OutStream& OutStream::operator<<(bool value)
{
    const char* text = value ? "true" : "false";
    return write_raw(text, value ? 4 : 5);
}

OutStream& OutStream::operator<<(char value)
{
    return write_raw(&value, 1);
}

OutStream& OutStream::operator<<(const char* value)
{
    if (!value) {
        return *this;
    }
    return write_raw(value, std::char_traits<char>::length(value));
}

OutStream& OutStream::operator<<(const std::string& value)
{
    return write_raw(value.data(), value.size());
}

OutStream& OutStream::operator<<(std::string_view value)
{
    return write_raw(value.data(), value.size());
}

OutStream& OutStream::operator<<(const void* ptr)
{
    char buffer[32];
    const int length = std::snprintf(buffer, sizeof(buffer), "%p", ptr);
    return length > 0 ? write_raw(buffer, static_cast<std::size_t>(length)) : *this;
}

OutStream& OutStream::operator<<(const Style& style)
{
    return write_raw(style.data, style.len);
}

OutStream& OutStream::operator<<(Color /*color*/)
{
    // Plain output is sufficient for Android logging; avoid ANSI escape codes.
    return *this;
}

OutStream& OutStream::operator<<(Manip manip)
{
    if (manip) {
        std::lock_guard<std::mutex> lock(outputMutex());
        manip(std::cout);
    }
    return *this;
}

OutStream& OutStream::write_raw(const char* data, std::size_t len)
{
    std::lock_guard<std::mutex> lock(outputMutex());
    std::cout.write(data, static_cast<std::streamsize>(len));
    if (len > 0 && data[len - 1] == '\n') {
        std::cout.flush();
    }
    return *this;
}

Style color(Color /*color*/, bool /*is_bold*/)
{
    return {};
}

Style bold(Color color)
{
    return rom::tools::color(color, true);
}

Style bg(Color /*color*/)
{
    return {};
}

Style color256(std::uint8_t /*index*/)
{
    return {};
}

Style bg256(std::uint8_t /*index*/)
{
    return {};
}

Style rgb(std::uint8_t /*r*/, std::uint8_t /*g*/, std::uint8_t /*b*/)
{
    return {};
}

Style bg_rgb(std::uint8_t /*r*/, std::uint8_t /*g*/, std::uint8_t /*b*/)
{
    return {};
}

const Style dark_black{};

} // namespace rom::tools
