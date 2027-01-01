#ifndef io_h
#define io_h

#include <algorithm>
#include <fstream>
#include <type_traits>
#include <vector>
#include <stdexcept>
#include <cstring>

inline bool system_is_big_endian() {
    int n = 1;
    return *(char *)&n != 1;
}

template <bool Output>
struct BasicStreamHelper
{
    static inline void memcpy(char *to, const char *from, size_t size)
    {
        ::memcpy(to, from, size);
    }
};

template <>
struct BasicStreamHelper<true>
{
    static void memcpy(const char *from, char *to, size_t size)
    {
        ::memcpy(to, from, size);
    }
};

// A source that can supply individual fields from a compressed file.
struct WapInputSource
{
    virtual void ReadAt(size_t offset, char* dest, size_t count) = 0;
};

template <bool Output>
class BasicStream
{
    typedef typename std::conditional<Output, char *, const char *>::type buffer_ptr_t;

protected:
    inline BasicStream(buffer_ptr_t buffer, size_t buffer_size, unsigned offset = 0)
        : m_buffer(buffer), m_buffer_size(buffer_size), m_offset(offset) {}

    template <typename T, typename... Tail>
    void read_write(T &&val, Tail &&... tail)
    {
        read_write_impl(std::forward<T>(val));
        read_write(std::forward<Tail>(tail)...);
    }

    template <typename T>
    void read_write_buffer(T *buffer, size_t buffer_size)
    {
        for (size_t i = 0; i < buffer_size; ++i)
            read_write_impl(buffer[i]);
    }

    WapInputSource* m_source = nullptr;

public:
    inline size_t remaining() const { return m_offset <= m_buffer_size ? m_buffer_size - m_offset : 0; }
    inline void seek(unsigned offset) { m_offset = offset; }
    inline unsigned tell() { return m_offset; }

private:
    inline void read_write() {}

    template <typename T>
    void read_write_impl(const T &val)
    {
        T tmp = val;
        read_write_impl(tmp);
        if (!Output && tmp != val)
            throw std::runtime_error("Error: void read_write_impl(const T &val)\n");
    }

    template <typename T>
    void read_write_impl(T &val)
    {
        if (remaining() < sizeof(T))
        {
            throw std::runtime_error("Error: Invalid data\n");
        }
        char *val_ptr = reinterpret_cast<char *>(&val);
        if (m_source)
            m_source->ReadAt(m_offset, val_ptr, sizeof(T));
        else
            BasicStreamHelper<Output>::memcpy(val_ptr, m_buffer + m_offset, sizeof(T));
        if (system_is_big_endian())
            std::reverse(val_ptr, val_ptr + sizeof(T));

        m_offset += sizeof(T);
    }

    template <typename T, size_t size>
    void read_write_impl(T(&buffer)[size])
    {
        read_write_buffer(buffer, size);
    }

    buffer_ptr_t m_buffer;
    size_t m_buffer_size;
    unsigned m_offset = 0;
};

class InputStream : public BasicStream<false>
{
public:
    InputStream(WapInputSource& source, size_t size) : BasicStream(nullptr, size) { m_source = &source; }
    inline InputStream(const char *buffer, size_t buffer_size,
        unsigned offset = 0) : BasicStream(buffer, buffer_size, offset) {}

    template <typename... Args>
    void read(Args &&... args)
    {
        read_write(std::forward<Args>(args)...);
    }

    template <typename T>
    void read_buffer(T *buffer, size_t buffer_size)
    {
        read_write_buffer(buffer, buffer_size);
    }
};

class OutputStream : public BasicStream<true>
{
public:
    inline OutputStream(char *buffer, size_t buffer_size, unsigned offset = 0)
        : BasicStream(buffer, buffer_size, offset) {}

    template <typename... Args>
    void write(Args &&... args)
    {
        read_write(std::forward<Args>(args)...);
    }

    template <typename T>
    void write_buffer(T *buffer, size_t buffer_size)
    {
        read_write_buffer(buffer, buffer_size);
    }
};

#endif
